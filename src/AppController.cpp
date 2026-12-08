#include "AppController.h"
#include "SystemUtils.h"
#include <ctime>
#include <fstream>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

// ============================================================================
// AppController.cpp — End-to-End Retrieval, Graph & History Coordinator
// ----------------------------------------------------------------------------
// Orchestrates corpus ingestion, Trie autocomplete, O(1) team-partitioned
// BM25 + MaxHeap ranking, DoublyLinkedList gap-bridging, WeightedGraph BFS +
// Dijkstra discovery, HistoryLog + Stacks, SAPI TTS, and async WinHTTP
// Gemini synthesis guarded by a Win32 CRITICAL_SECTION.
// ============================================================================

namespace {

DWORD WINAPI geminiWorkerProc(LPVOID lpParam) {
    AppController::AsyncWorkerPayload* payload =
        reinterpret_cast<AppController::AsyncWorkerPayload*>(lpParam);
    if (payload && payload->owner) {
        payload->owner->runAsyncJob(payload);
    }
    delete payload;
    return 0;
}

MyString cleanPipeField(const MyString& s) {
    MyString out;
    for (int i = 0; i < s.length(); ++i) {
        char c = s[i];
        if (c == '|' || c == '\n' || c == '\r') out.pushBack(' ');
        else out.pushBack(c);
    }
    return out;
}

} // namespace

AppController::AppController()
    : stopwords(1031),
      canonicalRoles(128),
      turnLookup(64),
      index(16381),
      teamTable(97),
      teams(40),
      presets(16),
      currentQuery(""),
      activeTeamFilter("AUTO"),
      effectiveTeamFilter("ALL"),
      autoDetectedTeam(false),
      quarantineTS3012d(true),
      temporalBoost(true),
      geminiEnabled(false),
      currentResults(24),
      selectedResultIdx(-1),
      selectedTurn(nullptr),
      contextWindow(8),
      graphRecs(8),
      dijkstraTrail(8),
      customGraphTargetIdx(-1),
      lastDijkstraDist(-1.0),
      summaryText(""),
      summaryStatus("Ready"),
      lastBenchmarkReport(""),
      briefTeamId("TS3012"),
      briefBlockedMeeting("TS3012d"),
      briefAllowedMeetings("TS3012a, TS3012b, TS3012c"),
      briefText(""),
      briefStatus("Ready"),
      briefEvidenceTurns(16),
      briefUsedGemini(false),
      briefPending(false),
      briefLatencyMs(0.0),
      summaryUsedGemini(false),
      summaryPending(false),
      lastTrieMs(0.0),
      lastSearchMs(0.0),
      lastGraphMs(0.0),
      lastGeminiMs(0.0),
      initialized(false),
      syncLock(nullptr),
      workerThreadHandle(nullptr),
      searchGeneration(0),
      asyncReady(false),
      asyncIsBrief(false),
      asyncGen(0),
      asyncUsedGemini(false),
      asyncMs(0.0) {
    CRITICAL_SECTION* cs = new CRITICAL_SECTION();
    InitializeCriticalSection(cs);
    syncLock = cs;
}

AppController::~AppController() {
    if (workerThreadHandle != nullptr) {
        HANDLE h = reinterpret_cast<HANDLE>(workerThreadHandle);
        WaitForSingleObject(h, 4000);
        CloseHandle(h);
        workerThreadHandle = nullptr;
    }
    if (syncLock != nullptr) {
        CRITICAL_SECTION* cs = reinterpret_cast<CRITICAL_SECTION*>(syncLock);
        DeleteCriticalSection(cs);
        delete cs;
        syncLock = nullptr;
    }
}

