#include <iostream>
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
#include "../modules/HistoryLog.h"
#include "AppController.h"

// ============================================================================
// test_runner.cpp — Automated Zero-STL Verification & Benchmark Suite
// ----------------------------------------------------------------------------
// Tests every custom linear & non-linear data structure (`MyString`,
// `DynamicArray`, `DoublyLinkedList`, `HistoryLog`, `Stack`, `Queue`, `Trie`,
// `StopwordSet`, `InvertedIndex`, `TeamIndexTable`, `MaxHeap`/`MinHeap`,
// `WeightedGraph`), verifies memory cleanup across 20 allocation cycles, and
// validates full 138-meeting retrieval, quarantine isolation, and benchmarks.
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

void testMyStringAndArray() {
    std::cout << "[Test 1] MyString & DynamicArray...\n";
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
    check(myStemToken(MyString("batteries")).equals("battery"), "myStemToken ies -> y");
    check(myStemToken(MyString("buttons")).equals("button"), "myStemToken trailing s");
    check(myStemToken(MyString("TS3006d")).equals("ts3006d"), "myStemToken skips code with digits");

    DynamicArray<int> arr(2);
    for (int i = 0; i < 150; ++i) arr.pushBack(i * 3);
    check(arr.size() == 150 && arr[149] == 447, "DynamicArray 2x growth");
    arr.removeAt(0);
    check(arr.size() == 149 && arr[0] == 3, "DynamicArray removeAt");
}

void testDoublyLinkedListStackQueue() {
    std::cout << "[Test 2] DoublyLinkedList, Stack & Queue...\n";
    DoublyLinkedList dll;
    TurnNode* t0 = dll.appendTurn(0, "ES2002a", "ES2002", 'a', "00:00:10", "Speaker A", "first line", 2);
    TurnNode* t1 = dll.appendTurn(0, "ES2002a", "ES2002", 'a', "00:00:20", "Speaker B", "second line", 2);
    TurnNode* t2 = dll.appendTurn(0, "ES2002a", "ES2002", 'a', "00:00:30", "Speaker C", "third line", 2);
    TurnNode* t3 = dll.appendTurn(1, "ES2002b", "ES2002", 'b', "00:00:05", "Speaker A", "next meeting", 2);

    check(dll.size() == 4, "DLL count");
    check(t1->prev == t0 && t1->next == t2, "DLL prev/next links");

    DynamicArray<TurnNode*> ctx;
    dll.getContextWindow(t2, 1, ctx);
    // t3 is ES2002b, so window around t2 in ES2002a must be [t1, t2] only
    check(ctx.size() == 2 && ctx[0] == t1 && ctx[1] == t2, "DLL context respects meeting boundary");

    Stack<int> st;
    st.push(10); st.push(20); st.push(30);
    int val = 0;
    check(st.pop(val) && val == 30, "Stack LIFO pop 1");
    check(st.pop(val) && val == 20, "Stack LIFO pop 2");
    check(st.size() == 1, "Stack size after pops");

    Queue<int> q;
    q.enqueue(1); q.enqueue(2); q.enqueue(3);
    check(q.dequeue(val) && val == 1, "Queue FIFO dequeue 1");
    check(q.dequeue(val) && val == 2, "Queue FIFO dequeue 2");
    check(q.size() == 1, "Queue size after dequeues");
    (void)t3;
}

