// test_runner.cpp - Standalone Zero-STL verification suite for all 7 data structures,
// memory stress tests, full corpus search/graph checks, and edge-case regressions.

#include <iostream>
#include <cmath>

#include "../modules/MyString.h"
#include "../modules/DynamicArray.h"
#include "../modules/DoublyLinkedList.h"
#include "../modules/Stack.h"
#include "../modules/Queue.h"
#include "../modules/Trie.h"
#include "../modules/AVLTree.h"
#include "../modules/HashTable.h"
#include "../modules/Heap.h"
#include "../modules/Graph.h"
#include "../modules/BM25Ranker.h"
#include "AppController.h"
#include "VoiceEngine.h"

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

static void testLinearDS() {
    std::cout << "[Suite 1] DS #1 & #2: MyString, DynamicArray, DoublyLinkedList, HistoryList, Stack\n";
    MyString a("  Attention Mechanisms  ");
    check(a.trim().toLower().equals("attention mechanisms"), "MyString trim+toLower");
    check(a.containsIgnoreCase("MECHANISM"), "MyString containsIgnoreCase");
    MyString moved = static_cast<MyString&&>(MyString("Transformer"));
    check(moved.equals("Transformer") && moved.substr(0, 5).equals("Trans"), "MyString move+substr");
    check(myStemWord(MyString("rotations")).equals("rotation"), "myStemWord plural");

    DynamicArray<int> arr(2);
    for (int i = 0; i < 12; ++i) arr.pushBack(i * 3);
    check(arr.size() == 12 && arr[11] == 33 && arr.contains(18), "DynamicArray growth+contains");
    arr.popBack();
    check(arr.size() == 11, "DynamicArray popBack");

    DoublyLinkedList dll;
    SentenceNode* s0 = dll.appendSentence(0, "DocA", "Auth", "Src", 2020, "DSA", "u", "First sentence.", 2);
    SentenceNode* s1 = dll.appendSentence(0, "DocA", "Auth", "Src", 2020, "DSA", "u", "Middle sentence.", 2);
    SentenceNode* s2 = dll.appendSentence(0, "DocA", "Auth", "Src", 2020, "DSA", "u", "Last sentence.", 2);
    SentenceNode* s3 = dll.appendSentence(1, "DocB", "Auth", "Src", 2021, "Systems", "u", "Other doc.", 2);
    (void)s0; (void)s3;

    DynamicArray<SentenceNode*> win(4);
    dll.getContextWindow(s1, 1, win);
    check(win.size() == 3 && win[0] == s0 && win[1] == s1 && win[2] == s2, "DLL [s-1,s,s+1] context window");
    dll.getContextWindow(s2, 1, win);
    check(win.size() == 2 && win[1] == s2, "DLL context stops at document boundary");
    DynamicArray<SentenceNode*> docSents(4);
    dll.getDocumentSentences(0, docSents);
    check(docSents.size() == 3, "DLL getDocumentSentences");

    HistoryList hist;
    hist.appendRecord(QueryHistoryItem("q1", "All", 4, "DocA", 0.5));
    hist.appendRecord(QueryHistoryItem("q2", "DSA", 3, "DocB", 0.4));
    DynamicArray<QueryHistoryItem> hOut(4);
    hist.collectNewestFirst(hOut);
    check(hist.size() == 2 && hOut[0].query.equals("q2") && hOut[1].query.equals("q1"), "HistoryList newest-first");

    Stack<int> st;
    st.push(10); st.push(20); st.push(30);
    int top = 0;
    check(st.peek(top) && top == 30 && st.size() == 3, "Stack LIFO peek");
    check(st.pop(top) && top == 30 && st.pop(top) && top == 20, "Stack LIFO pop");
    st.clear();
    check(st.isEmpty() && !st.pop(top), "Stack clear+empty");
}

