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
#include "GroundedSynthesizer.h"
#include "VoiceEngine.h"

// ============================================================================
// test_runner.cpp — Automated Zero-STL, Zero-LLM Acceptance & Regression Suite
// ----------------------------------------------------------------------------
// Covers all 10 pure-C++ verification suites:
//   1. Unit tests for all 9 manual data structures + silent-'e' & tokenization
//   2. Memory-stress allocation/destruction cycles (20 cycles)
//   3. Denoised 27-meeting / 7-team corpus ingestion & role verification
//   4. Trie autocomplete + 1-edit backspace fallback
//   5. BM25Ranker Top-10, TeamIndexTable O(1) partition & spoken-number alignment
//   6. [t-1, t, t+1] context lookup (DoublyLinkedList::getContextWindow)
//   7. Stack goBack, PipelineTrace QPC timings & ConversationTurn contracts
//   8. WeightedGraph BFS, Dijkstra & Graph-to-Search jump across 27 meetings
//   9. Pure-C++ Grounded RAG: 8 presets, ASR cleanup & adversarial rejection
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

static bool hasNoImmediateExactWordRepeat(const MyString& text) {
    DynamicArray<MyString> rawToks(48);
    MyString curr;
    for (int i = 0; i < text.length(); ++i) {
        char c = text[i];
        if (myIsSpace(c)) {
            if (!curr.isEmpty()) {
                rawToks.pushBack(curr);
                curr.clear();
            }
        } else {
            curr.pushBack(c);
        }
    }
    if (!curr.isEmpty()) rawToks.pushBack(curr);

    for (int i = 0; i + 1 < rawToks.size(); ++i) {
        const MyString& a = rawToks[i];
        const MyString& b = rawToks[i + 1];
        bool aClean = !a.isEmpty();
        bool bClean = !b.isEmpty();
        for (int k = 0; k < a.length(); ++k) {
            if (!myIsAlpha(a[k])) { aClean = false; break; }
        }
        for (int k = 0; k < b.length(); ++k) {
            if (!myIsAlpha(b[k])) { bClean = false; break; }
        }
        if (aClean && bClean && a.equalsIgnoreCase(b)) {
            return false;
        }
    }
    return true;
}

