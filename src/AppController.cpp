#include "AppController.h"
#include "SystemUtils.h"
#include <ctime>
#include <fstream>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

// ============================================================================
// AppController.cpp — End-to-End Retrieval, Graph & Synthesis Coordinator
// ----------------------------------------------------------------------------
// Orchestrates corpus ingestion, Trie autocomplete, O(1) team-partitioned
// BM25 + MaxHeap ranking, DoublyLinkedList [t-1, t, t+1] context,
// WeightedGraph BFS + Dijkstra discovery, Stack Back history, SAPI TTS,
// and async WinHTTP Gemini synthesis guarded by a Win32 CRITICAL_SECTION.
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

} // namespace

AppController::AppController()
    : stopwords(1031),
      canonicalRoles(128),
      turnLookup(64),
      index(16381),
      teamTable(97),
      teams(16),
      presets(16),
      currentQuery(""),
      activeTeamFilter("AUTO"),
      effectiveTeamFilter("ALL"),
      autoDetectedTeam(false),
      temporalBoost(true),
      geminiEnabled(false),
      currentResults(12),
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
      summaryUsedGemini(false),
      summaryPending(false),
      lastTrieMs(0.0),
      lastSearchMs(0.0),
      lastGraphMs(0.0),
      lastGeminiMs(0.0),
      initialized(false),
      syncLock(nullptr),
      activeWorkerHandles(8),
      shuttingDown(0),
      searchGeneration(0),
      asyncReady(false),
      asyncGen(0),
      asyncUsedGemini(false),
      asyncMs(0.0) {
    CRITICAL_SECTION* cs = new CRITICAL_SECTION();
    InitializeCriticalSection(cs);
    syncLock = cs;
}

AppController::~AppController() {
    InterlockedExchange(&shuttingDown, 1);

    for (int i = 0; i < activeWorkerHandles.size(); ++i) {
        HANDLE h = reinterpret_cast<HANDLE>(activeWorkerHandles[i]);
        if (h != nullptr) {
            WaitForSingleObject(h, INFINITE);
            CloseHandle(h);
        }
    }
    activeWorkerHandles.clear();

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

    if (ok && graph.getNodeCount() > 0) {
        // Pre-select node 0 so Tab 2 (Graph) has a valid default center and
        // BFS/Dijkstra recommendations on launch while currentQuery stays empty.
        TurnNode* ft = findFirstTurnOfMeeting(0);
        if (ft != nullptr) {
            updateSelectionArtifacts(ft);
        }
    }
    return ok;
}

void AppController::pruneFinishedWorkers() {
    for (int i = activeWorkerHandles.size() - 1; i >= 0; --i) {
        HANDLE h = reinterpret_cast<HANDLE>(activeWorkerHandles[i]);
        if (h == nullptr) {
            activeWorkerHandles.removeAt(i);
            continue;
        }
        if (WaitForSingleObject(h, 0) == WAIT_OBJECT_0) {
            CloseHandle(h);
            activeWorkerHandles.removeAt(i);
        }
    }
}

void AppController::update() {
    voice.update();
    pruneFinishedWorkers();

    if (syncLock != nullptr) {
        CRITICAL_SECTION* cs = reinterpret_cast<CRITICAL_SECTION*>(syncLock);
        EnterCriticalSection(cs);
        if (asyncReady && asyncGen == searchGeneration) {
            summaryText = asyncText;
            summaryStatus = asyncStatus;
            summaryUsedGemini = asyncUsedGemini;
            lastGeminiMs = asyncMs;
            summaryPending = false;
            asyncReady = false;
        }
        LeaveCriticalSection(cs);
    }
}