bool AppController::initialize(const MyString& baseDataDir) {
    MyString stopPath(baseDataDir);
    stopPath.append("/stopwords.txt");
    TranscriptParser::loadStopwords(stopPath, stopwords);

    MyString rolesPath(baseDataDir);
    rolesPath.append("/team_roles.txt");
    TranscriptParser::loadTeamRoles(rolesPath, canonicalRoles);

    MyString presetPath(baseDataDir);
    presetPath.append("/test_queries.txt");
    TranscriptParser::loadPresetQueries(presetPath, presets);

    gemini.loadEnv(MyString(".env"));
    geminiEnabled = gemini.isConfigured();
    voice.init();

    MyString manifestPath(baseDataDir);
    manifestPath.append("/manifest.txt");
    MyString transDir(baseDataDir);
    transDir.append("/transcripts");

    double t0 = SysUtil::qpcNowMs();
    bool ok = TranscriptParser::ingestCorpus(
        manifestPath, transDir, stopwords, canonicalRoles,
        turns, turnLookup, index, teamTable, trie, graph, teams, stats
    );
    double t1 = SysUtil::qpcNowMs();
    if (ok && stats.parseTimeMs <= 1.0) {
        stats.parseTimeMs = t1 - t0;
    }
    initialized = ok;
    if (ok) {
        loadHistoryFile();
        // Pre-populate instant offline TS3012 brief at startup (0ms - never block window launch!)
        MyString savedTeam("TS3012");
        if (!teams.contains(savedTeam) && !teams.isEmpty()) savedTeam = teams[0];
        bool prevGem = geminiEnabled;
        geminiEnabled = false;
        generateTeamPreBrief(savedTeam, false);
        geminiEnabled = prevGem;
        // Also populate initial Graph Explorer selection with first meeting of TS3006d or turn 0
        int mIdx = graph.findMeetingIndex(MyString("TS3006d"));
        if (mIdx < 0 && graph.getNodeCount() > 0) mIdx = 0;
        if (mIdx >= 0) {
            TurnNode* ft = findFirstTurnOfMeeting(mIdx);
            if (ft) updateSelectionArtifacts(ft);
        }
    }
    return ok;
}

void AppController::update() {
    voice.update();

    if (syncLock != nullptr) {
        CRITICAL_SECTION* cs = reinterpret_cast<CRITICAL_SECTION*>(syncLock);
        EnterCriticalSection(cs);
        if (asyncReady && asyncGen == searchGeneration) {
            if (asyncIsBrief) {
                briefText = asyncText;
                briefStatus = asyncStatus;
                briefUsedGemini = asyncUsedGemini;
                briefLatencyMs = asyncMs;
                briefPending = false;
                if (currentQuery.containsIgnoreCase("brief") &&
                    (effectiveTeamFilter.equalsIgnoreCase(asyncBriefTeam) ||
                     currentQuery.containsIgnoreCase(asyncBriefTeam.c_str()))) {
                    summaryText = asyncText;
                    summaryStatus = asyncStatus;
                    summaryUsedGemini = asyncUsedGemini;
                    lastGeminiMs = asyncMs;
                    summaryPending = false;
                }
            } else {
                summaryText = asyncText;
                summaryStatus = asyncStatus;
                summaryUsedGemini = asyncUsedGemini;
                lastGeminiMs = asyncMs;
                summaryPending = false;
            }
            asyncReady = false;
        }
        LeaveCriticalSection(cs);
    }
}

void AppController::saveHistoryFile() const {
    std::ofstream fout("data/search_history.txt");
    if (!fout.is_open()) return;
    DynamicArray<HistoryRecord> list(32);
    historyLog.collectOldestFirst(list);
    int start = (list.size() > 60) ? (list.size() - 60) : 0;
    for (int i = start; i < list.size(); ++i) {
        const HistoryRecord& r = list[i];
        fout << cleanPipeField(r.mode).c_str() << "|"
             << cleanPipeField(r.query).c_str() << "|"
             << cleanPipeField(r.teamScope).c_str() << "|"
             << r.hitCount << "|"
             << cleanPipeField(r.topMeeting).c_str() << "|"
             << cleanPipeField(r.topSnippet).c_str() << "|"
             << (r.usedGemini ? 1 : 0) << "|"
             << r.latencyMs << "\n";
    }
}

void AppController::loadHistoryFile() {
    std::ifstream fin("data/search_history.txt");
    if (!fin.is_open()) return;
    historyLog.clear();
    MyString line;
    while (SysUtil::readStreamLine(fin, line)) {
        if (line.trim().isEmpty()) continue;
        int pipes[7];
        int pc = 0;
        for (int i = 0; i < line.length() && pc < 7; ++i) {
            if (line[i] == '|') pipes[pc++] = i;
        }
        if (pc < 6) continue;
        HistoryRecord r;
        r.mode = line.substr(0, pipes[0]);
        r.query = line.substr(pipes[0] + 1, pipes[1] - pipes[0] - 1);
        r.teamScope = line.substr(pipes[1] + 1, pipes[2] - pipes[1] - 1);
        r.hitCount = myParseInt(line.substr(pipes[2] + 1, pipes[3] - pipes[2] - 1).c_str(), 0);
        r.topMeeting = line.substr(pipes[3] + 1, pipes[4] - pipes[3] - 1);
        r.topSnippet = line.substr(pipes[4] + 1, pipes[5] - pipes[4] - 1);
        if (pc >= 7) {
            r.usedGemini = (myParseInt(line.substr(pipes[5] + 1, pipes[6] - pipes[5] - 1).c_str(), 0) != 0);
        }
        historyLog.appendRecord(r);
    }
}

