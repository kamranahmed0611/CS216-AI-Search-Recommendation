#include <iostream>
#include <fstream>
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include "../modules/MyString.h"
#include "../modules/DynamicArray.h"
#include "../modules/DoublyLinkedList.h"
#include "../modules/Stack.h"
#include "../modules/Queue.h"
#include "../modules/Trie.h"
#include "../modules/HashTable.h"
#include "../modules/Heap.h"
#include "../modules/Graph.h"
#include "../modules/BM25Ranker.h"
#include "AppController.h"
#include "GeminiClient.h"
#include "VoiceEngine.h"

// ============================================================================
// test_runner.cpp — Automated Zero-STL Verification & Benchmark Suite
// ----------------------------------------------------------------------------
// Covers all 10 Option 2 ("Clean Textbook Edition") verification suites:
//   1. Unit tests for all 9 manual data structures
//   2. Memory-stress allocation/destruction cycles (20 cycles)
//   3. Denoised 27-meeting / 7-team corpus ingestion & role verification
//   4. Trie autocomplete + 1-edit backspace fallback
//   5. BM25Ranker Top-10 ranking, TeamIndexTable O(1) partition, ES2012a & TS3006
//   6. [t-1, t, t+1] context lookup (DoublyLinkedList::getContextWindow)
//   7. Stack goBack restoration
//   8. WeightedGraph 1-hop/2-hop BFS (Queue) & Dijkstra shortest path (MinHeap)
//   9. GeminiClient offline fallback (Summary/Decisions/Tone Cues) + live .env
//  10. VoiceEngine headless-safe init/stop check + benchmark log generation
// ============================================================================

static int gPassed = 0;
static int gFailed = 0;

static void check(bool cond, const char* name) {
    if (cond) {
        ++gPassed;
    } else {
        ++gFailed;
        std::cout << "  [FAIL] " << name << "\n";
    }
}