void AppController::getAutocomplete(const MyString& fullInput,
                                    DynamicArray<MyString>& outSuggestions,
                                    MyString& outLastWord) {
    outSuggestions.clear();
    outLastWord.clear();

    int end = fullInput.length() - 1;
    if (end < 0 || !myIsAlphaNum(fullInput[end])) return;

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

void AppController::updateSelectionArtifacts(TurnNode* target) {
    selectedTurn = target;
    contextWindow.clear();
    graphRecs.clear();
    dijkstraTrail.clear();
    lastDijkstraDist = -1.0;

    if (!target) return;

    turns.getContextWindow(target, 1, contextWindow);

    double g0 = SysUtil::qpcNowMs();
    graph.bfsRecommend(target->meetingIdx, 6, graphRecs);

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
            target->meetingIdx, pathTarget, dijkstraTrail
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
        backHistory.push(HistoryEntry(currentQuery, activeTeamFilter, selId));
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
        temporalBoost,
        10,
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
}

void AppController::selectResult(int idx) {
    if (idx < 0 || idx >= currentResults.size()) return;
    selectedResultIdx = idx;
    customGraphTargetIdx = -1;
    updateSelectionArtifacts(currentResults[idx].turn);
}

void AppController::jumpToMeeting(int meetingIdx) {
    if (meetingIdx < 0 || meetingIdx >= graph.getNodeCount()) return;
    TurnNode* firstTurn = findFirstTurnOfMeeting(meetingIdx);
    if (firstTurn != nullptr) {
        customGraphTargetIdx = -1;
        updateSelectionArtifacts(firstTurn);
    }
}

bool AppController::goBack(bool asyncLlm) {
    HistoryEntry prev;
    if (!backHistory.pop(prev)) return false;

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

void AppController::setTeamFilter(const MyString& teamFilter, bool asyncLlm) {
    activeTeamFilter = teamFilter.isEmpty() ? MyString("AUTO") : teamFilter;
    if (!currentQuery.isEmpty()) {
        executeSearch(currentQuery, activeTeamFilter, true, asyncLlm);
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
    if (InterlockedCompareExchange(&shuttingDown, 0, 0) != 0) return;

    double g0 = SysUtil::qpcNowMs();
    bool used = false;
    MyString st;
    MyString txt = gemini.synthesize(
        payload->query, payload->effTeam,
        payload->topHits, turns, true, used, st
    );
    double g1 = SysUtil::qpcNowMs();

    if (InterlockedCompareExchange(&shuttingDown, 0, 0) != 0) return;

    if (syncLock != nullptr) {
        CRITICAL_SECTION* cs = reinterpret_cast<CRITICAL_SECTION*>(syncLock);
        EnterCriticalSection(cs);
        if (InterlockedCompareExchange(&shuttingDown, 0, 0) == 0 &&
            payload->jobGen == searchGeneration) {
            asyncGen = payload->jobGen;
            asyncText = txt;
            asyncStatus = st;
            asyncUsedGemini = used;
            asyncMs = g1 - g0;
            asyncReady = true;
        }
        LeaveCriticalSection(cs);
    }
}

void AppController::launchAsyncSynthesis() {
    pruneFinishedWorkers();

    ++searchGeneration;
    if (syncLock != nullptr) {
        CRITICAL_SECTION* cs = reinterpret_cast<CRITICAL_SECTION*>(syncLock);
        EnterCriticalSection(cs);
        asyncReady = false;
        LeaveCriticalSection(cs);
    }

    AsyncWorkerPayload* payload = new AsyncWorkerPayload();
    payload->owner = this;
    payload->jobGen = searchGeneration;
    payload->query = currentQuery;
    payload->effTeam = effectiveTeamFilter;
    payload->topHits = currentResults;

    bool dummyUsed = false;
    MyString dummySt;
    summaryPending = true;
    summaryUsedGemini = false;
    summaryStatus = MyString("Refining via ") + gemini.getModelName() + "...";
    summaryText = gemini.synthesize(
        currentQuery, effectiveTeamFilter,
        currentResults, turns, false, dummyUsed, dummySt
    );

    HANDLE h = CreateThread(nullptr, 0, geminiWorkerProc, payload, 0, nullptr);
    if (h != nullptr) {
        activeWorkerHandles.pushBack(h);
    } else {
        delete payload;
        summaryPending = false;
        refreshSummary(false);
    }
}

void AppController::refreshSummary(bool asyncLlm) {
    if (currentResults.isEmpty()) {
        ++searchGeneration;
        summaryPending = false;
        summaryUsedGemini = false;
        summaryStatus = "No matching hits";
        summaryText = GeminiClient::buildOfflineSummary(
            currentQuery, effectiveTeamFilter, currentResults, turns
        );
        lastGeminiMs = 0.0;
        return;
    }

    if (asyncLlm && geminiEnabled && gemini.isConfigured()) {
        launchAsyncSynthesis();
        return;
    }

    ++searchGeneration;
    summaryPending = false;
    double g0 = SysUtil::qpcNowMs();
    summaryText = gemini.synthesize(
        currentQuery,
        effectiveTeamFilter,
        currentResults,
        turns,
        geminiEnabled,
        summaryUsedGemini,
        summaryStatus
    );
    double g1 = SysUtil::qpcNowMs();
    lastGeminiMs = summaryUsedGemini ? (g1 - g0) : 0.0;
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
            BM25Ranker::search(q, tf, true, 10, index, stopwords,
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
            int dst = (src + 7) % nNodes;
            graph.bfsRecommend(src, 5, tmpRecs);
            graph.dijkstraPath(src, dst, tmpPath);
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