void AppController::recordHistory(const MyString& mode, const MyString& query,
                                  const MyString& scope, int hitCount,
                                  const MyString& topMeeting, const MyString& topSnippet,
                                  bool usedGem, double latMs) {
    HistoryRecord rec;
    rec.mode = mode;
    rec.query = query;
    rec.teamScope = scope;
    rec.quarantineLast = quarantineTS3012d;
    rec.hitCount = hitCount;
    rec.topMeeting = topMeeting.isEmpty() ? MyString("-") : topMeeting;
    MyString snip;
    bool prevSp = false;
    for (int i = 0; i < topSnippet.length() && snip.length() < 110; ++i) {
        char c = topSnippet[i];
        if (c == '\r' || c == '\n' || c == '\t' || c == ' ') {
            if (!prevSp && !snip.isEmpty()) {
                snip.pushBack(' ');
                prevSp = true;
            }
        } else {
            snip.pushBack(c);
            prevSp = false;
        }
    }
    if (topSnippet.length() > 110 && snip.length() >= 107) {
        snip = snip.substr(0, 107) + "...";
    }
    rec.topSnippet = snip.trim();
    rec.usedGemini = usedGem;
    rec.latencyMs = latMs;
    historyLog.appendRecord(rec);
    saveHistoryFile();
}

void AppController::getAutocomplete(const MyString& fullInput,
                                    DynamicArray<MyString>& outSuggestions,
                                    MyString& outLastWord) {
    outSuggestions.clear();
    outLastWord.clear();

    int end = fullInput.length() - 1;
    if (end < 0 || myIsSpace(fullInput[end])) return;

    int start = end;
    while (start > 0 && myIsAlphaNum(fullInput[start - 1])) {
        --start;
    }
    if (!myIsAlphaNum(fullInput[start])) return;
    outLastWord = fullInput.substr(start, end - start + 1).toLower();
    if (outLastWord.isEmpty()) return;

    double t0 = SysUtil::qpcNowMs();
    trie.getSuggestions(outLastWord, outSuggestions, 6);
    double t1 = SysUtil::qpcNowMs();
    lastTrieMs = t1 - t0;
}

MyString AppController::detectTeamFromQuery(const MyString& query, bool& outDetected) const {
    outDetected = false;
    DynamicArray<MyString> toks(16);
    tokenizeWords(query, toks);
    MyString foundTeam;
    for (int i = 0; i < toks.size(); ++i) {
        MyString matched;
        for (int t = 0; t < teams.size(); ++t) {
            if (toks[i].equalsIgnoreCase(teams[t])) {
                matched = teams[t];
                break;
            }
        }
        if (matched.isEmpty() && toks[i].length() == 7) {
            char st = myToLowerChar(toks[i][6]);
            if (st == 'a' || st == 'b' || st == 'c' || st == 'd') {
                MyString prefix = toks[i].substr(0, 6);
                for (int t = 0; t < teams.size(); ++t) {
                    if (prefix.equalsIgnoreCase(teams[t])) {
                        matched = teams[t];
                        break;
                    }
                }
            }
        }
        if (!matched.isEmpty()) {
            if (foundTeam.isEmpty()) {
                foundTeam = matched;
            } else if (!foundTeam.equalsIgnoreCase(matched)) {
                // Multi-team query: stay on Global HashTable across all mentioned teams
                outDetected = false;
                return MyString("ALL");
            }
        }
    }
    if (!foundTeam.isEmpty()) {
        outDetected = true;
        return foundTeam;
    }
    return MyString("ALL");
}

TurnNode* AppController::findFirstTurnOfMeeting(int meetingIdx) const {
    for (int i = 0; i < turnLookup.size(); ++i) {
        if (turnLookup[i] && turnLookup[i]->meetingIdx == meetingIdx) {
            return turnLookup[i];
        }
    }
    return nullptr;
}

void AppController::getFullMeetingTurns(const MyString& meetingId,
                                        DynamicArray<TurnNode*>& outTurns) const {
    outTurns.clear();
    if (meetingId.isEmpty()) return;
    for (int i = 0; i < turnLookup.size(); ++i) {
        TurnNode* t = turnLookup[i];
        if (t && t->meetingId.equalsIgnoreCase(meetingId)) {
            outTurns.pushBack(t);
        }
    }
}

