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
#include "../modules/HistoryLog.h"

#include "TranscriptParser.h"
#include "VoiceEngine.h"
#include "GeminiClient.h"

// ============================================================================
// AppController.h — Central Pipeline Coordinator (Zero-STL)
// Connects:
//   - Trie (Autocomplete)
//   - Stack<HistoryEntry> (Back + Forward Stacks) & HistoryLog (DoublyLinkedList)
//   - TeamIndexTable + InvertedIndex (O(1) Team-Partitioned HashTables)
//   - BM25Ranker + Stemming + MaxHeap (Top-K Verbatim Ranking)
//   - DoublyLinkedList (Single-owner turns + Full Meeting Raw Reader)
//   - WeightedGraph (TF-IDF Cosine + BFS Queue + Dijkstra MinHeap)
//   - Windows SAPI TTS (Queue) & Async WinHTTP Gemini Synthesis + Any-Team Brief
// ============================================================================

struct HistoryEntry {
    MyString query;
    MyString teamFilter;
    bool quarantineTS3012d;
    int selectedTurnId;

    HistoryEntry()
        : query(""), teamFilter("ALL"), quarantineTS3012d(true), selectedTurnId(-1) {}
    HistoryEntry(const MyString& q, const MyString& team, bool quar, int turnId)
        : query(q), teamFilter(team), quarantineTS3012d(quar), selectedTurnId(turnId) {}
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
    Stack<HistoryEntry> forwardHistory;
    HistoryLog historyLog;
    VoiceEngine voice;
    GeminiClient gemini;

    MyString currentQuery;
    MyString activeTeamFilter;
    MyString effectiveTeamFilter;
    bool autoDetectedTeam;
    bool quarantineTS3012d;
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

    // Dedicated Pre-Meeting Brief State (works for ANY team, quarantining its final meeting)
    MyString briefTeamId;
    MyString briefBlockedMeeting;
    MyString briefAllowedMeetings;
    MyString briefText;
    MyString briefStatus;
    DynamicArray<TurnNode*> briefEvidenceTurns;
    bool briefUsedGemini;
    bool briefPending;
    double briefLatencyMs;

    bool summaryUsedGemini;
    bool summaryPending;

    double lastTrieMs;
    double lastSearchMs;
    double lastGraphMs;
    double lastGeminiMs;
    bool initialized;

    // Win32 Async Gemini Synchronization
    void* syncLock;
    void* workerThreadHandle;
    int searchGeneration;
    bool asyncReady;
    bool asyncIsBrief;
    int asyncGen;
    MyString asyncText;
    MyString asyncStatus;
    MyString asyncBriefTeam;
    bool asyncUsedGemini;
    double asyncMs;

    MyString detectTeamFromQuery(const MyString& query, bool& outDetected) const;
    void updateSelectionArtifacts(TurnNode* target);
    TurnNode* findFirstTurnOfMeeting(int meetingIdx) const;
    void launchAsyncSynthesis(bool isBriefJob, const MyString& briefTeam, char briefBlockedStage);
    void recordHistory(const MyString& mode, const MyString& query,
                       const MyString& scope, int hitCount,
                       const MyString& topMeeting, const MyString& topSnippet,
                       bool usedGem, double latMs);
    void saveHistoryFile() const;
    void loadHistoryFile();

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
    bool goForward(bool asyncLlm = false);
    void replayHistoryRecord(const HistoryRecord& rec, bool asyncLlm = false);
    void clearAllHistory();

    void setTeamFilter(const MyString& teamFilter, bool asyncLlm = false);
    void setQuarantineTS3012d(bool enabled, bool asyncLlm = false);
    void setTemporalBoost(bool enabled, bool asyncLlm = false);
    void setGeminiEnabled(bool enabled, bool asyncLlm = false);
    void refreshSummary(bool asyncLlm = false);

    // Generalized Pre-Meeting Brief for ANY team (quarantines that team's final meeting)
    void generateTeamPreBrief(const MyString& teamId, bool asyncLlm = false);

    // Raw full-meeting turn accessor for Raw Transcript Viewer
    void getFullMeetingTurns(const MyString& meetingId, DynamicArray<TurnNode*>& outTurns) const;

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
    bool isQuarantineEnabled() const { return quarantineTS3012d; }
    bool isTemporalBoostEnabled() const { return temporalBoost; }
    bool isGeminiEnabled() const { return geminiEnabled; }
    bool isGeminiConfigured() const { return gemini.isConfigured(); }
    const MyString& getGeminiModelName() const { return gemini.getModelName(); }

    int getHistoryCount() const { return backHistory.size(); }
    int getForwardCount() const { return forwardHistory.size(); }
    const HistoryLog& getHistoryLog() const { return historyLog; }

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

    // Pre-Meeting Brief getters
    const MyString& getBriefTeamId() const { return briefTeamId; }
    const MyString& getBriefBlockedMeeting() const { return briefBlockedMeeting; }
    const MyString& getBriefAllowedMeetings() const { return briefAllowedMeetings; }
    const MyString& getBriefText() const { return briefText; }
    const MyString& getBriefStatus() const { return briefStatus; }
    const DynamicArray<TurnNode*>& getBriefEvidenceTurns() const { return briefEvidenceTurns; }
    bool didBriefUseGemini() const { return briefUsedGemini; }
    bool isBriefPending() const { return briefPending; }
    double getBriefLatencyMs() const { return briefLatencyMs; }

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
        bool isBriefJob;
        MyString query;
        MyString effTeam;
        bool quarantine;
        char briefBlockedStage;
        DynamicArray<SearchResult> topHits;
        DynamicArray<TurnNode*> briefSafeTurns;
    };
    void runAsyncJob(AsyncWorkerPayload* payload);
};

#endif // APP_CONTROLLER_H
