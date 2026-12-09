#include "AppController.h"
#include "SystemUtils.h"
#include <cmath>
#include <ctime>
#include <fstream>

// ============================================================================
// AppController.cpp — Pure Local C++ RAG, Graph & Pipeline Coordinator
// ----------------------------------------------------------------------------
// Orchestrates corpus ingestion, Trie autocomplete, O(1) team-partitioned
// BM25 + MaxHeap ranking with Grounding Gate, DoublyLinkedList [t-1, t, t+1]
// context, GroundedSynthesizer (zero LLM), WeightedGraph BFS + Dijkstra,
// Stack Back history, QPC PipelineTrace, and SAPI TTS.
// ============================================================================

namespace {

struct RelatedTermCand {
    MyString term;
    MyString stem;
    double score;

    RelatedTermCand() : term(""), stem(""), score(0.0) {}
    RelatedTermCand(const MyString& t, const MyString& s, double sc)
        : term(t), stem(s), score(sc) {}

    bool operator<(const RelatedTermCand& o) const {
        if (score != o.score) return score < o.score;
        return term < o.term;
    }
};

bool isTopicFillerWord(const MyString& tok) {
    static const char* const kFillers[] = {
        "same", "team", "session", "anymore", "six", "plus", "nine", "count",
        "one", "two", "three", "four", "five", "seven", "eight", "ten",
        "yeah", "okay", "well", "just", "like", "think", "know", "right",
        "actually", "really", "something", "thing", "things", "maybe",
        "kind", "sort", "stuff", "basically", "probably", "going", "want",
        "need", "mean", "make", "made", "look", "good", "very", "much",
        "what", "that", "this", "with", "from", "have", "they", "them",
        "will", "would", "could", "should", "about", "there", "their",
        "here", "then", "than", "also", "more", "some", "into", "only"
    };
    const int n = static_cast<int>(sizeof(kFillers) / sizeof(kFillers[0]));
    for (int i = 0; i < n; ++i) {
        if (tok.equals(kFillers[i])) return true;
    }
    return false;
}

bool isAmiCodeLike(const MyString& tok) {
    int n = tok.length();
    if (n != 6 && n != 7) return false;
    if (!myIsAlpha(tok[0]) || !myIsAlpha(tok[1])) return false;
    for (int i = 2; i < 6; ++i) {
        if (!myIsDigit(tok[i])) return false;
    }
    if (n == 7 && !myIsAlpha(tok[6])) return false;
    return true;
}

MyString stripSameTeamPrefixes(const MyString& raw) {
    MyString s = raw.trim();
    if (s.equalsIgnoreCase("same-team session")) return MyString("");

    int pos = s.find("same-team:", true);
    while (pos >= 0) {
        MyString left = s.substr(0, pos);
        MyString right = s.substr(pos + 10, s.length() - pos - 10);
        s = (left + MyString(" ") + right).trim();
        pos = s.find("same-team:", true);
    }
    pos = s.find("same-team session", true);
    while (pos >= 0) {
        MyString left = s.substr(0, pos);
        MyString right = s.substr(pos + 17, s.length() - pos - 17);
        s = (left + MyString(" ") + right).trim();
        pos = s.find("same-team session", true);
    }
    return s;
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
      currentResults(12),
      selectedResultIdx(-1),
      selectedTurn(nullptr),
      contextWindow(8),
      graphRecs(8),
      dijkstraTrail(8),
      customGraphTargetIdx(-1),
      lastDijkstraDist(-1.0),
      summaryStatus("Pure C++ RAG (Ready)"),
      lastBenchmarkReport(""),
      conversation(16),
      nextConvId(1),
      lastTrieMs(0.0),
      lastSearchMs(0.0),
      lastGraphMs(0.0),
      lastSynthesisMs(0.0),
      initialized(false) {}

AppController::~AppController() {
    voice.shutdown();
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

void AppController::update() {
    voice.update();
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
                                  bool appendConversation) {
    MyString trimmed = query.trim();
    if (trimmed.isEmpty()) return;

    if (pushHistory && !currentQuery.isEmpty()) {
        int selId = selectedTurn ? selectedTurn->turnId : -1;
        backHistory.push(HistoryEntry(currentQuery, activeTeamFilter, selId));
    }

    // 1. Stage 1: Scope & Tokenization (QPC)
    double t1Start = SysUtil::qpcNowMs();
    currentQuery = trimmed;
    activeTeamFilter = teamFilter.isEmpty() ? MyString("AUTO") : teamFilter;
    autoDetectedTeam = false;
    if (activeTeamFilter.equalsIgnoreCase("AUTO")) {
        effectiveTeamFilter = detectTeamFromQuery(currentQuery, autoDetectedTeam);
    } else {
        effectiveTeamFilter = activeTeamFilter;
    }

    DynamicArray<MyString> previewToks(16);
    tokenizeWords(currentQuery, previewToks);
    int previewStop = 0;
    for (int i = 0; i < previewToks.size(); ++i) {
        if (previewToks[i].length() < 2 || stopwords.contains(previewToks[i])) {
            ++previewStop;
        }
    }
    double normalizationMs = SysUtil::qpcNowMs() - t1Start;

    // 2. Stage 2: InvertedIndex Merge / HashTable Lookup Probe (QPC)
    double t2Start = SysUtil::qpcNowMs();
    const InvertedIndex* activeHash = &index;
    bool scopedHash = false;
    if (!effectiveTeamFilter.isEmpty() &&
        !effectiveTeamFilter.equalsIgnoreCase("ALL") &&
        !effectiveTeamFilter.equalsIgnoreCase("AUTO")) {
        MyString tKey = (effectiveTeamFilter.length() == 7)
            ? effectiveTeamFilter.substr(0, 6)
            : effectiveTeamFilter;
        const TeamIndexTable::TeamBucket* bkt = teamTable.lookupTeam(tKey);
        if (bkt && bkt->index) {
            activeHash = bkt->index;
            scopedHash = true;
        }
    }
    int lookupOps = 0;
    int postingsTouched = 0;
    for (int i = 0; i < previewToks.size(); ++i) {
        const MyString& tok = previewToks[i];
        if (tok.length() < 2 || stopwords.contains(tok)) continue;
        ++lookupOps;
        const InvertedIndex::Entry* e = activeHash->lookup(tok);
        if (e) postingsTouched += e->postings.size();
        MyString st = myStemToken(tok);
        if (!st.equals(tok)) {
            ++lookupOps;
            const InvertedIndex::Entry* se = activeHash->lookup(st);
            if (se) postingsTouched += se->postings.size();
        }
    }
    double retrievalMs = SysUtil::qpcNowMs() - t2Start;

    // 3. Stage 3: BM25 + Grounding Gate + MaxHeap Ranking (QPC)
    double avgdl = (stats.totalTurns > 0)
        ? static_cast<double>(stats.totalWords) / static_cast<double>(stats.totalTurns)
        : 12.0;

    double t3Start = SysUtil::qpcNowMs();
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
        &turnLookup,
        &graph
    );
    double rankingMs = SysUtil::qpcNowMs() - t3Start;
    lastSearchMs = rankingMs;

    // 4. Stage 4: Context [t-1, t, t+1], Graph & Pure-C++ Grounded Synthesis (QPC)
    double t4Start = SysUtil::qpcNowMs();
    customGraphTargetIdx = -1;
    if (!currentResults.isEmpty()) {
        selectedResultIdx = 0;
        updateSelectionArtifacts(currentResults[0].turn);
    } else {
        selectedResultIdx = -1;
        updateSelectionArtifacts(nullptr);
    }

    lastAnswer = GroundedSynthesizer::synthesize(
        currentQuery, effectiveTeamFilter, currentResults, lastDiag, turns, &stopwords
    );
    double synthesisMs = SysUtil::qpcNowMs() - t4Start;
    lastSynthesisMs = synthesisMs;

    summaryStatus = lastAnswer.hasSufficientEvidence
        ? MyString("Pure C++ RAG (Grounded)")
        : MyString("Pure C++ RAG (Insufficient Evidence)");

    // Build genuine PipelineTrace
    PipelineTrace trace;
    trace.diag = lastDiag;
    trace.totalMs = normalizationMs + retrievalMs + rankingMs + synthesisMs;

    MyString d1("tokens=");
    d1.appendInt(previewToks.size());
    d1.append(" (");
    d1.appendInt(previewStop);
    d1.append(" pruned) | scope=");
    d1.append(effectiveTeamFilter);
    if (autoDetectedTeam) d1.append(" [auto]");
    trace.steps.pushBack(TraceStep(MyString("1. Scope & Tokenization"), normalizationMs, d1));

    MyString d2 = scopedHash
        ? (MyString("TeamHash[") + effectiveTeamFilter + MyString("]"))
        : MyString("GlobalHash");
    d2.append(" | O(1) lookups=");
    d2.appendInt(lookupOps);
    d2.append(" | postings=");
    d2.appendInt(postingsTouched);
    trace.steps.pushBack(TraceStep(MyString("2. InvertedIndex Merge"), retrievalMs, d2));

    MyString d3;
    if (lastDiag.unknownScopeCode) d3.append("UNKNOWN_SCOPE");
    else if (lastDiag.usedSubstringFallback) d3.append("SUBSTR");
    else if (lastDiag.usedOrFallback) d3.append("OR");
    else d3.append("AND");
    d3.append(" | scanned=");
    d3.appendInt(lastDiag.scannedCorpusTurns);
    d3.append(" | hits=");
    d3.appendInt(currentResults.size());
    d3.append(" | coreCov=");
    d3.appendInt(static_cast<int>(lastDiag.coreCoverage * 100.0 + 0.5));
    d3.append("%");
    trace.steps.pushBack(TraceStep(MyString("3. BM25 + MaxHeap"), rankingMs, d3));

    MyString d4("ctx=");
    d4.appendInt(contextWindow.size());
    d4.append(" | citations=");
    d4.appendInt(lastAnswer.citations.size());
    d4.append(" | ");
    d4.append(lastAnswer.hasSufficientEvidence ? "Grounded" : "Insufficient");
    trace.steps.pushBack(TraceStep(MyString("4. Context & Synthesis"), synthesisMs, d4));

    for (int i = 0; i < currentResults.size() && i < 10; ++i) {
        TurnNode* t = currentResults[i].turn;
        if (!t) continue;
        EvidenceSnippet ev;
        ev.turn = t;
        ev.score = currentResults[i].finalScore;
        ev.isAndMatch = currentResults[i].isAndMatch;
        ev.cleanText = GroundedSynthesizer::cleanAsrDisfluencies(t->text);
        ev.citation = GroundedSynthesizer::formatCitation(t);
        trace.evidence.pushBack(ev);
    }
    lastTrace = trace;

    if (appendConversation) {
        ConversationTurn conv;
        conv.id = nextConvId++;
        conv.question = trimmed;
        conv.requestedTeamMode = activeTeamFilter;
        conv.effectiveTeam = effectiveTeamFilter;
        conv.answer = lastAnswer;
        conv.trace = trace;
        conv.hits = currentResults;
        conv.selectedHitIdx = selectedResultIdx;
        conv.contextWindow = contextWindow;
        conv.traceExpanded = false; // collapsed by default
        conversation.pushBack(conv);
    } else if (!conversation.isEmpty()) {
        // Sync matching conversation turn (or latest) without duplicating history
        int matchIdx = conversation.size() - 1;
        for (int i = conversation.size() - 1; i >= 0; --i) {
            if (conversation[i].question.equals(trimmed)) {
                matchIdx = i;
                break;
            }
        }
        conversation[matchIdx].requestedTeamMode = activeTeamFilter;
        conversation[matchIdx].effectiveTeam = effectiveTeamFilter;
        conversation[matchIdx].answer = lastAnswer;
        conversation[matchIdx].trace = trace;
        conversation[matchIdx].hits = currentResults;
        conversation[matchIdx].selectedHitIdx = selectedResultIdx;
        conversation[matchIdx].contextWindow = contextWindow;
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
    TurnNode* firstTurn = findFirstTurnOfMeeting(meetingIdx);
    if (firstTurn != nullptr) {
        customGraphTargetIdx = -1;
        updateSelectionArtifacts(firstTurn);
    }
}

bool AppController::goBack() {
    HistoryEntry prev;
    if (!backHistory.pop(prev)) return false;

    executeSearch(prev.query, prev.teamFilter, false, false);

    if (prev.selectedTurnId >= 0 && prev.selectedTurnId < turnLookup.size()) {
        TurnNode* restored = turnLookup[prev.selectedTurnId];
        for (int i = 0; i < currentResults.size(); ++i) {
            if (currentResults[i].turn == restored) {
                selectedResultIdx = i;
                break;
            }
        }
        updateSelectionArtifacts(restored);

        if (!conversation.isEmpty()) {
            int matchIdx = conversation.size() - 1;
            for (int i = conversation.size() - 1; i >= 0; --i) {
                if (conversation[i].question.equals(prev.query)) {
                    matchIdx = i;
                    break;
                }
            }
            conversation[matchIdx].selectedHitIdx = selectedResultIdx;
            conversation[matchIdx].contextWindow = contextWindow;
        }
    }
    return true;
}

void AppController::setTeamFilter(const MyString& teamFilter) {
    MyString nextFilter = teamFilter.isEmpty() ? MyString("AUTO") : teamFilter;
    bool changed = !nextFilter.equalsIgnoreCase(activeTeamFilter);
    if (!currentQuery.isEmpty()) {
        executeSearch(currentQuery, nextFilter, changed, changed);
    } else {
        activeTeamFilter = nextFilter;
    }
}

void AppController::setTemporalBoost(bool enabled) {
    temporalBoost = enabled;
    if (!currentQuery.isEmpty()) {
        executeSearch(currentQuery, activeTeamFilter, false, false);
    }
}

void AppController::toggleTraceExpanded(int convIdx) {
    if (convIdx < 0 || convIdx >= conversation.size()) return;
    conversation[convIdx].traceExpanded = !conversation[convIdx].traceExpanded;
}

void AppController::selectConversationHit(int convIdx, int hitIdx) {
    if (convIdx < 0 || convIdx >= conversation.size()) return;
    ConversationTurn& ct = conversation[convIdx];
    if (hitIdx < 0 || hitIdx >= ct.hits.size()) return;

    ct.selectedHitIdx = hitIdx;
    TurnNode* target = ct.hits[hitIdx].turn;
    turns.getContextWindow(target, 1, ct.contextWindow);

    if (convIdx == conversation.size() - 1) {
        currentResults = ct.hits;
        selectedResultIdx = hitIdx;
    }
    customGraphTargetIdx = -1;
    updateSelectionArtifacts(target);
}

void AppController::clearConversation() {
    conversation.clear();
    backHistory.clear();
    currentQuery.clear();
    currentResults.clear();
    lastDiag = SearchDiagnostics();
    lastAnswer = GroundedAnswer();
    lastTrace = PipelineTrace();
    selectedResultIdx = -1;
    contextWindow.clear();
    summaryStatus = MyString("Pure C++ RAG (Ready)");
    customGraphTargetIdx = -1;
    if (graph.getNodeCount() > 0) {
        TurnNode* ft = findFirstTurnOfMeeting(0);
        updateSelectionArtifacts(ft);
    } else {
        selectedTurn = nullptr;
        graphRecs.clear();
        dijkstraTrail.clear();
    }
}

MyString AppController::buildRelatedSearchQuery(int meetingIdx, MyString& outTeamScope) const {
    if (meetingIdx < 0 || meetingIdx >= graph.getNodeCount()) {
        outTeamScope = MyString("ALL");
        return MyString("");
    }

    const MeetingNode& node = graph.getNode(meetingIdx);
    outTeamScope = node.teamId;

    DynamicArray<MyString> edgeTokens(24);
    DynamicArray<MyString> tmpToks(16);

    auto collectFromTopics = [&](const MyString& rawTopics) {
        MyString cleaned = stripSameTeamPrefixes(rawTopics);
        if (cleaned.isEmpty()) return;
        tokenizeWords(cleaned, tmpToks);
        for (int i = 0; i < tmpToks.size(); ++i) {
            const MyString& tok = tmpToks[i];
            if (tok.length() < 3) continue;
            if (stopwords.contains(tok)) continue;
            if (isTopicFillerWord(tok)) continue;
            if (isAmiCodeLike(tok)) continue;
            if (!edgeTokens.contains(tok)) {
                edgeTokens.pushBack(tok);
            }
        }
    };

    // Outgoing edges
    for (int e = 0; e < node.adj.size(); ++e) {
        collectFromTopics(node.adj[e].sharedTopics);
    }
    // Incoming edges
    for (int u = 0; u < graph.getNodeCount(); ++u) {
        if (u == meetingIdx) continue;
        const MeetingNode& other = graph.getNode(u);
        for (int e = 0; e < other.adj.size(); ++e) {
            if (other.adj[e].targetIdx == meetingIdx) {
                collectFromTopics(other.adj[e].sharedTopics);
            }
        }
    }

    DynamicArray<RelatedTermCand> verified(16);
    DynamicArray<MyString> seenStems(16);

    auto countInMeeting = [&](const MyString& term, int& outGlobalDf) -> int {
        outGlobalDf = 0;
        const InvertedIndex::Entry* e = index.lookup(term);
        if (!e) return 0;
        outGlobalDf = e->postings.size();
        int mtf = 0;
        for (int p = 0; p < e->postings.size(); ++p) {
            TurnNode* tn = e->postings[p].turn;
            if (tn && tn->meetingIdx == meetingIdx) {
                mtf += e->postings[p].termFreq;
            }
        }
        return mtf;
    };

    double totalTurnsD = (stats.totalTurns > 0) ? static_cast<double>(stats.totalTurns) : 1.0;

    for (int i = 0; i < edgeTokens.size(); ++i) {
        const MyString& tok = edgeTokens[i];
        int gdf = 0;
        int mtf = countInMeeting(tok, gdf);
        if (mtf <= 0) continue;

        MyString st = myStemToken(tok);
        if (seenStems.contains(st)) continue;
        seenStems.pushBack(st);

        double idf = std::log((totalTurnsD + 1.0) / (static_cast<double>(gdf) + 0.5));
        double sc = (1.0 + std::log(static_cast<double>(mtf))) * idf;
        verified.pushBack(RelatedTermCand(tok, st, sc));
    }

    manualHeapSortDesc(verified);

    // Supplement from top-IDF substantive terms in meetingIdx's turns if < 2 remain
    if (verified.size() < 2) {
        const TeamIndexTable::TeamBucket* bkt = teamTable.lookupTeam(node.teamId);
        const DynamicArray<TurnNode*>* scanList = bkt ? &bkt->turns : &turnLookup;

        DynamicArray<MyString> uniqueMeetingTerms(128);
        DynamicArray<int> meetingTermCounts(128);
        DynamicArray<MyString> turnToks(48);

        for (int i = 0; i < scanList->size(); ++i) {
            TurnNode* tn = (*scanList)[i];
            if (!tn || tn->meetingIdx != meetingIdx) continue;
            tokenizeWords(tn->text, turnToks);
            for (int t = 0; t < turnToks.size(); ++t) {
                const MyString& tok = turnToks[t];
                if (tok.length() < 4) continue;
                if (stopwords.contains(tok) || isTopicFillerWord(tok) || isAmiCodeLike(tok)) continue;

                int idxFound = -1;
                for (int u = 0; u < uniqueMeetingTerms.size(); ++u) {
                    if (uniqueMeetingTerms[u].equals(tok)) {
                        idxFound = u;
                        break;
                    }
                }
                if (idxFound >= 0) {
                    meetingTermCounts[idxFound] += 1;
                } else if (uniqueMeetingTerms.size() < 400) {
                    uniqueMeetingTerms.pushBack(tok);
                    meetingTermCounts.pushBack(1);
                }
            }
        }

        DynamicArray<RelatedTermCand> turnCands(64);
        for (int u = 0; u < uniqueMeetingTerms.size(); ++u) {
            const MyString& tok = uniqueMeetingTerms[u];
            MyString st = myStemToken(tok);
            if (seenStems.contains(st)) continue;

            const InvertedIndex::Entry* ge = index.lookup(tok);
            if (!ge || ge->postings.isEmpty()) continue;
            int gdf = ge->postings.size();
            if (static_cast<double>(gdf) > 0.25 * totalTurnsD) continue;

            double idf = std::log((totalTurnsD + 1.0) / (static_cast<double>(gdf) + 0.5));
            double sc = (1.0 + std::log(static_cast<double>(meetingTermCounts[u]))) * idf;
            turnCands.pushBack(RelatedTermCand(tok, st, sc));
        }

        manualHeapSortDesc(turnCands);
        for (int i = 0; i < turnCands.size() && verified.size() < 3; ++i) {
            if (seenStems.contains(turnCands[i].stem)) continue;
            seenStems.pushBack(turnCands[i].stem);
            verified.pushBack(turnCands[i]);
        }
    }

    MyString query(node.meetingId);
    int limit = (verified.size() < 3) ? verified.size() : 3;
    for (int i = 0; i < limit; ++i) {
        query.pushBack(' ');
        query.append(verified[i].term);
    }
    return query;
}

void AppController::speakText(const MyString& text) {
    if (!text.isEmpty()) {
        voice.speakSingleText(text);
    }
}

void AppController::speakSelectedContext() {
    if (!contextWindow.isEmpty()) {
        voice.enqueueContextWindow(contextWindow);
    } else {
        MyString sp = GroundedSynthesizer::formatForSpeech(lastAnswer);
        if (!sp.isEmpty()) {
            voice.speakSingleText(sp);
        }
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
                               stats.totalTurns, avgdl, tmpRes, tmpDiag,
                               &teamTable, &turnLookup, &graph);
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