void AppController::updateSelectionArtifacts(TurnNode* target) {
    selectedTurn = target;
    contextWindow.clear();
    graphRecs.clear();
    dijkstraTrail.clear();
    lastDijkstraDist = -1.0;

    if (!target) return;

    turns.getContextWindow(target, 1, contextWindow);

    double g0 = SysUtil::qpcNowMs();
    graph.bfsRecommend(target->meetingIdx, 6, quarantineTS3012d, graphRecs);

    int pathTarget = customGraphTargetIdx;
    if (pathTarget < 0 || pathTarget >= graph.getNodeCount() || pathTarget == target->meetingIdx) {
        pathTarget = -1;
        for (int i = 0; i < graphRecs.size(); ++i) {
            if (!graphRecs[i].teamId.equalsIgnoreCase(target->teamId)) {
                pathTarget = graphRecs[i].meetingIdx;
                break;
            }
        }
        if (pathTarget < 0 && !graphRecs.isEmpty()) {
            pathTarget = graphRecs[0].meetingIdx;
        }
    }
    if (pathTarget >= 0) {
        lastDijkstraDist = graph.dijkstraPath(
            target->meetingIdx, pathTarget, quarantineTS3012d, dijkstraTrail
        );
    }
    double g1 = SysUtil::qpcNowMs();
    lastGraphMs = g1 - g0;
}

void AppController::setCustomGraphTarget(int targetMeetingIdx) {
    customGraphTargetIdx = targetMeetingIdx;
    if (selectedTurn != nullptr) {
        updateSelectionArtifacts(selectedTurn);
    }
}

void AppController::executeSearch(const MyString& query,
                                  const MyString& teamFilter,
                                  bool pushHistory,
                                  bool asyncLlm) {
    MyString trimmed = query.trim();
    if (trimmed.isEmpty()) return;

    if (pushHistory && !currentQuery.isEmpty()) {
        int selId = selectedTurn ? selectedTurn->turnId : -1;
        backHistory.push(HistoryEntry(currentQuery, activeTeamFilter, quarantineTS3012d, selId));
        forwardHistory.clear();
    }

    currentQuery = trimmed;
    activeTeamFilter = teamFilter.isEmpty() ? MyString("AUTO") : teamFilter;
    autoDetectedTeam = false;
    if (activeTeamFilter.equalsIgnoreCase("AUTO")) {
        effectiveTeamFilter = detectTeamFromQuery(currentQuery, autoDetectedTeam);
    } else {
        effectiveTeamFilter = activeTeamFilter;
    }

    double avgdl = (stats.totalTurns > 0)
        ? static_cast<double>(stats.totalWords) / static_cast<double>(stats.totalTurns)
        : 12.0;

    double s0 = SysUtil::qpcNowMs();
    BM25Ranker::search(
        currentQuery,
        effectiveTeamFilter,
        quarantineTS3012d,
        temporalBoost,
        24,
        index,
        stopwords,
        stats.totalTurns,
        avgdl,
        currentResults,
        lastDiag,
        &teamTable,
        &turnLookup
    );
    double s1 = SysUtil::qpcNowMs();
    lastSearchMs = s1 - s0;

    customGraphTargetIdx = -1;
    if (!currentResults.isEmpty()) {
        selectedResultIdx = 0;
        updateSelectionArtifacts(currentResults[0].turn);
    } else {
        selectedResultIdx = -1;
        updateSelectionArtifacts(nullptr);
    }

    refreshSummary(asyncLlm);

    if (pushHistory) {
        TurnNode* topT = (!currentResults.isEmpty()) ? currentResults[0].turn : nullptr;
        recordHistory(
            MyString("SEARCH"),
            currentQuery,
            effectiveTeamFilter,
            currentResults.size(),
            topT ? topT->meetingId : MyString("-"),
            topT ? topT->text : MyString("No matching turns"),
            geminiEnabled && gemini.isConfigured(),
            lastSearchMs
        );
    }
}

void AppController::selectResult(int idx) {
    if (idx < 0 || idx >= currentResults.size()) return;
    selectedResultIdx = idx;
    customGraphTargetIdx = -1;
    updateSelectionArtifacts(currentResults[idx].turn);
}

void AppController::jumpToMeeting(int meetingIdx) {
    if (meetingIdx < 0 || meetingIdx >= graph.getNodeCount()) return;
    const MeetingNode& m = graph.getNode(meetingIdx);
    if (quarantineTS3012d && m.meetingId.equalsIgnoreCase("TS3012d")) return;

    if (!currentQuery.isEmpty()) {
        int selId = selectedTurn ? selectedTurn->turnId : -1;
        backHistory.push(HistoryEntry(currentQuery, activeTeamFilter, quarantineTS3012d, selId));
        forwardHistory.clear();
    }

    TurnNode* firstTurn = findFirstTurnOfMeeting(meetingIdx);
    if (firstTurn != nullptr) {
        customGraphTargetIdx = -1;
        updateSelectionArtifacts(firstTurn);
        recordHistory(
            MyString("GRAPH"),
            MyString("Inspect Meeting ") + m.meetingId,
            m.teamId,
            m.turnCount,
            m.meetingId,
            firstTurn->text,
            false,
            lastGraphMs
        );
    }
}