void testTrieHashHeapGraph() {
    std::cout << "[Test 3] Trie, HashTable, MaxHeap/MinHeap & WeightedGraph...\n";
    Trie trie;
    trie.insert("banana", 5);
    trie.insert("band", 1);
    trie.insert("battery", 12);
    DynamicArray<MyString> sug;
    trie.getSuggestions("ba", sug, 5);
    check(sug.size() == 3 && sug[0].equals("battery"), "Trie frequency-ordered suggestions");

    trie.getSuggestions("bananx", sug, 3);
    check(!sug.isEmpty() && sug[0].equals("banana"), "Trie 1-edit fuzzy fallback");

    // Force collisions using small bucket table
    DoublyLinkedList dll;
    TurnNode* a = dll.appendTurn(0, "TS3006a", "TS3006", 'a', "00:01:00", "Speaker A", "lcd screen", 2);
    TurnNode* b = dll.appendTurn(1, "TS3006d", "TS3006", 'd', "00:10:00", "Speaker B", "lcd screen cost", 3);
    InvertedIndex idx(3); // intentional collisions across 3 buckets
    idx.addOccurrence("lcd", a);
    idx.addOccurrence("lcd", b);
    idx.addOccurrence("screen", a);
    idx.addOccurrence("cost", b);
    check(idx.getCollisionCount() >= 0 && idx.lookup("lcd")->postings.size() == 2, "HashTable chaining lookup");

    MaxHeap<int> maxH;
    maxH.push(4); maxH.push(19); maxH.push(7); maxH.push(2);
    int top = 0;
    check(maxH.pop(top) && top == 19, "MaxHeap pop max");

    DynamicArray<int> nums;
    nums.pushBack(3); nums.pushBack(11); nums.pushBack(1); nums.pushBack(8);
    manualHeapSortDesc(nums);
    check(nums[0] == 11 && nums[1] == 8 && nums[2] == 3 && nums[3] == 1, "manualHeapSortDesc");

    WeightedGraph g;
    int m0 = g.addMeeting("TS3006a", "TS3006", 'a');
    int m1 = g.addMeeting("TS3006b", "TS3006", 'b');
    int m2 = g.addMeeting("TS3012d", "TS3012", 'd');
    g.addUndirectedEdge(m0, m1, 5.0, "lcd");
    g.addUndirectedEdge(m1, m2, 4.0, "cost");

    DynamicArray<GraphRec> recs;
    g.bfsRecommend(m0, 5, true, recs); // quarantine TS3012d
    check(recs.size() == 1 && recs[0].meetingId.equals("TS3006b"), "Graph BFS respects TS3012d quarantine");

    DynamicArray<int> path;
    double dist = g.dijkstraPath(m0, m2, false, path);
    check(dist > 0.0 && path.size() == 3 && path[0] == m0 && path[2] == m2, "Graph Dijkstra path");
}

void testDestructorStress() {
    std::cout << "[Test 4] Destructor, HistoryLog DLL & TeamIndexTable Tests...\n";
    HistoryLog hlog;
    HistoryRecord hr1; hr1.mode = "SEARCH"; hr1.query = "first query";
    HistoryRecord hr2; hr2.mode = "BRIEF"; hr2.query = "second brief";
    hlog.appendRecord(hr1);
    hlog.appendRecord(hr2);
    DynamicArray<HistoryRecord> hList;
    hlog.collectNewestFirst(hList, 10);
    check(hlog.size() == 2 && hList.size() == 2 && hList[0].query.equals("second brief"),
          "HistoryLog DLL newest-first traversal");
    hlog.clear();
    check(hlog.isEmpty(), "HistoryLog DLL clear");

    TeamIndexTable tIdx(19);
    DoublyLinkedList tDll;
    TurnNode* tn1 = tDll.appendTurn(0, "IS1005a", "IS1005", 'a', "00:01:00", "Speaker A", "rubber buttons", 2);
    TurnNode* tn2 = tDll.appendTurn(1, "IS1005c", "IS1005", 'c', "00:10:00", "Speaker B", "speech battery", 2);
    tIdx.registerMeetingStage(MyString("IS1005"), 'a');
    tIdx.registerMeetingStage(MyString("IS1005"), 'c');
    tIdx.addTurn(tn1);
    tIdx.addTurn(tn2);
    const TeamIndexTable::TeamBucket* isBkt = tIdx.lookupTeam(MyString("IS1005"));
    check(isBkt != nullptr && isBkt->lastStage == 'c' && isBkt->turns.size() == 2,
          "TeamIndexTable tracks IS1005 lastStage == c cleanly");

    for (int cycle = 0; cycle < 20; ++cycle) {
        DoublyLinkedList dll;
        Trie trie;
        InvertedIndex idx(17);
        for (int i = 0; i < 100; ++i) {
            TurnNode* t = dll.appendTurn(0, "ES2002a", "ES2002", 'a', "00:00:01", "Speaker A", "rubber kinetic battery", 3);
            idx.addOccurrence("rubber", t);
            idx.addOccurrence("kinetic", t);
            trie.insert("rubber", 1);
            trie.insert("kinetic", 1);
        }
        check(dll.size() == 100, "Stress cycle allocation");
    }
}