static void testHashTablesAndTrie() {
    std::cout << "[Suite 2] DS #3 & #4: HashTable (StopwordSet, InvertedIndex, CategoryIndexTable) & Trie\n";
    StopwordSet sw(31);
    sw.insert("The"); sw.insert("and"); sw.insert("THE");
    check(sw.size() == 2 && sw.contains("the") && !sw.contains("graph"), "StopwordSet dedup+case");

    DoublyLinkedList dll;
    SentenceNode* s0 = dll.appendSentence(0, "AVL", "A", "S", 2020, "DSA", "u", "avl tree balance", 3);
    SentenceNode* s1 = dll.appendSentence(1, "RAG", "B", "S", 2021, "AI & NLP", "u", "retrieval balance", 2);

    InvertedIndex idx(65);
    idx.addOccurrence("balance", s0);
    idx.addOccurrence("balance", s0);
    idx.addOccurrence("balance", s1);
    for (int i = 0; i < 80; ++i) {
        MyString term("tok"); term.appendInt(i);
        idx.addOccurrence(term, s0);
    }
    const InvertedIndex::Entry* e = idx.lookup("BALANCE");
    check(e != nullptr && e->postings.size() == 2 && e->postings[0].termFreq == 2, "InvertedIndex lookup+TF");
    check(idx.getUniqueTermCount() == 81 && idx.getCollisionCount() > 0, "InvertedIndex chaining collisions");

    CategoryIndexTable catTbl(17);
    catTbl.addSentence(s0); catTbl.addTermOccurrence("DSA", "balance", s0);
    catTbl.addSentence(s1); catTbl.addTermOccurrence("AI & NLP", "retrieval", s1);
    const CategoryIndexTable::CategoryBucket* b = catTbl.lookupCategory("dsa");
    check(catTbl.getCategoryCount() == 2 && b != nullptr && b->index->lookup("balance") != nullptr, "CategoryIndexTable O(1) partition");

    Trie trie;
    trie.insert("transformer", 8);
    trie.insert("transaction", 3);
    trie.insert("traversal", 5);
    check(trie.contains("transformer") && !trie.contains("trans"), "Trie exact contains");
    DynamicArray<MyString> sug(8);
    trie.getSuggestions("tran", sug, 4);
    check(sug.size() == 2 && sug[0].equals("transformer") && sug[1].equals("transaction"), "Trie freq-ranked prefix");
    trie.getSuggestions("transz", sug, 4);
    check(sug.size() >= 1 && sug[0].equals("transformer"), "Trie 1-edit backspace fallback");
}