bool AppController::goBack(bool asyncLlm) {
    HistoryEntry prev;
    if (!backHistory.pop(prev)) return false;

    if (!currentQuery.isEmpty()) {
        int selId = selectedTurn ? selectedTurn->turnId : -1;
        forwardHistory.push(HistoryEntry(currentQuery, activeTeamFilter, quarantineTS3012d, selId));
    }

    quarantineTS3012d = prev.quarantineTS3012d;
    executeSearch(prev.query, prev.teamFilter, false, asyncLlm);

    if (prev.selectedTurnId >= 0 && prev.selectedTurnId < turnLookup.size()) {
        TurnNode* restored = turnLookup[prev.selectedTurnId];
        for (int i = 0; i < currentResults.size(); ++i) {
            if (currentResults[i].turn == restored) {
                selectedResultIdx = i;
                break;
            }
        }
        updateSelectionArtifacts(restored);
    }
    return true;
}

bool AppController::goForward(bool asyncLlm) {
    HistoryEntry nxt;
    if (!forwardHistory.pop(nxt)) return false;

    if (!currentQuery.isEmpty()) {
        int selId = selectedTurn ? selectedTurn->turnId : -1;
        backHistory.push(HistoryEntry(currentQuery, activeTeamFilter, quarantineTS3012d, selId));
    }

    quarantineTS3012d = nxt.quarantineTS3012d;
    executeSearch(nxt.query, nxt.teamFilter, false, asyncLlm);

    if (nxt.selectedTurnId >= 0 && nxt.selectedTurnId < turnLookup.size()) {
        TurnNode* restored = turnLookup[nxt.selectedTurnId];
        for (int i = 0; i < currentResults.size(); ++i) {
            if (currentResults[i].turn == restored) {
                selectedResultIdx = i;
                break;
            }
        }
        updateSelectionArtifacts(restored);
    }
    return true;
}

void AppController::replayHistoryRecord(const HistoryRecord& rec, bool asyncLlm) {
    if (rec.mode.equalsIgnoreCase("BRIEF")) {
        generateTeamPreBrief(rec.teamScope, asyncLlm);
    } else if (rec.mode.equalsIgnoreCase("GRAPH") && !rec.topMeeting.equals("-")) {
        int mIdx = graph.findMeetingIndex(rec.topMeeting);
        if (mIdx >= 0) jumpToMeeting(mIdx);
    } else {
        executeSearch(rec.query, rec.teamScope, true, asyncLlm);
    }
}

void AppController::clearAllHistory() {
    historyLog.clear();
    backHistory.clear();
    forwardHistory.clear();
    std::ofstream fout("data/search_history.txt", std::ios::trunc);
}

void AppController::setTeamFilter(const MyString& teamFilter, bool asyncLlm) {
    activeTeamFilter = teamFilter.isEmpty() ? MyString("AUTO") : teamFilter;
    if (!currentQuery.isEmpty()) {
        executeSearch(currentQuery, activeTeamFilter, true, asyncLlm);
    }
}

void AppController::setQuarantineTS3012d(bool enabled, bool asyncLlm) {
    quarantineTS3012d = enabled;
    if (!currentQuery.isEmpty()) {
        executeSearch(currentQuery, activeTeamFilter, false, asyncLlm);
    } else if (selectedTurn != nullptr) {
        updateSelectionArtifacts(selectedTurn);
    }
}

void AppController::setTemporalBoost(bool enabled, bool asyncLlm) {
    temporalBoost = enabled;
    if (!currentQuery.isEmpty()) {
        executeSearch(currentQuery, activeTeamFilter, false, asyncLlm);
    }
}

void AppController::setGeminiEnabled(bool enabled, bool asyncLlm) {
    geminiEnabled = enabled;
    if (!currentQuery.isEmpty()) {
        refreshSummary(asyncLlm);
    }
}

void AppController::runAsyncJob(AsyncWorkerPayload* payload) {
    if (!payload) return;
    double g0 = SysUtil::qpcNowMs();
    bool used = false;
    MyString st;
    MyString txt;

    if (payload->isBriefJob) {
        txt = gemini.synthesizeTeamPreBrief(
            payload->effTeam, payload->briefBlockedStage,
            payload->briefSafeTurns, true, used, st
        );
    } else {
        txt = gemini.synthesize(
            payload->query, payload->effTeam, payload->quarantine,
            payload->topHits, turns, true, used, st
        );
    }
    double g1 = SysUtil::qpcNowMs();

    if (syncLock != nullptr) {
        CRITICAL_SECTION* cs = reinterpret_cast<CRITICAL_SECTION*>(syncLock);
        EnterCriticalSection(cs);
        if (payload->jobGen == searchGeneration) {
            asyncGen = payload->jobGen;
            asyncText = txt;
            asyncStatus = st;
            asyncUsedGemini = used;
            asyncMs = g1 - g0;
            asyncIsBrief = payload->isBriefJob;
            asyncBriefTeam = payload->effTeam;
            asyncReady = true;
        }
        LeaveCriticalSection(cs);
    }
}