// Suite 1: Unit tests for all 9 manual data structures + tokenization + stemming
void testManualDataStructures() {
    std::cout << "[Suite 1] All 9 Manual Data Structures, Tokenization & Stemming...\n";

    // 1. MyString + myStemToken + tokenizeWords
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

    // Existing stemmer invariants
    check(myStemToken(MyString("batteries")).equals("battery"), "myStemToken ies -> y");
    check(myStemToken(MyString("buttons")).equals("button"), "myStemToken trailing s");
    check(myStemToken(MyString("TS3006d")).equals("ts3006d"), "myStemToken skips code with digits");

    // Silent-'e' & "use" unification checks
    check(myStemToken(MyString("use")).equals("use") &&
              myStemToken(MyString("used")).equals("use") &&
              myStemToken(MyString("using")).equals("use"),
          "myStemToken unifies use/used/using -> use");
    check(myStemToken(MyString("decide")).equals("decid") &&
              myStemToken(MyString("decided")).equals("decid"),
          "myStemToken silent-e unifies decide/decided");
    check(myStemToken(MyString("replace")).equals("replac") &&
              myStemToken(MyString("replaced")).equals("replac"),
          "myStemToken silent-e unifies replace/replaced");
    check(myStemToken(MyString("propose")).equals("propos") &&
              myStemToken(MyString("proposed")).equals("propos"),
          "myStemToken silent-e unifies propose/proposed");
    check(myStemToken(MyString("concede")).equals("conced") &&
              myStemToken(MyString("conceded")).equals("conced"),
          "myStemToken silent-e unifies concede/conceded");
    check(myStemToken(MyString("force")).equals("forc") &&
              myStemToken(MyString("forced")).equals("forc"),
          "myStemToken silent-e unifies force/forced");
    check(myStemToken(MyString("prices")).equals("pric") &&
              myStemToken(MyString("price")).equals("pric"),
          "myStemToken silent-e unifies price/prices");
    check(myStemToken(MyString("features")).equals("featur") &&
              myStemToken(MyString("feature")).equals("featur"),
          "myStemToken silent-e unifies feature/features");
    check(myStemToken(MyString("agree")).equals("agree") &&
              myStemToken(MyString("value")).equals("value") &&
              myStemToken(MyString("simple")).equals("simple") &&
              myStemToken(MyString("where")).equals("where"),
          "myStemToken guards vowel+e, -le, and where");

    // Tokenization contracts (acronyms, contractions, decimals)
    DynamicArray<MyString> toks(16);
    tokenizeWords(MyString("L_C_D_ T_V_ don't Adam's 12.50 end."), toks);
    check(toks.size() == 6 &&
              toks[0].equals("lcd") &&
              toks[1].equals("tv") &&
              toks[2].equals("dont") &&
              toks[3].equals("adams") &&
              toks[4].equals("12.50") &&
              toks[5].equals("end"),
          "tokenizeWords merges acronyms, joins apostrophes, preserves 12.50");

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

// Suites 3-10: End-to-end 27-meeting / 7-team corpus, RAG, trace, graph, voice & benchmarks
void testPureCppCorpusAndRagPipeline() {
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

    // Suite 5: BM25Ranker Top-10, TeamIndexTable O(1) partition & Spoken-Number Alignment
    std::cout << "[Suite 5] BM25Ranker Top-10, TeamIndexTable & Spoken-Number Alignment...\n";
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
        MyString("AUTO"), false, true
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

    // ES2012a favorite/favourite + homo sapien retrieval (pushHistory = true, appendConversation = true)
    app.executeSearch(
        MyString("In ES2012a, what favorite animal did Speaker A choose during the whiteboard exercise, and what tone did the team show?"),
        MyString("AUTO"), true, true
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

    // Spoken-number & decimal alignment queries
    app.executeSearch(MyString("89"), MyString("IS1002"), false, false);
    bool hit89 = false;
    for (int i = 0; i < app.getResults().size(); ++i) {
        TurnNode* tn = app.getResults()[i].turn;
        if (tn && tn->meetingId.equals("IS1002b") &&
            tn->text.containsIgnoreCase("eighty-nine")) {
            hit89 = true;
            break;
        }
    }
    check(app.getDiagnostics().hasSufficientEvidence && hit89,
          "Spoken-number alignment: '89' retrieves IS1002b 'eighty-nine'");

    app.executeSearch(MyString("12.20"), MyString("ES2015"), false, false);
    bool hit1220 = false;
    for (int i = 0; i < app.getResults().size(); ++i) {
        TurnNode* tn = app.getResults()[i].turn;
        if (tn && tn->meetingId.equals("ES2015d") &&
            tn->text.containsIgnoreCase("twelve twenty")) {
            hit1220 = true;
            break;
        }
    }
    check(app.getDiagnostics().hasSufficientEvidence && hit1220,
          "Decimal alignment: '12.20' retrieves ES2015d 'twelve twenty'");

    app.executeSearch(MyString("12.50"), MyString("IS1002"), false, false);
    bool hit1250 = false;
    for (int i = 0; i < app.getResults().size(); ++i) {
        TurnNode* tn = app.getResults()[i].turn;
        if (tn && tn->meetingId.equals("IS1002d") &&
            tn->text.containsIgnoreCase("twelve fifty")) {
            hit1250 = true;
            break;
        }
    }
    check(app.getDiagnostics().hasSufficientEvidence && hit1250,
          "Decimal alignment: '12.50' retrieves IS1002d 'twelve fifty'");

    app.executeSearch(MyString("25"), MyString("IS1002"), false, false);
    bool hit25 = false;
    for (int i = 0; i < app.getResults().size(); ++i) {
        TurnNode* tn = app.getResults()[i].turn;
        if (tn && tn->meetingId.equals("IS1002b") &&
            tn->text.containsIgnoreCase("twenty-five")) {
            hit25 = true;
            break;
        }
    }
    check(app.getDiagnostics().hasSufficientEvidence && hit25,
          "Spoken-number alignment: '25' retrieves IS1002b 'Twenty-five'");

    // Morphological framing parity: 'choose' vs 'choosing'
    app.executeSearch(MyString("ES2012 choose animal"), MyString("AUTO"), false, false);
    bool chooseOk = app.getDiagnostics().hasSufficientEvidence &&
                    app.getDiagnostics().coreTokens == 1 &&
                    app.getDiagnostics().matchedCoreTokens == 1 &&
                    !app.getResults().isEmpty();
    app.executeSearch(MyString("ES2012 choosing animal"), MyString("AUTO"), false, false);
    bool choosingOk = app.getDiagnostics().hasSufficientEvidence &&
                      app.getDiagnostics().coreTokens == 1 &&
                      app.getDiagnostics().matchedCoreTokens == 1 &&
                      !app.getResults().isEmpty();
    check(chooseOk && choosingOk,
          "Morphological framing parity: 'ES2012 choose/choosing animal' both grounded (coreTokens==1)");

    // Spoken-pair compound numeral lookup even when single numerals ("12","20","80") exist in index
    {
        DoublyLinkedList cDll;
        DynamicArray<TurnNode*> cLookup(16);
        InvertedIndex cIdx(31);
        StopwordSet cStops(17);

        auto addSyntheticTurn = [&](const char* txt) -> TurnNode* {
            TurnNode* tn = cDll.appendTurn(0, "IS1002d", "IS1002", 'd', "00:05:00", "Speaker A", txt, 4);
            cLookup.pushBack(tn);
            DynamicArray<MyString> toks(16);
            tokenizeWords(MyString(txt), toks);
            tn->wordCount = toks.size();
            for (int k = 0; k < toks.size(); ++k) {
                cIdx.addOccurrence(toks[k], tn);
            }
            return tn;
        };

        addSyntheticTurn("budget 12");
        addSyntheticTurn("target 20");
        addSyntheticTurn("limit 80");
        TurnNode* t1220 = addSyntheticTurn("operating cost 12.20 euros");
        TurnNode* t89 = addSyntheticTurn("selling price 89 euros");
        addSyntheticTurn("alpha beta gamma delta");
        addSyntheticTurn("epsilon zeta eta theta");

        DynamicArray<SearchResult> cRes(5);
        SearchDiagnostics cDiag;
        BM25Ranker::search(MyString("twelve twenty"), MyString("ALL"), false, 5,
                           cIdx, cStops, cDll.size(), 4.0, cRes, cDiag,
                           nullptr, &cLookup, nullptr);
        check(cDiag.hasSufficientEvidence && !cRes.isEmpty() && cRes[0].turn == t1220,
              "Spoken-pair compound lookup: 'twelve twenty' ranks 'operating cost 12.20 euros' #1");

        BM25Ranker::search(MyString("eighty nine"), MyString("ALL"), false, 5,
                           cIdx, cStops, cDll.size(), 4.0, cRes, cDiag,
                           nullptr, &cLookup, nullptr);
        check(cDiag.hasSufficientEvidence && !cRes.isEmpty() && cRes[0].turn == t89,
              "Spoken-pair compound lookup: 'eighty nine' ranks 'selling price 89 euros' #1");
    }

    // Suite 6: [t-1, t, t+1] context lookup (DoublyLinkedList::getContextWindow)
    std::cout << "[Suite 6] [t-1, t, t+1] Context Lookup...\n";
    app.executeSearch(
        MyString("In ES2012a, what favorite animal did Speaker A choose during the whiteboard exercise, and what tone did the team show?"),
        MyString("AUTO"), false, false
    );
    const DynamicArray<TurnNode*>& ctxWin = app.getContextWindow();
    TurnNode* selTurn = app.getSelectedTurn();
    bool validCtx = !ctxWin.isEmpty() && ctxWin.size() <= 3 && selTurn != nullptr && ctxWin.contains(selTurn);
    for (int i = 0; i < ctxWin.size(); ++i) {
        if (!ctxWin[i] || !ctxWin[i]->meetingId.equals(selTurn->meetingId)) {
            validCtx = false;
        }
    }
    check(validCtx, "AppController [t-1, t, t+1] context window matches selected turn meeting");

    if (app.getResults().size() >= 2) {
        TurnNode* hit1Turn = app.getResults()[1].turn;
        app.selectResult(1);
        check(app.getSelectedResultIdx() == 1 && app.getSelectedTurn() == hit1Turn &&
                  app.getContextWindow().contains(hit1Turn),
              "selectResult(1) updates selected turn and [t-1, t, t+1] context");
    }

    // Suite 7: ConversationTurn, PipelineTrace QPC timings & Stack goBack restoration
    std::cout << "[Suite 7] ConversationTurn, PipelineTrace & Stack goBack...\n";
    const DynamicArray<ConversationTurn>& conv = app.getConversation();
    check(conv.size() == 2, "Conversation has 2 turns from appendConversation=true searches");
    bool allCollapsedDefault = true;
    bool allTracesValid = true;
    for (int c = 0; c < conv.size(); ++c) {
        if (conv[c].traceExpanded) allCollapsedDefault = false;
        if (conv[c].trace.steps.size() != 4 || conv[c].trace.totalMs < 0.0) {
            allTracesValid = false;
        }
        for (int s = 0; s < conv[c].trace.steps.size(); ++s) {
            if (conv[c].trace.steps[s].durationMs < 0.0 ||
                conv[c].trace.steps[s].stageName.isEmpty()) {
                allTracesValid = false;
            }
        }
    }
    check(allCollapsedDefault, "ConversationTurn::traceExpanded defaults to false on every turn");
    check(allTracesValid, "PipelineTrace has 4 steps with genuine non-negative QPC timings");

    app.toggleTraceExpanded(0);
    check(app.getConversation()[0].traceExpanded == true, "toggleTraceExpanded(0) expands trace");
    app.toggleTraceExpanded(0);
    check(app.getConversation()[0].traceExpanded == false, "toggleTraceExpanded(0) collapses trace");

    if (app.getConversation()[1].hits.size() >= 2) {
        TurnNode* convHit1 = app.getConversation()[1].hits[1].turn;
        app.selectConversationHit(1, 1);
        check(app.getConversation()[1].selectedHitIdx == 1 &&
                  app.getConversation()[1].contextWindow.contains(convHit1) &&
                  app.getSelectedTurn() == convHit1,
              "selectConversationHit updates [t-1, t, t+1] context window");
    }

    int convCountBeforeBack = app.getConversation().size();
    check(app.getHistoryCount() >= 1, "Stack backHistory recorded prior search");
    check(app.goBack(), "Stack goBack succeeds");
    check(app.getConversation().size() == convCountBeforeBack,
          "goBack restores state without duplicating ConversationTurn");
    check(app.getEffectiveTeamFilter().equals("TS3006"), "Stack goBack restores TS3006 query scope");
    check(app.getHistoryCount() == 0 && !app.goBack(), "Stack goBack returns false when empty");

    app.clearConversation();
    check(app.getConversation().isEmpty() && app.getBackHistoryCount() == 0,
          "clearConversation empties conversation feed and resets backHistory");

    // Regression: setTeamFilter -> goBack restores previous scope & clearConversation resets backHistory
    app.executeSearch(MyString("lcd screen"), MyString("TS3006"), true, true);
    app.setTeamFilter(MyString("ALL"));
    check(app.getActiveTeamFilter().equals("ALL"),
          "setTeamFilter('ALL') updates activeTeamFilter");
    check(app.goBack(), "goBack after setTeamFilter succeeds");
    check(app.getActiveTeamFilter().equals("TS3006"),
          "goBack restores activeTeamFilter == 'TS3006' (not 'ALL')");
    app.clearConversation();
    check(app.getConversation().isEmpty() && app.getBackHistoryCount() == 0,
          "clearConversation clears both conversation and backHistory");

    // Suite 8: WeightedGraph BFS, Dijkstra & Graph-to-Search Query Jump (all 27 meetings)
    std::cout << "[Suite 8] WeightedGraph BFS, Dijkstra & 27-Meeting Query Jump...\n";
    app.jumpToMeeting(0);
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

    int totalMeetingsInGraph = app.getGraph().getNodeCount();
    check(totalMeetingsInGraph == 27, "WeightedGraph contains all 27 meetings");
    int jumpGroundedCount = 0;
    int noSameTeamPrefixCount = 0;
    for (int m = 0; m < totalMeetingsInGraph; ++m) {
        MyString scope;
        MyString relQuery = app.buildRelatedSearchQuery(m, scope);
        bool cleanPrefix = !relQuery.isEmpty() && !scope.isEmpty() &&
                           !relQuery.containsIgnoreCase("same-team");
        if (cleanPrefix) ++noSameTeamPrefixCount;

        app.executeSearch(relQuery, scope, false, false);
        if (app.getLastAnswer().hasSufficientEvidence && !app.getResults().isEmpty()) {
            ++jumpGroundedCount;
        } else {
            std::cout << "  [JumpDebug] m=" << m << " (" << app.getGraph().getNode(m).meetingId.c_str()
                      << ") query='" << relQuery.c_str() << "' scope='" << scope.c_str()
                      << "' hits=" << app.getResults().size()
                      << " suff=" << (app.getLastAnswer().hasSufficientEvidence ? 1 : 0) << "\n";
        }
    }
    check(noSameTeamPrefixCount == totalMeetingsInGraph,
          "buildRelatedSearchQuery emits no 'same-team' prefix across all 27 meetings");
    check(jumpGroundedCount == totalMeetingsInGraph,
          "Graph-to-Search jump executes with grounded hits across all 27 meetings");

    // Suite 9: Pure-C++ Grounded RAG, ASR Cleanup & Adversarial Insufficient-Evidence Rejection
    std::cout << "[Suite 9] Pure-C++ Grounded RAG, ASR Cleanup & Adversarial Gate...\n";

    // 9a. cleanAsrDisfluencies & formatForSpeech unit tests
    MyString cleanAcro = GroundedSynthesizer::cleanAsrDisfluencies(
        MyString("We kept L_C_D_ and T_V_s and D_V_D_ plus R_S_I_.")
    );
    check(!cleanAcro.containsIgnoreCase("L_C_D_") &&
              !cleanAcro.containsIgnoreCase("T_V_") &&
              !cleanAcro.containsIgnoreCase("D_V_D_") &&
              cleanAcro.containsIgnoreCase("LCD") &&
              cleanAcro.containsIgnoreCase("TVs") &&
              cleanAcro.containsIgnoreCase("DVD") &&
              cleanAcro.containsIgnoreCase("RSI"),
          "cleanAsrDisfluencies collapses L_C_D_, T_V_s, D_V_D_, R_S_I_");

    MyString cleanExact = GroundedSynthesizer::cleanAsrDisfluencies(
        MyString("the the remote is is good")
    );
    check(cleanExact.equals("the remote is good"),
          "cleanAsrDisfluencies collapses exact adjacent word repeats");

    MyString cleanPrefix = GroundedSynthesizer::cleanAsrDisfluencies(
        MyString("technolog technological and th the ev everybody b but")
    );
    check(cleanPrefix.equals("technological and the everybody but"),
          "cleanAsrDisfluencies collapses partial prefix stutters");

    MyString keepValid = GroundedSynthesizer::cleanAsrDisfluencies(
        MyString("I think a banana in industry can cancel program progression")
    );
    check(keepValid.equals("I think a banana in industry can cancel program progression"),
          "cleanAsrDisfluencies preserves non-stutter English sequences");

    GroundedAnswer sampleSpeechAns;
    sampleSpeechAns.hasSufficientEvidence = true;
    sampleSpeechAns.headlineSummary = MyString("TS3006 kept the LCD screen.");
    sampleSpeechAns.decisionProgression = MyString("TS3006a -> TS3006d: \"LCD kept\"");
    sampleSpeechAns.dialogueCues = MyString("Urgency (\"cost\" in [TS3006d | 00:22:58])");
    MyString spoken = GroundedSynthesizer::formatForSpeech(sampleSpeechAns);
    check(!spoken.isEmpty() && spoken.find("|") < 0 &&
              spoken.find("[") < 0 && spoken.find("]") < 0 && spoken.find("->") < 0,
          "formatForSpeech outputs clean plain-ASCII prose without |, [, ], ->");

    // 9b. All 8 preset queries from data/test_queries.txt
    const DynamicArray<PresetQuery>& presets = app.getPresets();
    int presetGrounded = 0;
    bool presetCleanHeadlines = true;
    bool sawVerbatimAcronymPreserved = false;
    for (int i = 0; i < presets.size(); ++i) {
        app.executeSearch(presets[i].query, presets[i].teamFilter, false, false);
        const GroundedAnswer& ans = app.getLastAnswer();
        const SearchDiagnostics& diag = app.getDiagnostics();
        bool okPreset = diag.hasSufficientEvidence &&
                        ans.hasSufficientEvidence &&
                        !ans.headlineSummary.isEmpty() &&
                        !ans.citations.isEmpty();
        if (okPreset) ++presetGrounded;

        if (ans.headlineSummary.containsIgnoreCase("L_C_D_") ||
            ans.headlineSummary.containsIgnoreCase("T_V_") ||
            ans.headlineSummary.containsIgnoreCase("technolog technological") ||
            ans.headlineSummary.containsIgnoreCase("th the") ||
            !hasNoImmediateExactWordRepeat(ans.headlineSummary)) {
            presetCleanHeadlines = false;
        }
        for (int h = 0; h < app.getResults().size(); ++h) {
            TurnNode* tn = app.getResults()[h].turn;
            if (tn && (tn->text.containsIgnoreCase("L_C_D_") || tn->text.containsIgnoreCase("T_V_"))) {
                sawVerbatimAcronymPreserved = true;
            }
        }
    }
    check(presetGrounded == 8, "All 8 preset queries return hasSufficientEvidence==true with grounded citations");
    check(presetCleanHeadlines, "All 8 preset headlineSummary outputs free of raw L_C_D_ and stutters");
    check(sawVerbatimAcronymPreserved, "Raw verbatim TurnNode::text remains unmodified in SearchResult");

    // 9c. Adversarial unsupported / insufficient-evidence queries
    app.executeSearch(MyString("Did TS3006 add Bluetooth to the remote control?"),
                      MyString("AUTO"), false, false);
    check(!app.getDiagnostics().hasSufficientEvidence &&
              !app.getLastAnswer().hasSufficientEvidence &&
              !app.getLastAnswer().insufficientNotice.isEmpty() &&
              app.getLastAnswer().decisionProgression.isEmpty() &&
              app.getLastAnswer().dialogueCues.isEmpty() &&
              app.getDiagnostics().missingTermsStr.containsIgnoreCase("bluetooth"),
          "Adversarial: TS3006 Bluetooth rejected with missingTermsStr='bluetooth'");

    app.executeSearch(MyString("What Bluetooth WiFi protocol did TS3006 choose?"),
                      MyString("AUTO"), false, false);
    check(!app.getDiagnostics().hasSufficientEvidence &&
              !app.getLastAnswer().hasSufficientEvidence &&
              !app.getLastAnswer().insufficientNotice.isEmpty() &&
              app.getLastAnswer().decisionProgression.isEmpty() &&
              app.getLastAnswer().dialogueCues.isEmpty(),
          "Adversarial: TS3006 Bluetooth WiFi protocol rejected with explicit notice");

    app.executeSearch(MyString("What did Team TS9999 decide about the LCD screen?"),
                      MyString("AUTO"), false, false);
    check(!app.getDiagnostics().hasSufficientEvidence &&
              app.getDiagnostics().unknownScopeCode &&
              !app.getLastAnswer().hasSufficientEvidence &&
              !app.getLastAnswer().insufficientNotice.isEmpty() &&
              app.getLastAnswer().decisionProgression.isEmpty() &&
              app.getLastAnswer().dialogueCues.isEmpty(),
          "Adversarial: Unknown team TS9999 fails closed (unknownScopeCode==true)");

    app.executeSearch(MyString("ES2012z titanium"), MyString("AUTO"), false, false);
    check(!app.getDiagnostics().hasSufficientEvidence &&
              app.getDiagnostics().unknownScopeCode &&
              !app.getLastAnswer().hasSufficientEvidence &&
              !app.getLastAnswer().insufficientNotice.isEmpty() &&
              app.getLastAnswer().decisionProgression.isEmpty() &&
              app.getLastAnswer().dialogueCues.isEmpty(),
          "Adversarial: Unknown meeting ES2012z fails closed (unknownScopeCode==true)");

    app.executeSearch(MyString("what is the"), MyString("ALL"), false, false);
    check(app.getResults().isEmpty() &&
              !app.getDiagnostics().hasSufficientEvidence &&
              !app.getLastAnswer().hasSufficientEvidence &&
              !app.getLastAnswer().insufficientNotice.isEmpty() &&
              app.getLastAnswer().decisionProgression.isEmpty() &&
              app.getLastAnswer().dialogueCues.isEmpty(),
          "Adversarial: Stopword-only 'what is the' yields 0 hits and insufficient evidence");

    app.executeSearch(MyString("quantum teleportation superconductor"), MyString("ALL"), false, false);
    check(!app.getDiagnostics().hasSufficientEvidence &&
              !app.getLastAnswer().hasSufficientEvidence &&
              !app.getLastAnswer().insufficientNotice.isEmpty() &&
              app.getLastAnswer().decisionProgression.isEmpty() &&
              app.getLastAnswer().dialogueCues.isEmpty(),
          "Adversarial: Out-of-domain 'quantum teleportation superconductor' rejected");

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

    char tmpDirBuf[MAX_PATH];
    DWORD tmpLen = GetTempPathA(MAX_PATH, tmpDirBuf);
    MyString benchPathStr;
    bool cleanupBenchFile = true;
    if (tmpLen > 0 && tmpLen < MAX_PATH) {
        benchPathStr = MyString(tmpDirBuf);
        benchPathStr.append("cs216_bench_verify.txt");
    } else {
        benchPathStr = MyString("tmp_bench_verify.txt");
    }

    MyString benchReport;
    bool saved = app.runAndSaveBenchmarks(benchPathStr, benchReport);
    if (!saved) {
        benchPathStr = MyString("tmp_bench_verify.txt");
        saved = app.runAndSaveBenchmarks(benchPathStr, benchReport);
    }

    bool fileReadable = false;
    {
        std::ifstream fin(benchPathStr.c_str());
        fileReadable = fin.is_open() && fin.peek() != std::ifstream::traits_type::eof();
    }
    if (cleanupBenchFile) {
        DeleteFileA(benchPathStr.c_str());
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
    testPureCppCorpusAndRagPipeline();

    std::cout << "========================================\n";
    std::cout << "Tests Passed: " << gPassed << " | Failed: " << gFailed << "\n";
    std::cout << "========================================\n";
    return (gFailed == 0) ? 0 : 1;
}