static void testAVLTree() {
    std::cout << "[Suite 3] DS #5: AVLTree (LL/RR/LR/RL rotations, verifyBalanced, lookup, range)\n";
    auto makeDoc = [](int id, const char* t, int y) {
        return DocSummary(id, MyString(t), MyString("Auth"), MyString("Src"), y, MyString("DSA"), MyString("u"), 7);
    };

    AVLTree ll;
    ll.insert(makeDoc(0, "Charlie", 2020)); ll.insert(makeDoc(1, "Bravo", 2021)); ll.insert(makeDoc(2, "Alpha", 2022));
    check(ll.verifyBalanced() && ll.getRotationCount() == 1 && ll.getHeight() == 2, "AVL LL single right rotation");

    AVLTree rr;
    rr.insert(makeDoc(0, "Alpha", 2020)); rr.insert(makeDoc(1, "Bravo", 2021)); rr.insert(makeDoc(2, "Charlie", 2022));
    check(rr.verifyBalanced() && rr.getRotationCount() == 1 && rr.getHeight() == 2, "AVL RR single left rotation");

    AVLTree lr;
    lr.insert(makeDoc(0, "Charlie", 2020)); lr.insert(makeDoc(1, "Alpha", 2021)); lr.insert(makeDoc(2, "Bravo", 2022));
    check(lr.verifyBalanced() && lr.getRotationCount() == 2 && lr.getHeight() == 2, "AVL LR double rotation");

    AVLTree rl;
    rl.insert(makeDoc(0, "Alpha", 2020)); rl.insert(makeDoc(1, "Charlie", 2021)); rl.insert(makeDoc(2, "Bravo", 2022));
    check(rl.verifyBalanced() && rl.getRotationCount() == 2 && rl.getHeight() == 2, "AVL RL double rotation");

    AVLTree catalog;
    for (int i = 0; i < 25; ++i) {
        MyString t("Article_");
        if (i < 10) t.append("0");
        t.appendInt(i);
        catalog.insert(makeDoc(i, t.c_str(), 2000 + i));
    }
    check(catalog.size() == 25 && catalog.verifyBalanced() && catalog.getHeight() <= 6, "AVL 25-node balance invariant");
    const DocSummary* hit = catalog.findByTitle("article_14");
    check(hit != nullptr && hit->year == 2014 && catalog.findByTitle("Missing") == nullptr, "AVL findByTitle");

    DynamicArray<DocSummary> ordered(32), ranged(16);
    catalog.collectInOrder(ordered);
    bool sorted = (ordered.size() == 25);
    for (int i = 1; i < ordered.size(); ++i) {
        if (myStrCmp(ordered[i - 1].title.toLower().c_str(), ordered[i].title.toLower().c_str()) >= 0) sorted = false;
    }
    check(sorted, "AVL collectInOrder alphabetical");
    catalog.collectByYearRange(2010, 2015, ranged);
    check(ranged.size() == 6, "AVL collectByYearRange inclusive");
}

static void testHeapsAndGraph() {
    std::cout << "[Suite 4] DS #6 & #7: MaxHeap, MinHeap, HeapSort, Queue, WeightedGraph (BFS + Dijkstra)\n";
    MaxHeap<int> maxH; MinHeap<int> minH;
    int vals[6] = { 14, 3, 29, 8, 42, 1 };
    for (int i = 0; i < 6; ++i) { maxH.push(vals[i]); minH.push(vals[i]); }
    int out = 0;
    check(maxH.pop(out) && out == 42, "MaxHeap extract max");
    check(minH.pop(out) && out == 1, "MinHeap extract min");

    DynamicArray<int> arr(8);
    for (int i = 0; i < 6; ++i) arr.pushBack(vals[i]);
    manualHeapSortDesc(arr);
    check(arr[0] == 42 && arr[5] == 1, "manualHeapSortDesc");
    manualHeapSortAsc(arr);
    check(arr[0] == 1 && arr[5] == 42, "manualHeapSortAsc");

    Queue<int> q;
    q.enqueue(7); q.enqueue(8); q.enqueue(9);
    check(q.dequeue(out) && out == 7 && q.size() == 2, "Queue FIFO");

    DoublyLinkedList dll;
    InvertedIndex idx(127);
    WeightedGraph g;
    int d0 = g.addDocument("Transformers", "A", "S", 2017, "AI & NLP", "u");
    int d1 = g.addDocument("RAG Systems", "B", "S", 2020, "AI & NLP", "u");
    int d2 = g.addDocument("BM25 Ranking", "C", "S", 2009, "Databases & IR", "u");
    SentenceNode* n0 = dll.appendSentence(d0, "Transformers", "A", "S", 2017, "AI & NLP", "u", "attention neural retrieval", 3);
    SentenceNode* n1 = dll.appendSentence(d1, "RAG Systems", "B", "S", 2020, "AI & NLP", "u", "neural retrieval ranking", 3);
    SentenceNode* n2 = dll.appendSentence(d2, "BM25 Ranking", "C", "S", 2009, "Databases & IR", "u", "ranking bm25 inverted", 3);
    idx.addOccurrence("attention", n0); idx.addOccurrence("neural", n0); idx.addOccurrence("retrieval", n0);
    idx.addOccurrence("neural", n1); idx.addOccurrence("retrieval", n1); idx.addOccurrence("ranking", n1);
    idx.addOccurrence("ranking", n2); idx.addOccurrence("bm25", n2); idx.addOccurrence("inverted", n2);
    g.buildSemanticEdges(idx, 3, 4);

    DynamicArray<GraphRec> recs(8);
    g.bfsRecommend(d0, 5, recs);
    check(g.getNodeCount() == 3 && g.getEdgeCount() >= 2 && recs.size() >= 1, "WeightedGraph build+BFS");
    DynamicArray<int> path(8);
    double cost = g.dijkstraPath(d0, d2, path);
    check(cost > 0.0 && path.size() >= 2 && path[0] == d0 && path[path.size() - 1] == d2, "WeightedGraph Dijkstra shortest path");
}