void AppController::launchAsyncSynthesis(bool isBriefJob, const MyString& bTeam, char bBlockedStage) {
    if (workerThreadHandle != nullptr) {
        HANDLE prev = reinterpret_cast<HANDLE>(workerThreadHandle);
        WaitForSingleObject(prev, 100);
        CloseHandle(prev);
        workerThreadHandle = nullptr;
    }

    ++searchGeneration;
    AsyncWorkerPayload* payload = new AsyncWorkerPayload();
    payload->owner = this;
    payload->jobGen = searchGeneration;
    payload->isBriefJob = isBriefJob;
    payload->quarantine = quarantineTS3012d;

    if (isBriefJob) {
        bool dummyUsed = false;
        MyString dummySt;
        DynamicArray<TurnNode*> tmpSafe(400);
        const TeamIndexTable::TeamBucket* tb = teamTable.lookupTeam(bTeam);
        if (tb != nullptr) {
            for (int i = 0; i < tb->turns.size(); ++i) {
                TurnNode* t = tb->turns[i];
                if (t && myToLowerChar(t->stage) < myToLowerChar(bBlockedStage)) {
                    payload->briefSafeTurns.pushBack(t);
                    tmpSafe.pushBack(t);
                }
            }
        }
        briefPending = true;
        briefUsedGemini = false;
        briefStatus = MyString("Refining brief via ") + gemini.getModelName() + "...";
        briefText = gemini.synthesizeTeamPreBrief(bTeam, bBlockedStage, tmpSafe, false, dummyUsed, dummySt);
        payload->effTeam = bTeam;
        payload->briefBlockedStage = bBlockedStage;
    } else {
        bool dummyUsed = false;
        MyString dummySt;
        summaryPending = true;
        summaryUsedGemini = false;
        summaryStatus = MyString("Refining via ") + gemini.getModelName() + "...";
        summaryText = gemini.synthesize(
            currentQuery, effectiveTeamFilter, quarantineTS3012d,
            currentResults, turns, false, dummyUsed, dummySt
        );
        payload->query = currentQuery;
        payload->effTeam = effectiveTeamFilter;
        payload->topHits = currentResults;
    }

    HANDLE h = CreateThread(nullptr, 0, geminiWorkerProc, payload, 0, nullptr);
    if (h != nullptr) {
        workerThreadHandle = h;
    } else {
        delete payload;
        if (isBriefJob) {
            briefPending = false;
            generateTeamPreBrief(bTeam, false);
        } else {
            summaryPending = false;
            refreshSummary(false);
        }
    }
}

void AppController::refreshSummary(bool asyncLlm) {
    bool isBriefReq = currentQuery.containsIgnoreCase("brief") &&
        (!effectiveTeamFilter.equalsIgnoreCase("ALL") || currentQuery.containsIgnoreCase("TS3012"));

    if (isBriefReq) {
        MyString bTeam = !effectiveTeamFilter.equalsIgnoreCase("ALL")
            ? effectiveTeamFilter : MyString("TS3012");
        generateTeamPreBrief(bTeam, asyncLlm);
        summaryText = briefText;
        summaryStatus = briefStatus;
        summaryUsedGemini = briefUsedGemini;
        summaryPending = briefPending;
        lastGeminiMs = briefLatencyMs;
        return;
    }

    if (currentResults.isEmpty()) {
        summaryPending = false;
        summaryUsedGemini = false;
        summaryStatus = "No matching hits";
        summaryText = "No matching verbatim turns found for current query and team scope.";
        lastGeminiMs = 0.0;
        return;
    }

    if (asyncLlm && geminiEnabled && gemini.isConfigured()) {
        launchAsyncSynthesis(false, MyString(""), 'd');
        return;
    }

    ++searchGeneration;
    summaryPending = false;
    double g0 = SysUtil::qpcNowMs();
    summaryText = gemini.synthesize(
        currentQuery,
        effectiveTeamFilter,
        quarantineTS3012d,
        currentResults,
        turns,
        geminiEnabled,
        summaryUsedGemini,
        summaryStatus
    );
    double g1 = SysUtil::qpcNowMs();
    lastGeminiMs = summaryUsedGemini ? (g1 - g0) : 0.0;
}