// Suite 1: Unit tests for all 9 manual data structures
void testManualDataStructures() {
    std::cout << "[Suite 1] All 9 Manual Data Structures...\n";

    // 1. MyString
    MyString s("  Hello World  ");
    MyString trimmed = s.trim();
    check(trimmed.equals("Hello World"), "MyString trim");
    check(trimmed.toLower().equals("hello world"), "MyString toLower");
    check(trimmed.containsIgnoreCase("WORLD"), "MyString containsIgnoreCase");

    MyString copy(trimmed);
    copy.append("!");
    check(trimmed.equals("Hello World"), "MyString deep copy independence");
    check(copy.equals("Hello World!"), "MyString append");
    check(MyString("TS3006d").endsWith("6d"), "MyString endsWith");
    check(MyString("ES2012a").startsWithIgnoreCase("es2012"), "MyString startsWithIgnoreCase");
    check(myParseInt(" -42 ") == -42, "myParseInt negative integer");
    check(myStemToken(MyString("batteries")).equals("battery"), "myStemToken ies -> y");
    check(myStemToken(MyString("buttons")).equals("button"), "myStemToken trailing s");
    check(myStemToken(MyString("TS3006d")).equals("ts3006d"), "myStemToken skips code with digits");

    // 2. DynamicArray
    DynamicArray<int> arr(2);
    for (int i = 0; i < 150; ++i) arr.pushBack(i * 3);
    check(arr.size() == 150 && arr[149] == 447, "DynamicArray 2x growth");
    arr.removeAt(0);
    check(arr.size() == 149 && arr[0] == 3, "DynamicArray removeAt");
    check(arr.contains(447) && !arr.contains(0), "DynamicArray contains");

    // 3. DoublyLinkedList
    DoublyLinkedList dll;
    TurnNode* t0 = dll.appendTurn(0, "ES2003a", "ES2003", 'a', "00:00:10", "Speaker A", "first line", 2);
    TurnNode* t1 = dll.appendTurn(0, "ES2003a", "ES2003", 'a', "00:00:20", "Speaker B", "second line", 2);
    TurnNode* t2 = dll.appendTurn(0, "ES2003a", "ES2003", 'a', "00:00:30", "Speaker C", "third line", 2);
    TurnNode* t3 = dll.appendTurn(1, "ES2003b", "ES2003", 'b', "00:00:05", "Speaker A", "next meeting", 2);
    check(dll.size() == 4, "DoublyLinkedList count");
    check(t1->prev == t0 && t1->next == t2, "DoublyLinkedList prev/next links");

    DynamicArray<TurnNode*> ctx;
    dll.getContextWindow(t1, 1, ctx);
    check(ctx.size() == 3 && ctx[0] == t0 && ctx[1] == t1 && ctx[2] == t2,
          "DoublyLinkedList [t-1, t, t+1] full window");
    dll.getContextWindow(t2, 1, ctx);
    check(ctx.size() == 2 && ctx[0] == t1 && ctx[1] == t2,
          "DoublyLinkedList context respects meeting boundary");
    (void)t3;

    // 4. Stack
    Stack<int> st;
    st.push(10); st.push(20); st.push(30);
    int val = 0;
    check(st.peek(val) && val == 30, "Stack LIFO peek");
    check(st.pop(val) && val == 30, "Stack LIFO pop 1");
    check(st.pop(val) && val == 20, "Stack LIFO pop 2");
    check(st.size() == 1 && !st.isEmpty(), "Stack size after pops");

    // 5. Queue
    Queue<int> q;
    q.enqueue(1); q.enqueue(2); q.enqueue(3);
    check(q.front(val) && val == 1, "Queue FIFO front");
    check(q.dequeue(val) && val == 1, "Queue FIFO dequeue 1");
    check(q.dequeue(val) && val == 2, "Queue FIFO dequeue 2");
    check(q.size() == 1 && !q.isEmpty(), "Queue size after dequeues");

    // 6. Trie
    Trie trie;
    trie.insert("banana", 5);
    trie.insert("band", 1);
    trie.insert("battery", 12);
    check(trie.contains("banana") && !trie.contains("ban"), "Trie contains");
    DynamicArray<MyString> sug;
    trie.getSuggestions("ba", sug, 5);
    check(sug.size() == 3 && sug[0].equals("battery") && sug[1].equals("banana"),
          "Trie frequency-ordered suggestions");
    trie.getSuggestions("bananx", sug, 3);
    check(!sug.isEmpty() && sug[0].equals("banana"), "Trie 1-edit backspace fuzzy fallback");

    // 7. HashTable (StopwordSet, InvertedIndex, TeamIndexTable)
    StopwordSet stops(31);
    stops.insert("The");
    stops.insert("and");
    check(stops.contains("the") && stops.contains("AND") && !stops.contains("titanium"),
          "StopwordSet O(1) lookup");

    DoublyLinkedList hDll;
    TurnNode* ha = hDll.appendTurn(0, "TS3006a", "TS3006", 'a', "00:01:00", "Speaker A", "lcd screen", 2);
    TurnNode* hb = hDll.appendTurn(1, "TS3006d", "TS3006", 'd', "00:10:00", "Speaker B", "lcd screen cost", 3);
    InvertedIndex idx(3); // intentional small bucket count to exercise chaining
    idx.addOccurrence("lcd", ha);
    idx.addOccurrence("lcd", hb);
    idx.addOccurrence("screen", ha);
    idx.addOccurrence("cost", hb);
    const InvertedIndex::Entry* lcdEntry = idx.lookup("lcd");
    check(lcdEntry != nullptr && lcdEntry->postings.size() == 2 && idx.getTermCount() == 3,
          "InvertedIndex chaining lookup");

    TeamIndexTable tIdx(19);
    tIdx.addTurn(ha);
    tIdx.addTurn(hb);
    tIdx.addTermOccurrence(MyString("TS3006"), MyString("lcd"), ha);
    tIdx.addTermOccurrence(MyString("TS3006"), MyString("lcd"), hb);
    const TeamIndexTable::TeamBucket* tsBkt = tIdx.lookupTeam(MyString("TS3006"));
    check(tIdx.getTeamCount() == 1 && tsBkt != nullptr && tsBkt->turns.size() == 2 &&
          tsBkt->index != nullptr && tsBkt->index->lookup("lcd") != nullptr,
          "TeamIndexTable partition lookup");

    // 8. Heap (MaxHeap, MinHeap, manualHeapSortDesc)
    MaxHeap<int> maxH;
    maxH.push(4); maxH.push(19); maxH.push(7); maxH.push(2);
    int top = 0;
    check(maxH.pop(top) && top == 19, "MaxHeap pop max");

    MinHeap<int> minH;
    minH.push(9); minH.push(2); minH.push(15); minH.push(5);
    check(minH.pop(top) && top == 2, "MinHeap pop min");

    DynamicArray<int> nums;
    nums.pushBack(3); nums.pushBack(11); nums.pushBack(1); nums.pushBack(8);
    manualHeapSortDesc(nums);
    check(nums[0] == 11 && nums[1] == 8 && nums[2] == 3 && nums[3] == 1, "manualHeapSortDesc");

    // 9. WeightedGraph (BFS & Dijkstra)
    WeightedGraph g;
    int m0 = g.addMeeting("TS3006a", "TS3006", 'a');
    int m1 = g.addMeeting("TS3006b", "TS3006", 'b');
    int m2 = g.addMeeting("TS3008c", "TS3008", 'c');
    int m3 = g.addMeeting("TS3009d", "TS3009", 'd');
    g.addUndirectedEdge(m0, m1, 10.0, "lcd");
    g.addUndirectedEdge(m1, m2, 5.0, "battery");
    g.addUndirectedEdge(m2, m3, 4.0, "cost");

    DynamicArray<GraphRec> recs;
    g.bfsRecommend(m0, 5, recs);
    check(recs.size() == 2 && recs[0].meetingId.equals("TS3006b") && recs[0].hops == 1 &&
          recs[1].meetingId.equals("TS3008c") && recs[1].hops == 2,
          "WeightedGraph 1-hop & 2-hop BFS");

    DynamicArray<int> path;
    double dist = g.dijkstraPath(m0, m3, path);
    check(dist > 0.0 && path.size() == 4 && path[0] == m0 && path[3] == m3,
          "WeightedGraph Dijkstra shortest path");
}