static void testMemoryStress() {
    std::cout << "[Suite 5] Memory-Stress Allocate/Destroy Loop (10 cycles)\n";
    bool ok = true;
    for (int c = 0; c < 10; ++c) {
        DoublyLinkedList dll;
        InvertedIndex idx(127);
        CategoryIndexTable cat(19);
        Trie trie;
        AVLTree avl;
        HistoryList hl;
        for (int i = 0; i < 40; ++i) {
            MyString t("Doc"); t.appendInt(i);
            SentenceNode* s = dll.appendSentence(i % 8, t, "A", "S", 2020, "DSA", "u", "stress payload token", 3);
            idx.addOccurrence("stress", s);
            cat.addSentence(s);
            cat.addTermOccurrence("DSA", "stress", s);
            trie.insert(t, 1);
            avl.insert(DocSummary(i, t, "A", "S", 2020, "DSA", "u", 1));
            hl.appendRecord(QueryHistoryItem(t, "All", 1, t, 0.1));
        }
        if (!avl.verifyBalanced() || dll.size() != 40 || trie.getUniqueWordCount() != 40) ok = false;
    }
    check(ok, "10-cycle allocate/destroy stability");
}

static void testFullCorpusIntegration() {
    std::cout << "[Suite 6] End-to-End Corpus Ingestion, Reload, BM25+Citations, Reader, Graph & Voice\n";
    AppController app;
    check(app.initialize("data"), "AppController initialize(data)");
    const CorpusStats& st = app.getStats();
    check(st.totalDocs == 32 && st.totalSentences >= 200, "Dynamic Win32 ingestion of 32 real articles");
    check(app.getCategories().size() == 4, "4 distinct categories discovered");
    check(app.getAvlTree().size() == 32 && app.getAvlTree().verifyBalanced(), "AVLTree 32 docs balanced");
    const DocSummary* ragDoc = app.getAvlTree().findByTitle("Retrieval-Augmented Generation for Knowledge-Intensive NLP");
    const DocSummary* tfDoc = app.getAvlTree().findByTitle("Attention Is All You Need (Transformers)");
    check(ragDoc != nullptr && ragDoc->year == 2020 && tfDoc != nullptr && tfDoc->year == 2017, "Parsed real publication years (2020/2017)");
    check(app.getSortedDocuments().size() == 32, "Sorted AVL catalog matches 32 docs");
    check(app.getGraph().getNodeCount() == 32 && app.getGraph().getEdgeCount() > 30, "Knowledge graph 32 nodes + edges");

    check(app.reloadCorpus() && app.getStats().totalDocs == 32 && app.getAvlTree().verifyBalanced(), "Live reloadCorpus() rebuilds cleanly");

    DynamicArray<MyString> sug(8);
    MyString lastW;
    app.getAutocomplete("how does trans", sug, lastW);
    check(lastW.equals("trans") && sug.size() >= 1, "Trie autocomplete on live corpus");

    app.executeSearch("how does Retrieval-Augmented Generation combine BM25 and neural models", "All");
    check(app.getResults().size() >= 2 && app.getResults().size() <= 8, "BM25 Top-8 results returned");
    const ExtractiveAnswer& ans = app.getAnswer();
    check(ans.hasAnswer && ans.citations.size() >= 2, "Perplexity extractive answer + multi-doc citations");
    check(ans.answerText.find("[1]") >= 0 && ans.answerText.find("[2]") >= 0, "Inline [1] and [2] markers present");

    app.executeSearch("what is transformer", "All");
    check(app.getAnswer().hasAnswer && app.getAnswer().citations.size() == 2 &&
          app.getAnswer().citations[0].title.containsIgnoreCase("Transformer") &&
          app.getAnswer().citations[1].title.containsIgnoreCase("BERT"),
          "Focused query 'what is transformer' stays cohesive (Transformers [1] + BERT [2], zero Word2Vec/Backprop noise)");

    app.executeSearch("how does Retrieval-Augmented Generation combine BM25 and neural models", "All");

    app.selectCitation(0);
    check(app.getReaderDocIdx() == ans.citations[0].docIdx && app.getReaderSentences().size() >= 5, "Document Reader loads full article");
    check(app.getReaderHighlightId() == ans.citations[0].sentence->sentenceId, "Document Reader highlights cited sentence");

    DynamicArray<SentenceNode*> ctx(4);
    app.getTurns().getContextWindow(ans.citations[0].sentence, 1, ctx);
    check(ctx.size() >= 2 && ctx.size() <= 3, "[s-1, s, s+1] context window on corpus sentence");

    app.executeSearch("avl tree rotation", "DSA");
    check(app.getDiagnostics().usedCategoryPartition && app.getResults().size() >= 1, "CategoryIndexTable partition used for DSA");
    bool allDsa = true;
    for (int i = 0; i < app.getResults().size(); ++i) {
        if (!app.getResults()[i].sentence->category.equalsIgnoreCase("DSA")) allDsa = false;
    }
    check(allDsa, "Category filter isolates DSA results");

    app.executeSearch("zzqxjkwvplm nonexisttoken", "All");
    check(!app.getAnswer().hasAnswer && app.getResults().isEmpty(), "Unsupported query returns hasAnswer == false");

    check(app.getHistoryCount() >= 2 && app.goBack(), "Stack goBack() navigation");
    check(app.getCurrentQuery().equals("avl tree rotation"), "Stack goBack() restored previous query");

    check(app.getQueryHistory().size() >= 3, "HistoryList recorded searches");
    app.replayHistory(app.getQueryHistory()[app.getQueryHistory().size() - 1]);
    check(app.getCurrentQuery().equals("how does Retrieval-Augmented Generation combine BM25 and neural models"), "HistoryList replay restores query");

    app.jumpToGraphNode(0);
    app.setCustomGraphTarget(15);
    check(app.getGraphRecommendations().size() >= 1, "Graph BFS recommendations populated");
    check(app.getDijkstraTrail().size() >= 2 && app.getLastDijkstraDist() > 0.0, "Graph Dijkstra shortest path populated");

    VoiceEngine ve;
    ve.init();
    ve.speakText("CS 216 headless voice safety check.");
    ve.update();
    ve.stop();
    ve.shutdown();
    check(!ve.isSpeaking(), "VoiceEngine headless-safe lifecycle");
}