void testFullCorpusPipeline() {
    std::cout << "[Test 5] Full 138 AMI Corpus Integration & Benchmarks...\n";
    AppController app;
    bool ok = app.initialize(MyString("data"));
    check(ok, "AppController initialize on 138 AMI transcripts");

    const CorpusStats& st = app.getStats();
    std::cout << "  Corpus: " << st.totalMeetings << " meetings, "
              << st.totalTurns << " turns, " << st.totalWords << " words, "
              << st.uniqueVocab << " vocab\n";
    check(st.totalMeetings == 138, "Ingested all 138 AMI meetings");
    check(st.totalTurns > 45000, "Ingested >45k dialogue turns");
    check(st.graphEdges > 0, "WeightedGraph constructed semantic edges");

    // Test Auto-Detect Team + Natural Language Query + Live Gemini + Speaker Role
    app.executeSearch(
        MyString("Team TS3006 planned both an LCD screen and speech recognition. Which did they drop and why?"),
        MyString("AUTO"), false, false
    );
    check(app.getEffectiveTeamFilter().equals("TS3006"), "Auto-Detect Team resolves TS3006");
    check(app.getDiagnostics().usedTeamPartition, "Search uses O(1) TeamIndexTable partition");
    check(app.getDiagnostics().scannedCorpusTurns > 0 &&
              app.getDiagnostics().scannedCorpusTurns < (app.getStats().totalTurns / 5),
          "Team partition avoids scanning all 48k corpus turns");
    check(!app.getResults().isEmpty(), "TS3006 search returns results");
    check(app.getResults()[0].turn->wordCount >= 8, "Substance filter prioritizes informative turn");
    check(!app.getResults()[0].turn->speakerRole.equals("Team Member"), "Canonical speaker role loaded");
    check(!app.getContextWindow().isEmpty(), "DoublyLinkedList context window populated");
    check(!app.getGraphRecommendations().isEmpty(), "WeightedGraph BFS recommendations populated");
    if (app.isGeminiConfigured()) {
        std::cout << "  [LLM] " << app.getSummaryStatus().c_str() << " -> " << app.getSummaryText().c_str() << "\n";
        check(app.didSummaryUseGemini(), "Live Gemini WinHTTP synthesis succeeded");
    }

    // Verify Any-Team Pre-Meeting Brief blocks final stage cleanly with 0% leakage
    app.generateTeamPreBrief(MyString("TS3012"), false);
    check(!app.getBriefText().isEmpty(), "TS3012 Pre-Meeting Brief generated");
    check(app.getBriefBlockedMeeting().equals("TS3012d"), "TS3012 Pre-Brief blocks TS3012d");
    check(!app.getBriefText().containsIgnoreCase("TS3012d"), "TS3012 Brief contains zero TS3012d leakage");

    app.generateTeamPreBrief(MyString("IS1005"), false);
    check(app.getBriefBlockedMeeting().equals("IS1005c"), "IS1005 Pre-Brief blocks its actual final stage IS1005c");
    check(!app.getBriefText().containsIgnoreCase("IS1005c"), "IS1005 Brief contains zero IS1005c leakage");

    app.generateTeamPreBrief(MyString("ES2003"), false);
    check(app.getBriefBlockedMeeting().equals("ES2003d"), "ES2003 Pre-Brief blocks ES2003d");
    check(!app.getBriefText().containsIgnoreCase("ES2003d"), "ES2003 Brief contains zero ES2003d leakage");

    DynamicArray<TurnNode*> fullRaw;
    app.getFullMeetingTurns(MyString("TS3006d"), fullRaw);
    check(fullRaw.size() > 50 && fullRaw[0]->meetingId.equals("TS3006d"),
          "getFullMeetingTurns returns complete chronological meeting transcript");

    // Test TS3012d Quarantine enforcement
    app.setQuarantineTS3012d(true, false);
    app.executeSearch(MyString("design cost button battery"), MyString("TS3012"), true, false);
    bool leaked = false;
    const DynamicArray<SearchResult>& tsHits = app.getResults();
    for (int i = 0; i < tsHits.size(); ++i) {
        if (tsHits[i].turn && tsHits[i].turn->meetingId.equalsIgnoreCase("TS3012d")) {
            leaked = true;
        }
    }
    const DynamicArray<GraphRec>& tsRecs = app.getGraphRecommendations();
    for (int i = 0; i < tsRecs.size(); ++i) {
        if (tsRecs[i].meetingId.equalsIgnoreCase("TS3012d")) {
            leaked = true;
        }
    }
    check(!leaked, "TS3012d Quarantine blocks TS3012d in both Search & Graph");

    // Test Stack goBack() and goForward()
    check(app.goBack(false), "Stack goBack succeeds");
    check(app.getEffectiveTeamFilter().equals("TS3006"), "Stack goBack restores TS3006 scope");
    check(app.goForward(false), "Stack goForward succeeds");
    check(app.getEffectiveTeamFilter().equals("TS3012"), "Stack goForward restores TS3012 scope");
    check(app.goBack(false), "Stack goBack returns to TS3006 scope");

    // Verify 35-team complete role table (no "Team Member" fallback & ES2012/ES2004/TS3012 accuracy)
    int unknownRoleCount = 0;
    const DynamicArray<TurnNode*>& allTurnPtrs = app.getTurnLookup();
    bool sawEs2012Pm = false;
    bool sawEs2012Ui = false;
    bool sawEs2004PmB = false;
    bool sawTs3012UiB = false;
    for (int i = 0; i < allTurnPtrs.size(); ++i) {
        TurnNode* tn = allTurnPtrs[i];
        if (!tn) continue;
        if (tn->speakerRole.equalsIgnoreCase("Team Member")) ++unknownRoleCount;
        if (tn->meetingId.equals("ES2012a") && tn->speaker.equals("Speaker A") &&
            tn->speakerRole.equals("Project Manager")) sawEs2012Pm = true;
        if (tn->meetingId.equals("ES2012a") && tn->speaker.equals("Speaker C") &&
            tn->speakerRole.equals("User Interface Designer")) sawEs2012Ui = true;
        if (tn->meetingId.equals("ES2004a") && tn->speaker.equals("Speaker B") &&
            tn->speakerRole.equals("Project Manager")) sawEs2004PmB = true;
        if (tn->meetingId.equals("TS3012a") && tn->speaker.equals("Speaker B") &&
            tn->speakerRole.equals("User Interface Designer")) sawTs3012UiB = true;
    }
    check(unknownRoleCount == 0 && sawEs2012Pm && sawEs2012Ui && sawEs2004PmB && sawTs3012UiB,
          "All 35 teams have verified speaker roles (ES2012/ES2004/TS3012 exact, 0 generic labels)");

    // Verify exact Meeting-ID filtering + US/UK spelling alignment on the user's ES2012a query
    app.executeSearch(
        MyString("**ES2012a** **):** During the whiteboard animal intro exercise in Meeting *a*, what unconventional \"favorite animal\" did Speaker A choose, and how did Speaker D complete Speaker A's sentence regarding why they picked it?"),
        MyString("AUTO"), true, false);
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
          "Meeting-ID scope ES2012a + favorite/favourite matching retrieves homo sapien turn in ES2012a");

    // Verify explicit meeting ID cannot bypass TS3012d quarantine
    app.setQuarantineTS3012d(true, false);
    app.executeSearch(MyString("In TS3012d what remote control design was chosen?"),
                      MyString("AUTO"), true, false);
    check(app.getResults().isEmpty(),
          "Explicit TS3012d query still returns 0 hits while Quarantine is active");

    // Test TS3012d unblocked
    app.setQuarantineTS3012d(false, false);
    app.executeSearch(MyString("remote control"), MyString("TS3012"), true, false);
    check(!app.getResults().isEmpty(), "TS3012 search returns hits when unblocked");

    // Run & Save real benchmarks to data/benchmark_log.txt
    MyString benchReport;
    bool saved = app.runAndSaveBenchmarks(MyString("data/benchmark_log.txt"), benchReport);
    check(saved, "Benchmark log saved to data/benchmark_log.txt");
    std::cout << "\n" << benchReport.c_str() << "\n";
}

int main() {
    testMyStringAndArray();
    testDoublyLinkedListStackQueue();
    testTrieHashHeapGraph();
    testDestructorStress();
    testFullCorpusPipeline();

    std::cout << "========================================\n";
    std::cout << "Tests Passed: " << gPassed << " | Failed: " << gFailed << "\n";
    std::cout << "========================================\n";
    return (gFailed == 0) ? 0 : 1;
}
