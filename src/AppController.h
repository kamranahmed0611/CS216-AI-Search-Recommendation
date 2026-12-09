#ifndef APP_CONTROLLER_H
#define APP_CONTROLLER_H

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

#include "TranscriptParser.h"
#include "VoiceEngine.h"
#include "GeminiClient.h"

// ============================================================================
// AppController.h — Central Pipeline Coordinator (Zero-STL)
// Connects:
//   - Trie (Autocomplete)
//   - Stack<HistoryEntry> (Search < Back navigation)
//   - TeamIndexTable + InvertedIndex (O(1) Team-Partitioned HashTables)
//   - BM25Ranker + Stemming + MaxHeap (Top-10 Verbatim Ranking)
//   - DoublyLinkedList (Single-owner turns + [t-1, t, t+1] context window)
//   - WeightedGraph (TF-IDF Cosine + BFS Queue + Dijkstra MinHeap)
//   - Windows SAPI TTS (Queue) & Async WinHTTP Gemini Synthesis
// ============================================================================

struct HistoryEntry {
    MyString query;
    MyString teamFilter;
    int selectedTurnId;

    HistoryEntry()
        : query(""), teamFilter("ALL"), selectedTurnId(-1) {}
    HistoryEntry(const MyString& q, const MyString& team, int turnId)
        : query(q), teamFilter(team), selectedTurnId(turnId) {}
};

class AppController {
private:
    StopwordSet stopwords;
    DynamicArray<TeamRoleEntry> canonicalRoles;
    DoublyLinkedList turns;
    DynamicArray<TurnNode*> turnLookup;
    InvertedIndex index;
    TeamIndexTable teamTable;
    Trie trie;
    WeightedGraph graph;
    DynamicArray<MyString> teams;
    DynamicArray<PresetQuery> presets;
    CorpusStats stats;

    Stack<HistoryEntry> backHistory;
    VoiceEngine voice;
    GeminiClient gemini;

    MyString currentQuery;
    MyString activeTeamFilter;
    MyString effectiveTeamFilter;
    bool autoDetectedTeam;
    bool temporalBoost;
    bool geminiEnabled;

    DynamicArray<SearchResult> currentResults;
    SearchDiagnostics lastDiag;
    int selectedResultIdx;
    TurnNode* selectedTurn;
    DynamicArray<TurnNode*> contextWindow;
    DynamicArray<GraphRec> graphRecs;
    DynamicArray<int> dijkstraTrail;
    int customGraphTargetIdx;
    double lastDijkstraDist;

    MyString summaryText;
    MyString summaryStatus;
    MyString lastBenchmarkReport;

    bool summaryUsedGemini;
    bool summaryPending;

    double lastTrieMs;
    double lastSearchMs;
    double lastGraphMs;
    double lastGeminiMs;
    bool initialized;

    // Win32 Async Gemini Synchronization & Worker Lifetime Tracking
    void* syncLock;
    DynamicArray<void*> activeWorkerHandles;
    volatile long shuttingDown;
    int searchGeneration;
    bool asyncReady;
    int asyncGen;
    MyString asyncText;
    MyString asyncStatus;
    bool asyncUsedGemini;
    double asyncMs;

    MyString detectTeamFromQuery(const MyString& query, bool& outDetected) const;
    void updateSelectionArtifacts(TurnNode* target);
    TurnNode* findFirstTurnOfMeeting(int meetingIdx) const;
    void pruneFinishedWorkers();
    void launchAsyncSynthesis();

public:
    AppController();
    ~AppController();

    AppController(const AppController&) = delete;
    AppController& operator=(const AppController&) = delete;

    bool initialize(const MyString& baseDataDir = MyString("data"));
    void update();

    void getAutocomplete(const MyString& fullInput,
                         DynamicArray<MyString>& outSuggestions,
                         MyString& outLastWord);

    void executeSearch(const MyString& query,
                       const MyString& teamFilter,
                       bool pushHistory = true,
                       bool asyncLlm = false);

    void selectResult(int idx);
    void jumpToMeeting(int meetingIdx);
    void setCustomGraphTarget(int targetMeetingIdx);
    bool goBack(bool asyncLlm = false);

    void setTeamFilter(const MyString& teamFilter, bool asyncLlm = false);
    void setTemporalBoost(bool enabled, bool asyncLlm = false);
    void setGeminiEnabled(bool enabled, bool asyncLlm = false);
    void refreshSummary(bool asyncLlm = false);

    void speakText(const MyString& text);
    void speakSelectedContext();
    void stopSpeaking();

    bool runAndSaveBenchmarks(const MyString& logPath, MyString& outReport);

    // Getters
    bool isInitialized() const { return initialized; }
    const CorpusStats& getStats() const { return stats; }
    const DynamicArray<PresetQuery>& getPresets() const { return presets; }
    const DynamicArray<MyString>& getTeams() const { return teams; }
    const MyString& getCurrentQuery() const { return currentQuery; }
    const MyString& getActiveTeamFilter() const { return activeTeamFilter; }
    const MyString& getEffectiveTeamFilter() const { return effectiveTeamFilter; }
    bool wasTeamAutoDetected() const { return autoDetectedTeam; }
    bool isTemporalBoostEnabled() const { return temporalBoost; }
    bool isGeminiEnabled() const { return geminiEnabled; }
    bool isGeminiConfigured() const { return gemini.isConfigured(); }
    const MyString& getGeminiModelName() const { return gemini.getModelName(); }

    int getHistoryCount() const { return backHistory.size(); }

    const DynamicArray<SearchResult>& getResults() const { return currentResults; }
    const SearchDiagnostics& getDiagnostics() const { return lastDiag; }
    int getSelectedResultIdx() const { return selectedResultIdx; }
    TurnNode* getSelectedTurn() const { return selectedTurn; }
    const DynamicArray<TurnNode*>& getContextWindow() const { return contextWindow; }
    const DynamicArray<GraphRec>& getGraphRecommendations() const { return graphRecs; }
    const DynamicArray<int>& getDijkstraTrail() const { return dijkstraTrail; }
    int getCustomGraphTargetIdx() const { return customGraphTargetIdx; }
    double getLastDijkstraDist() const { return lastDijkstraDist; }
    const WeightedGraph& getGraph() const { return graph; }

    const MyString& getSummaryText() const { return summaryText; }
    const MyString& getSummaryStatus() const { return summaryStatus; }
    const MyString& getLastBenchmarkReport() const { return lastBenchmarkReport; }

    bool didSummaryUseGemini() const { return summaryUsedGemini; }
    bool isSummaryPending() const { return summaryPending; }

    bool isVoiceAvailable() const { return voice.isAvailable(); }
    bool isSpeaking() const { return voice.isSpeaking(); }
    int getVoiceQueueSize() const { return voice.queuedCount(); }

    double getLastTrieMs() const { return lastTrieMs; }
    double getLastSearchMs() const { return lastSearchMs; }
    double getLastGraphMs() const { return lastGraphMs; }
    double getLastGeminiMs() const { return lastGeminiMs; }

    const Trie& getTrie() const { return trie; }
    const InvertedIndex& getIndex() const { return index; }
    const TeamIndexTable& getTeamTable() const { return teamTable; }
    const DoublyLinkedList& getTurns() const { return turns; }
    const DynamicArray<TurnNode*>& getTurnLookup() const { return turnLookup; }

    struct AsyncWorkerPayload {
        AppController* owner;
        int jobGen;
        MyString query;
        MyString effTeam;
        DynamicArray<SearchResult> topHits;
    };
    void runAsyncJob(AsyncWorkerPayload* payload);
};

#endif // APP_CONTROLLER_H