static void testRegressions() {
    std::cout << "[Suite 7] Regression Suite (Citation Purity, Acronyms, History, Empty Query, Reload)\n";
    AppController app;
    check(app.initialize("data"), "Regression init(data)");

    // 1. Off-topic citation pollution regressions ("work", "compare", "difference", "prevent")
    app.executeSearch("how does HNSW work?", "All");
    bool hnswClean = app.getAnswer().hasAnswer && !app.getAnswer().citations.isEmpty() &&
                     app.getAnswer().citations[0].title.containsIgnoreCase("HNSW");
    for (int i = 0; i < app.getAnswer().citations.size(); ++i) {
        if (app.getAnswer().citations[i].title.containsIgnoreCase("Virtual Memory")) hnswClean = false;
    }
    check(hnswClean, "Regression: HNSW query does not cite Virtual Memory");

    app.executeSearch("how does RSA encryption work?", "All");
    bool rsaClean = app.getAnswer().hasAnswer && !app.getAnswer().citations.isEmpty() &&
                    app.getAnswer().citations[0].title.containsIgnoreCase("RSA");
    for (int i = 0; i < app.getAnswer().citations.size(); ++i) {
        if (app.getAnswer().citations[i].title.containsIgnoreCase("Virtual Memory")) rsaClean = false;
    }
    check(rsaClean, "Regression: RSA query does not cite Virtual Memory");

    app.executeSearch("compare BFS and DFS", "All");
    bool bfsClean = app.getAnswer().hasAnswer && !app.getAnswer().citations.isEmpty() &&
                    app.getAnswer().citations[0].title.containsIgnoreCase("Breadth-First");
    for (int i = 0; i < app.getAnswer().citations.size(); ++i) {
        if (app.getAnswer().citations[i].title.containsIgnoreCase("TF-IDF") ||
            app.getAnswer().citations[i].title.containsIgnoreCase("HNSW") ||
            app.getAnswer().citations[i].title.containsIgnoreCase("Trie")) {
            bfsClean = false;
        }
    }
    check(bfsClean, "Regression: compare BFS and DFS does not pull off-topic citations");

    app.executeSearch("difference between stack and queue", "All");
    bool sqClean = app.getAnswer().hasAnswer && !app.getAnswer().citations.isEmpty() &&
                   app.getAnswer().citations[0].title.containsIgnoreCase("Stack");
    for (int i = 0; i < app.getAnswer().citations.size(); ++i) {
        if (app.getAnswer().citations[i].title.containsIgnoreCase("Relational Model")) sqClean = false;
    }
    check(sqClean, "Regression: stack vs queue does not cite Relational Model");

    // 2. Acronym queries ("CNN" and "SQL")
    app.executeSearch("CNN", "All");
    check(app.getAnswer().hasAnswer && !app.getResults().isEmpty() &&
          app.getResults()[0].sentence->docTitle.containsIgnoreCase("AlexNet"),
          "Regression: acronym CNN ranks AlexNet #1");

    app.executeSearch("SQL", "All");
    check(app.getAnswer().hasAnswer && !app.getResults().isEmpty() &&
          app.getResults()[0].sentence->docTitle.containsIgnoreCase("Relational Model"),
          "Regression: acronym SQL ranks Relational Model #1");

    // 3. No-match nonsense query clears reader highlight, sentences, and graphRecs
    app.executeSearch("xyzzy blargh 12345 nonexistent", "All");
    check(!app.getAnswer().hasAnswer && app.getReaderDocIdx() == -1 &&
          app.getReaderHighlightId() == -1 && app.getReaderSentences().isEmpty() &&
          app.getGraphRecommendations().isEmpty(),
          "Regression: no-match query clears stale reader & related concepts");

    // 4. Empty/whitespace query resets lastDiag
    app.executeSearch("ACID", "All");
    check(app.getDiagnostics().rawTokens > 0, "Regression setup: ACID populates lastDiag");
    app.executeSearch("   ", "All");
    check(app.getDiagnostics().rawTokens == 0 && app.getDiagnostics().activeTokens == 0 &&
          app.getDiagnostics().andCandidates == 0 && app.getDiagnostics().orCandidates == 0,
          "Regression: whitespace query clears stale lastDiag");

    // 5. goBack() and reloadCorpus() do not duplicate queryHistory; reload clears stale backHistory
    app.executeSearch("dijkstra shortest path", "DSA");
    app.executeSearch("pagerank", "Databases & IR");
    int histBefore = app.getQueryHistory().size();
    check(app.goBack(), "Regression: goBack succeeds");
    check(app.getCurrentQuery().equals("dijkstra shortest path") &&
          app.getActiveCategory().equalsIgnoreCase("DSA"),
          "Regression: goBack restores query and category");
    check(app.getQueryHistory().size() == histBefore,
          "Regression: goBack does not append duplicate to queryHistory");

    check(app.reloadCorpus(), "Regression: reloadCorpus succeeds");
    check(app.getQueryHistory().size() == histBefore,
          "Regression: reloadCorpus does not append duplicate to queryHistory");
    check(app.getHistoryCount() == 0,
          "Regression: reloadCorpus clears stale backHistory indices");

    // 6. Out-of-scope rejection, B-tree hyphenated tokenization, alias expansion, consecutive search dedup, MyString::find("")
    app.executeSearch("who won the world cup?", "All");
    check(!app.getAnswer().hasAnswer && app.getResults().isEmpty(),
          "Regression: out-of-scope query 'who won the world cup?' is rejected cleanly");

    app.executeSearch("when should I use a B-tree vs a hash table?", "All");
    bool hasBtreeCite = false;
    for (int i = 0; i < app.getAnswer().citations.size(); ++i) {
        if (app.getAnswer().citations[i].title.find("B-Tree", true) >= 0) hasBtreeCite = true;
    }
    check(app.getAnswer().hasAnswer && hasBtreeCite,
          "Regression: B-tree hyphenated query retrieves and cites B-Trees");

    app.executeSearch("what is encryption?", "All");
    check(app.getAnswer().hasAnswer && !app.getResults().isEmpty() &&
          app.getResults()[0].sentence->docTitle.find("RSA", true) >= 0,
          "Regression: 'what is encryption?' expands to cryptosystem and ranks RSA #1");

    app.executeSearch("AI", "All");
    check(app.getAnswer().hasAnswer && !app.getResults().isEmpty(),
          "Regression: short acronym 'AI' expands and returns grounded hits");

    app.executeSearch("pagerank", "All");
    int stackBefore = app.getHistoryCount();
    int qHistBefore = app.getQueryHistory().size();
    app.executeSearch("pagerank", "All");
    check(app.getHistoryCount() == stackBefore && app.getQueryHistory().size() == qHistBefore,
          "Regression: consecutive identical search does not duplicate Stack/History");

    MyString emptyS("");
    MyString nonEmptyS("abc");
    check(emptyS.find("") == 0 && nonEmptyS.find("") == 0,
          "Regression: MyString::find(\"\") returns 0 for both empty and non-empty");

    app.executeSearch("B+ tree", "All");
    check(app.getAnswer().hasAnswer && !app.getResults().isEmpty() &&
          app.getResults()[0].sentence->docTitle.find("B-Tree", true) >= 0,
          "Regression: 'B+ tree' preserves B+ as 'bplus' and ranks B-Trees #1");

    app.executeSearch("atomicity consistency isolation durability", "Databases & IR");
    check(app.getAnswer().hasAnswer && !app.getResults().isEmpty() &&
          app.getResults()[0].sentence->docTitle.find("ACID", true) >= 0,
          "Regression: multi-sentence ACID properties match ACID doc in Databases & IR");
}

int main() {
    std::cout << "============================================================\n";
    std::cout << "CS-216 Project #2 — Zero-STL Automated Verification Suite\n";
    std::cout << "============================================================\n";
    testLinearDS();
    testHashTablesAndTrie();
    testAVLTree();
    testHeapsAndGraph();
    testMemoryStress();
    testFullCorpusIntegration();
    testRegressions();

    std::cout << "------------------------------------------------------------\n";
    std::cout << "Summary: " << gPassed << " passed, " << gFailed << " failed ("
              << (gPassed + gFailed) << " total assertions)\n";
    std::cout << "============================================================\n";
    return (gFailed == 0) ? 0 : 1;
}