void AppController::generateTeamPreBrief(const MyString& rawTeamId, bool asyncLlm) {
    MyString targetTeam = rawTeamId.trim();
    if (targetTeam.isEmpty() || targetTeam.equalsIgnoreCase("AUTO") ||
        targetTeam.equalsIgnoreCase("ALL")) {
        targetTeam = MyString("TS3012");
    }

    const TeamIndexTable::TeamBucket* tb = teamTable.lookupTeam(targetTeam);
    char lastStage = tb ? tb->lastStage : 'd';
    if (lastStage < 'b') lastStage = 'b';

    briefTeamId = tb ? tb->teamId : targetTeam;
    briefBlockedMeeting = briefTeamId;
    briefBlockedMeeting.pushBack(lastStage);

    briefAllowedMeetings.clear();
    if (tb) {
        for (int i = 0; i < tb->stagesMask.length(); ++i) {
            char s = tb->stagesMask[i];
            if (s < lastStage) {
                if (!briefAllowedMeetings.isEmpty()) briefAllowedMeetings.append(", ");
                briefAllowedMeetings.append(briefTeamId);
                briefAllowedMeetings.pushBack(s);
            }
        }
    }
    if (briefAllowedMeetings.isEmpty()) {
        briefAllowedMeetings = briefTeamId + " (prior sessions)";
    }

    DynamicArray<TurnNode*> safeTurns(400);
    briefEvidenceTurns.clear();
    if (tb != nullptr) {
        for (int i = 0; i < tb->turns.size(); ++i) {
            TurnNode* t = tb->turns[i];
            if (!t) continue;
            if (myToLowerChar(t->stage) < myToLowerChar(lastStage)) {
                safeTurns.pushBack(t);
                if (t->wordCount >= 10 && briefEvidenceTurns.size() < 18 &&
                    (t->text.containsIgnoreCase("decid") ||
                     t->text.containsIgnoreCase("agree") ||
                     t->text.containsIgnoreCase("instead") ||
                     t->text.containsIgnoreCase("change") ||
                     t->text.containsIgnoreCase("cost") ||
                     t->text.containsIgnoreCase("budget") ||
                     t->text.containsIgnoreCase("design") ||
                     t->text.containsIgnoreCase("material"))) {
                    briefEvidenceTurns.pushBack(t);
                }
            }
        }
        if (briefEvidenceTurns.isEmpty()) {
            for (int i = 0; i < safeTurns.size() && briefEvidenceTurns.size() < 12; i += 25) {
                if (safeTurns[i]->wordCount >= 6) briefEvidenceTurns.pushBack(safeTurns[i]);
            }
        }
    }

    if (asyncLlm && geminiEnabled && gemini.isConfigured()) {
        launchAsyncSynthesis(true, briefTeamId, lastStage);
        recordHistory(
            MyString("BRIEF"),
            MyString("Pre-Brief for ") + briefTeamId + " (blocked " + briefBlockedMeeting + ")",
            briefTeamId,
            safeTurns.size(),
            briefAllowedMeetings,
            MyString("Strict pre-meeting isolation excluding final session"),
            true,
            0.0
        );
        return;
    }

    double g0 = SysUtil::qpcNowMs();
    briefPending = false;
    briefText = gemini.synthesizeTeamPreBrief(
        briefTeamId, lastStage, safeTurns,
        geminiEnabled, briefUsedGemini, briefStatus
    );
    briefLatencyMs = SysUtil::qpcNowMs() - g0;

    if (initialized) {
        recordHistory(
            MyString("BRIEF"),
            MyString("Pre-Brief for ") + briefTeamId + " (blocked " + briefBlockedMeeting + ")",
            briefTeamId,
            safeTurns.size(),
            briefAllowedMeetings,
            briefText.substr(0, 100),
            briefUsedGemini,
            briefLatencyMs
        );
    }
}

void AppController::speakText(const MyString& text) {
    if (!text.isEmpty()) {
        voice.speakSingleText(text);
    }
}

void AppController::speakSelectedContext() {
    if (!contextWindow.isEmpty()) {
        voice.enqueueContextWindow(contextWindow);
    } else if (!summaryText.isEmpty()) {
        voice.speakSingleText(summaryText);
    }
}

void AppController::stopSpeaking() {
    voice.stop();
}

