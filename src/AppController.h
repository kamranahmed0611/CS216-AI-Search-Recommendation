#ifndef APP_CONTROLLER_H
#define APP_CONTROLLER_H

#include "../modules/MyString.h"
#include "../modules/DynamicArray.h"
#include "../modules/DoublyLinkedList.h"
#include "../modules/Stack.h"
#include "../modules/Trie.h"
#include "../modules/AVLTree.h"
#include "../modules/HashTable.h"
#include "../modules/Graph.h"
#include "../modules/BM25Ranker.h"
#include "DocumentParser.h"
#include "VoiceEngine.h"

struct HistoryEntry {
    MyString query;
    MyString categoryFilter;
    int readerDocIdx;
    int highlightSentenceId;

    HistoryEntry();
    HistoryEntry(const MyString& q, const MyString& cat, int docIdx, int sentId);
};

class AppController {
private:
    MyString dataDir;
    StopwordSet stopwords;
    DoublyLinkedList sentences;
    DynamicArray<SentenceNode*> sentenceLookup;
    InvertedIndex index;
    CategoryIndexTable categoryTable;
    Trie trie;
    AVLTree avlTree;
    WeightedGraph graph;

    DynamicArray<MyString> categories;
    DynamicArray<PresetQuery> presets;
    DynamicArray<DocSummary> sortedDocs;
    CorpusStats stats;

    Stack<HistoryEntry> backHistory;
    HistoryList queryHistory;
    DynamicArray<QueryHistoryItem> cachedHistory;

    MyString currentQuery;
    MyString activeCategory;
    DynamicArray<SearchResult> currentResults;
    ExtractiveAnswer currentAnswer;
    SearchDiagnostics lastDiag;

    int readerDocIdx;
    int readerHighlightId;
    DynamicArray<SentenceNode*> readerSentences;

    int activeGraphDocIdx;
    int customGraphTargetIdx;
    DynamicArray<GraphRec> graphRecs;
    DynamicArray<int> dijkstraTrail;
    double lastDijkstraDist;

    double lastTrieMs;
    double lastSearchMs;
    double lastGraphMs;
    double lastReloadMs;

    VoiceEngine voice;
    bool initialized;

    void updateGraphForDoc(int docIdx);

public:
    AppController();
    ~AppController();
    AppController(const AppController&) = delete;
    AppController& operator=(const AppController&) = delete;

    bool initialize(const MyString& baseDataDir = MyString("data"));
    bool reloadCorpus();
    void update();

    void getAutocomplete(const MyString& fullInput,
                         DynamicArray<MyString>& outSuggestions,
                         MyString& outLastWord);
    void executeSearch(const MyString& query,
                       const MyString& categoryFilter,
                       bool pushHistory = true);
    void openDocument(int docIdx, int highlightSentenceId = -1);
    void selectCitation(int citeIdx);
    bool goBack();
    void replayHistory(const QueryHistoryItem& item);
    void jumpToGraphNode(int docIdx);
    void setCustomGraphTarget(int targetDocIdx);
    void speakAnswer();
    void stopSpeaking();

    bool isInitialized() const { return initialized; }
    const CorpusStats& getStats() const { return stats; }
    const DynamicArray<PresetQuery>& getPresets() const { return presets; }
    const DynamicArray<MyString>& getCategories() const { return categories; }
    const MyString& getCurrentQuery() const { return currentQuery; }
    const MyString& getActiveCategory() const { return activeCategory; }
    int getHistoryCount() const { return backHistory.size(); }
    const DynamicArray<QueryHistoryItem>& getQueryHistory() const { return cachedHistory; }
    const DynamicArray<DocSummary>& getSortedDocuments() const { return sortedDocs; }
    const AVLTree& getAvlTree() const { return avlTree; }

    const DynamicArray<SearchResult>& getResults() const { return currentResults; }
    const ExtractiveAnswer& getAnswer() const { return currentAnswer; }
    const SearchDiagnostics& getDiagnostics() const { return lastDiag; }

    int getReaderDocIdx() const { return readerDocIdx; }
    int getReaderHighlightId() const { return readerHighlightId; }
    const DynamicArray<SentenceNode*>& getReaderSentences() const { return readerSentences; }

    const DynamicArray<GraphRec>& getGraphRecommendations() const { return graphRecs; }
    const DynamicArray<int>& getDijkstraTrail() const { return dijkstraTrail; }
    double getLastDijkstraDist() const { return lastDijkstraDist; }
    int getActiveGraphDocIdx() const { return activeGraphDocIdx; }
    const WeightedGraph& getGraph() const { return graph; }

    double getLastTrieMs() const { return lastTrieMs; }
    double getLastSearchMs() const { return lastSearchMs; }
    double getLastGraphMs() const { return lastGraphMs; }
    double getLastReloadMs() const { return lastReloadMs; }
    bool isSpeaking() const { return voice.isSpeaking(); }

    const Trie& getTrie() const { return trie; }
    const InvertedIndex& getIndex() const { return index; }
    const DoublyLinkedList& getTurns() const { return sentences; }
};

#endif // APP_CONTROLLER_H