// Suite 2: Memory-stress allocation/destruction cycles (20 cycles)
void testMemoryStressCycles() {
    std::cout << "[Suite 2] Memory-Stress Allocation/Destruction (20 cycles)...\n";
    for (int cycle = 0; cycle < 20; ++cycle) {
        DoublyLinkedList dll;
        Trie trie;
        InvertedIndex idx(17);
        TeamIndexTable tTable(11);
        Stack<int> st;
        Queue<MyString> q;

        for (int i = 0; i < 100; ++i) {
            TurnNode* t = dll.appendTurn(0, "ES2003a", "ES2003", 'a', "00:00:01",
                                         "Speaker A", "rubber kinetic battery", 3);
            idx.addOccurrence("rubber", t);
            idx.addOccurrence("kinetic", t);
            tTable.addTurn(t);
            tTable.addTermOccurrence("ES2003", "rubber", t);
            trie.insert("rubber", 1);
            trie.insert("kinetic", 1);
            st.push(i);
            q.enqueue(MyString("rubber"));
        }
        check(dll.size() == 100 && st.size() == 100 && q.size() == 100,
              "Stress cycle allocation & cleanup");
    }
}

// Suites 3-10: End-to-end denoised 27-meeting / 7-team corpus, search, graph, LLM, voice & benchmarks
void testOption2CorpusAndPipeline() {
    std::cout << "[Suite 3] Denoised 27-Meeting / 7-Team Corpus Ingestion...\n";
    AppController app;
    bool ok = app.initialize(MyString("data"));
    check(ok, "AppController initialize on denoised 27-meeting corpus");

    const CorpusStats& st = app.getStats();
    std::cout << "  Corpus: " << st.totalMeetings << " meetings, "
              << app.getTeams().size() << " teams, "
              << st.totalTurns << " turns, "
              << st.totalWords << " words, "
              << st.uniqueVocab << " vocab, "
              << st.graphEdges << " graph edges\n";

    check(st.totalMeetings == 27, "Corpus totalMeetings == 27");
    check(app.getTeams().size() == 7, "Corpus teams.size() == 7");
    check(st.totalTurns > 1000, "Corpus ingested denoised turns (> 1000)");
    check(st.graphEdges > 0, "WeightedGraph constructed semantic edges (graphEdges > 0)");
    check(app.getPresets().size() == 8, "Loaded all 8 preset queries from data/test_queries.txt");

    int unknownRoleCount = 0;
    bool sawEs2012Pm = false;
    bool sawEs2012Ui = false;
    bool sawTs3006Pm = false;
    bool sawTs3008Mkt = false;
    const DynamicArray<TurnNode*>& allTurnPtrs = app.getTurnLookup();
    for (int i = 0; i < allTurnPtrs.size(); ++i) {
        TurnNode* tn = allTurnPtrs[i];
        if (!tn) continue;
        if (tn->speakerRole.equalsIgnoreCase("Team Member")) ++unknownRoleCount;
        if (tn->meetingId.equals("ES2012a") && tn->speaker.equals("Speaker A") &&
            tn->speakerRole.equals("Project Manager")) sawEs2012Pm = true;
        if (tn->meetingId.equals("ES2012a") && tn->speaker.equals("Speaker C") &&
            tn->speakerRole.equals("User Interface Designer")) sawEs2012Ui = true;
        if (tn->meetingId.equals("TS3006a") && tn->speaker.equals("Speaker A") &&
            tn->speakerRole.equals("Project Manager")) sawTs3006Pm = true;
        if (tn->meetingId.equals("TS3008d") && tn->speaker.equals("Speaker D") &&
            tn->speakerRole.equals("Marketing Expert")) sawTs3008Mkt = true;
    }
    check(unknownRoleCount == 0, "All 7 teams have verified speaker roles (unknownRoleCount == 0)");
    check(sawEs2012Pm && sawEs2012Ui && sawTs3006Pm && sawTs3008Mkt,
          "Spot-checked canonical speaker roles across ES2012, TS3006, TS3008");

    // Suite 4: Trie autocomplete + 1-edit fallback on corpus vocabulary
    std::cout << "[Suite 4] Trie Autocomplete + 1-Edit Fallback...\n";
    DynamicArray<MyString> autoSug;
    MyString lastWord;
    app.getAutocomplete(MyString("remote batt"), autoSug, lastWord);
    bool hasBattery = false;
    for (int i = 0; i < autoSug.size(); ++i) {
        if (autoSug[i].equals("battery")) hasBattery = true;
    }
    check(lastWord.equals("batt") && !autoSug.isEmpty() && hasBattery,
          "Trie corpus prefix autocomplete finds 'battery' for 'batt'");

    app.getAutocomplete(MyString("titaniumz"), autoSug, lastWord);
    bool hasTitanium = false;
    for (int i = 0; i < autoSug.size(); ++i) {
        if (autoSug[i].equals("titanium")) hasTitanium = true;
    }
    check(!autoSug.isEmpty() && hasTitanium,
          "Trie corpus 1-edit backspace fallback finds 'titanium' for 'titaniumz'");

    app.getAutocomplete(MyString("batt!"), autoSug, lastWord);
    check(lastWord.isEmpty() && autoSug.isEmpty(),
          "getAutocomplete ignores trailing punctuation ('batt!') cleanly");

    // Suite 5: BM25Ranker Top-10 ranking, TeamIndexTable O(1) partition, ES2012a & TS3006
    std::cout << "[Suite 5] BM25Ranker Top-10, TeamIndexTable, ES2012a & TS3006...\n";
    app.executeSearch(MyString("remote control design"), MyString("ALL"), false, false);
    const DynamicArray<SearchResult>& globalHits = app.getResults();
    bool sortedDesc = true;
    for (int i = 1; i < globalHits.size(); ++i) {
        if (globalHits[i].finalScore > globalHits[i - 1].finalScore) {
            sortedDesc = false;
            break;
        }
    }
    check(!globalHits.isEmpty() && globalHits.size() <= 10 && sortedDesc,
          "BM25Ranker global query returns <= 10 results sorted descending");

    // TS3006 LCD/speech retrieval + TeamIndexTable O(1) partition
    app.executeSearch(
        MyString("Team TS3006 planned both an LCD screen and speech recognition. When costs forced a cut, which did they drop, which did they keep, and why?"),
        MyString("AUTO"), false, false
    );
    check(app.getEffectiveTeamFilter().equals("TS3006"), "Auto-detect team resolves TS3006");
    check(app.getDiagnostics().usedTeamPartition, "TS3006 search uses TeamIndexTable O(1) partition");
    check(app.getDiagnostics().scannedCorpusTurns > 0 &&
              app.getDiagnostics().scannedCorpusTurns < app.getStats().totalTurns,
          "Team partition scopes scan below total corpus turns");
    const DynamicArray<SearchResult>& ts3006Hits = app.getResults();
    bool ts3006Relevant = false;
    for (int i = 0; i < ts3006Hits.size(); ++i) {
        TurnNode* tn = ts3006Hits[i].turn;
        if (tn && tn->teamId.equals("TS3006") &&
            (tn->text.containsIgnoreCase("lcd") || tn->text.containsIgnoreCase("l_c_d") ||
             tn->text.containsIgnoreCase("speech"))) {
            ts3006Relevant = true;
            break;
        }
    }
    check(!ts3006Hits.isEmpty() && ts3006Hits.size() <= 10 && ts3006Relevant,
          "TS3006 LCD/speech retrieval returns relevant Top-10 hits");

    // ES2012a favorite/favourite + homo sapien retrieval (pushHistory = true for Stack goBack test)
    app.executeSearch(
        MyString("In ES2012a, what favorite animal did Speaker A choose during the whiteboard exercise, and what tone did the team show?"),
        MyString("AUTO"), true, false
    );
    const DynamicArray<SearchResult>& es2012Hits = app.getResults();
    bool allEs2012a = !es2012Hits.isEmpty();
    bool foundHomoSapien = false;
    for (int i = 0; i < es2012Hits.size(); ++i) {
        if (!es2012Hits[i].turn->meetingId.equals("ES2012a")) allEs2012a = false;
        if (es2012Hits[i].turn->text.containsIgnoreCase("homo sapien")) {
            foundHomoSapien = true;
        }
    }
    check(allEs2012a && foundHomoSapien,
          "ES2012a favorite/favourite alignment retrieves 'homo sapien' turn");

    // Suite 6: [t-1, t, t+1] context lookup (DoublyLinkedList::getContextWindow)
    std::cout << "[Suite 6] [t-1, t, t+1] Context Lookup...\n";
    const DynamicArray<TurnNode*>& ctxWin = app.getContextWindow();
    TurnNode* selTurn = app.getSelectedTurn();
    bool validCtx = !ctxWin.isEmpty() && ctxWin.size() <= 3 && selTurn != nullptr && ctxWin.contains(selTurn);
    for (int i = 0; i < ctxWin.size(); ++i) {
        if (!ctxWin[i] || !ctxWin[i]->meetingId.equals(selTurn->meetingId)) {
            validCtx = false;
        }
    }
    check(validCtx, "AppController [t-1, t, t+1] context window matches selected turn meeting");

    if (es2012Hits.size() >= 2) {
        app.selectResult(1);
        check(app.getSelectedResultIdx() == 1 && app.getSelectedTurn() == es2012Hits[1].turn &&
                  app.getContextWindow().contains(es2012Hits[1].turn),
              "selectResult(1) updates selected turn and [t-1, t, t+1] context");
    }

    // Suite 7: Stack goBack restoration
    std::cout << "[Suite 7] Stack goBack Restoration...\n";
    check(app.getHistoryCount() >= 1, "Stack backHistory recorded prior search");
    check(app.goBack(false), "Stack goBack succeeds");
    check(app.getEffectiveTeamFilter().equals("TS3006"), "Stack goBack restores TS3006 query scope");
    check(app.getHistoryCount() == 0 && !app.goBack(false), "Stack goBack returns false when empty");

    // Suite 8: WeightedGraph 1-hop/2-hop BFS (Queue) and Dijkstra shortest path (MinHeap)
    std::cout << "[Suite 8] WeightedGraph 1-hop/2-hop BFS & Dijkstra...\n";
    const DynamicArray<GraphRec>& liveRecs = app.getGraphRecommendations();
    bool hopsValid = !liveRecs.isEmpty();
    for (int i = 0; i < liveRecs.size(); ++i) {
        if (liveRecs[i].hops < 1 || liveRecs[i].hops > 2) hopsValid = false;
    }
    check(hopsValid, "WeightedGraph BFS produces 1-hop/2-hop recommendations");

    const DynamicArray<int>& dTrail = app.getDijkstraTrail();
    TurnNode* curTurn = app.getSelectedTurn();
    check(curTurn != nullptr && !dTrail.isEmpty() && dTrail[0] == curTurn->meetingIdx &&
              app.getLastDijkstraDist() > 0.0,
          "WeightedGraph Dijkstra computes valid path from selected meeting");

    int customTarget = (curTurn && curTurn->meetingIdx == 0) ? 5 : 0;
    app.setCustomGraphTarget(customTarget);
    const DynamicArray<int>& customTrail = app.getDijkstraTrail();
    check(!customTrail.isEmpty() && customTrail[customTrail.size() - 1] == customTarget &&
              app.getLastDijkstraDist() > 0.0,
          "setCustomGraphTarget updates Dijkstra path to target meeting");

    app.jumpToMeeting(customTarget);
    check(app.getSelectedTurn() != nullptr && app.getSelectedTurn()->meetingIdx == customTarget,
          "jumpToMeeting recenters selected turn & graph node");

    // Suite 9: GeminiClient offline fallback (Summary:, Decisions:, Tone Cues:) + optional live .env
    std::cout << "[Suite 9] GeminiClient Offline Fallback & Optional Live Check...\n";
    app.setGeminiEnabled(false, false);
    app.executeSearch(
        MyString("Team TS3008 kinetic power vs battery remote concession"),
        MyString("TS3008"), false, false
    );
    const MyString& offlineOut = app.getSummaryText();
    check(!app.didSummaryUseGemini(), "Offline mode does not report Gemini usage");
    check(offlineOut.containsIgnoreCase("Summary:") &&
              offlineOut.containsIgnoreCase("Decisions:") &&
              offlineOut.containsIgnoreCase("Tone Cues:"),
          "GeminiClient offline fallback outputs Summary:, Decisions:, and Tone Cues:");

    DynamicArray<SearchResult> emptyHits;
    MyString emptyFallback = GeminiClient::buildOfflineSummary(
        MyString("nonexistent query"), MyString("ALL"), emptyHits, app.getTurns()
    );
    check(emptyFallback.containsIgnoreCase("Summary:") &&
              emptyFallback.containsIgnoreCase("Decisions:") &&
              emptyFallback.containsIgnoreCase("Tone Cues:"),
          "GeminiClient empty-hits fallback preserves all 3 sections");

    if (app.isGeminiConfigured()) {
        app.setGeminiEnabled(true, false);
        const MyString& liveOut = app.getSummaryText();
        std::cout << "  [LLM] " << app.getSummaryStatus().c_str() << "\n";
        check(app.didSummaryUseGemini(), "Live Gemini WinHTTP synthesis succeeded (.env configured)");
        check(liveOut.containsIgnoreCase("Summary:") &&
                  liveOut.containsIgnoreCase("Decisions:") &&
                  liveOut.containsIgnoreCase("Tone Cues:"),
              "Live Gemini response contains Summary:, Decisions:, and Tone Cues:");
    } else {
        std::cout << "  [LLM] .env not configured -> verified deterministic offline C++ fallback.\n";
    }

    // Suite 10: VoiceEngine headless-safe init/stop check + benchmark log generation
    std::cout << "[Suite 10] VoiceEngine Headless Safety & Benchmark Log...\n";
    VoiceEngine ve;
    bool voiceOk = ve.init();
    (void)voiceOk; // Do NOT require true in headless/no-audio-device environments
    ve.update();
    ve.stop();
    ve.shutdown();
    app.stopSpeaking();
    check(!ve.isSpeaking() && ve.queuedCount() == 0,
          "VoiceEngine headless-safe init/update/stop/shutdown completes without crash");

    const char* tmpDir = "C:\\Users\\Kamran\\.gemini\\antigravity\\scratch\\teamwork_tmp";
    CreateDirectoryA(tmpDir, nullptr);
    const char* scratchBench = "C:\\Users\\Kamran\\.gemini\\antigravity\\scratch\\teamwork_tmp\\bench.txt";

    MyString benchReport;
    bool saved = app.runAndSaveBenchmarks(MyString(scratchBench), benchReport);
    bool cleanupLocal = false;
    const char* activeBenchPath = scratchBench;
    if (!saved) {
        activeBenchPath = "tmp_bench_verify.txt";
        cleanupLocal = true;
        saved = app.runAndSaveBenchmarks(MyString(activeBenchPath), benchReport);
    }

    bool fileReadable = false;
    {
        std::ifstream fin(activeBenchPath);
        fileReadable = fin.is_open() && fin.peek() != std::ifstream::traits_type::eof();
    }
    if (cleanupLocal) {
        DeleteFileA(activeBenchPath);
    }

    check(saved && fileReadable, "Benchmark log generated and verified");
    check(benchReport.containsIgnoreCase("27 meetings") &&
              benchReport.containsIgnoreCase("WeightedGraph BFS"),
          "Benchmark report reflects 27-meeting corpus & graph timings");
    std::cout << "\n" << benchReport.c_str() << "\n";
}

int main() {
    testManualDataStructures();
    testMemoryStressCycles();
    testOption2CorpusAndPipeline();

    std::cout << "========================================\n";
    std::cout << "Tests Passed: " << gPassed << " | Failed: " << gFailed << "\n";
    std::cout << "========================================\n";
    return (gFailed == 0) ? 0 : 1;
}