bool AppController::runAndSaveBenchmarks(const MyString& logPath, MyString& outReport) {
    outReport.clear();
    if (!initialized) return false;

    const char* prefixes[5] = { "bat", "rub", "tit", "spe", "kin" };
    DynamicArray<MyString> sug(8);
    double t0 = SysUtil::qpcNowMs();
    for (int iter = 0; iter < 500; ++iter) {
        trie.getSuggestions(MyString(prefixes[iter % 5]), sug, 6);
    }
    double trie500Ms = SysUtil::qpcNowMs() - t0;

    const char* terms[5] = { "battery", "rubber", "titanium", "speech", "kinetic" };
    long long totalPostingsSeen = 0;
    double h0 = SysUtil::qpcNowMs();
    for (int iter = 0; iter < 50000; ++iter) {
        const InvertedIndex::Entry* e = index.lookup(MyString(terms[iter % 5]));
        if (e) totalPostingsSeen += e->postings.size();
    }
    double hash50kMs = SysUtil::qpcNowMs() - h0;

    DynamicArray<SearchResult> tmpRes(12);
    SearchDiagnostics tmpDiag;
    double avgdl = (stats.totalTurns > 0)
        ? static_cast<double>(stats.totalWords) / static_cast<double>(stats.totalTurns)
        : 12.0;
    int queryCount = presets.size() > 0 ? presets.size() : 1;

    double s0 = SysUtil::qpcNowMs();
    for (int iter = 0; iter < 20; ++iter) {
        for (int p = 0; p < queryCount; ++p) {
            MyString q = presets.size() > 0 ? presets[p].query : MyString("rubber case material");
            MyString tf = presets.size() > 0 ? presets[p].teamFilter : MyString("ALL");
            if (tf.equalsIgnoreCase("AUTO")) tf = MyString("ALL");
            BM25Ranker::search(q, tf, true, true, 12, index, stopwords,
                               stats.totalTurns, avgdl, tmpRes, tmpDiag, &teamTable, &turnLookup);
        }
    }
    double searchBatchMs = SysUtil::qpcNowMs() - s0;

    DynamicArray<GraphRec> tmpRecs(8);
    DynamicArray<int> tmpPath(8);
    int nNodes = graph.getNodeCount();
    double g0 = SysUtil::qpcNowMs();
    if (nNodes >= 2) {
        for (int iter = 0; iter < 100; ++iter) {
            int src = iter % nNodes;
            int dst = (src + 17) % nNodes;
            graph.bfsRecommend(src, 5, true, tmpRecs);
            graph.dijkstraPath(src, dst, true, tmpPath);
        }
    }
    double graph100Ms = SysUtil::qpcNowMs() - g0;

    outReport.append("=== CS-216 Project #2 Benchmark Report ===\n");
    outReport.append("Corpus: ");
    outReport.appendInt(stats.totalMeetings);
    outReport.append(" meetings | ");
    outReport.appendInt(stats.totalTurns);
    outReport.append(" turns | ");
    outReport.appendInt(stats.totalWords);
    outReport.append(" words | ");
    outReport.appendInt(stats.uniqueVocab);
    outReport.append(" unique terms\n");

    outReport.append("Ingestion (DoublyLinkedList + TeamHashTable + Trie): ");
    outReport.appendDouble(stats.parseTimeMs, 2);
    outReport.append(" ms (Hash collisions: ");
    outReport.appendInt(stats.hashCollisions);
    outReport.append(")\n");

    outReport.append("Graph Construction (");
    outReport.appendInt(stats.graphEdges);
    outReport.append(" weighted edges): ");
    outReport.appendDouble(stats.graphBuildMs, 2);
    outReport.append(" ms\n");

    outReport.append("Trie Autocomplete (500 prefix queries): ");
    outReport.appendDouble(trie500Ms, 2);
    outReport.append(" ms\n");

    outReport.append("HashTable Inverted Index (50000 O(1) lookups): ");
    outReport.appendDouble(hash50kMs, 2);
    outReport.append(" ms (postings refs: ");
    outReport.appendInt(static_cast<int>(totalPostingsSeen / 1000));
    outReport.append("k)\n");

    outReport.append("Team-Partitioned BM25 + MaxHeap (");
    outReport.appendInt(20 * queryCount);
    outReport.append(" searches): ");
    outReport.appendDouble(searchBatchMs, 2);
    outReport.append(" ms (");
    outReport.appendDouble(searchBatchMs / (20.0 * queryCount), 3);
    outReport.append(" ms/query)\n");

    outReport.append("WeightedGraph BFS (Queue) + Dijkstra (MinHeap) x100: ");
    outReport.appendDouble(graph100Ms, 2);
    outReport.append(" ms\n");

    lastBenchmarkReport = outReport;

    std::ofstream fout(logPath.c_str(), std::ios::app);
    if (!fout.is_open()) return false;

    std::time_t now = std::time(nullptr);
    fout << "\n[Benchmark Run @ UnixTime=" << static_cast<long long>(now) << "]\n";
    fout << outReport.c_str();
    fout.close();
    return true;
}
