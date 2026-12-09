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
#include "GroundedSynthesizer.h"

// ============================================================================
// AppController.h — Central Pure-C++ Pipeline Coordinator (Zero-STL, Zero-LLM)
// Connects:
//   - Trie (Autocomplete)
//   - Stack<HistoryEntry> (Search < Back navigation)
//   - TeamIndexTable + InvertedIndex (O(1) Team-Partitioned HashTables)
//   - BM25Ranker + Stemming + Grounding Gate + MaxHeap (Top-10 Ranking)
//   - DoublyLinkedList (Single-owner turns + [t-1, t, t+1] context window)
//   - GroundedSynthesizer (Pure C++ ASR cleanup + grounded answer synthesis)
//   - WeightedGraph (TF-IDF Cosine + BFS Queue + Dijkstra MinHeap)
//   - Windows SAPI TTS (Queue)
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

struct TraceStep {
    MyString stageName;   // e.g. "1. Scope & Tokenization", "2. InvertedIndex Merge", "3. BM25 + MaxHeap", "4. Context & Synthesis"
    double durationMs;    // Genuine QPC measurement
    MyString detail;      // Genuine counts/flags

    TraceStep() : stageName(""), durationMs(0.0), detail("") {}
    TraceStep(const MyString& name, double ms, const MyString& det)
        : stageName(name), durationMs(ms), detail(det) {}
};

struct PipelineTrace {
    double totalMs;
    SearchDiagnostics diag;
    DynamicArray<TraceStep> steps;
    DynamicArray<EvidenceSnippet> evidence;

    PipelineTrace()
        : totalMs(0.0), steps(4), evidence(10) {}
};

struct ConversationTurn {
    int id;
    MyString question;
    MyString requestedTeamMode;
    MyString effectiveTeam;
    GroundedAnswer answer;
    PipelineTrace trace;
    DynamicArray<SearchResult> hits;
    int selectedHitIdx;
    DynamicArray<TurnNode*> contextWindow;
    bool traceExpanded;   // MUST default to false (collapsed by default)

    ConversationTurn()
        : id(0),
          question(""),
          requestedTeamMode("AUTO"),
          effectiveTeam("ALL"),
          hits(10),
          selectedHitIdx(-1),
          contextWindow(4),
          traceExpanded(false) {}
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

    MyString currentQuery;
    MyString activeTeamFilter;
    MyString effectiveTeamFilter;
    bool autoDetectedTeam;
    bool temporalBoost;

    DynamicArray<SearchResult> currentResults;
    SearchDiagnostics lastDiag;
    int selectedResultIdx;
    TurnNode* selectedTurn;
    DynamicArray<TurnNode*> contextWindow;
    DynamicArray<GraphRec> graphRecs;
    DynamicArray<int> dijkstraTrail;
    int customGraphTargetIdx;
    double lastDijkstraDist;

    GroundedAnswer lastAnswer;
    PipelineTrace lastTrace;
    MyString summaryStatus;
    MyString lastBenchmarkReport;

    DynamicArray<ConversationTurn> conversation;
    int nextConvId;

    double lastTrieMs;
    double lastSearchMs;
    double lastGraphMs;
    double lastSynthesisMs;
    bool initialized;

    MyString detectTeamFromQuery(const MyString& query, bool& outDetected) const;
    void updateSelectionArtifacts(TurnNode* target);
    TurnNode* findFirstTurnOfMeeting(int meetingIdx) const;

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

    void autocomplete(const MyString& fullInput,
                      DynamicArray<MyString>& outSuggestions,
                      MyString& outLastWord) {
        getAutocomplete(fullInput, outSuggestions, outLastWord);
    }

    void executeSearch(const MyString& query,
                       const MyString& teamFilter,
                       bool pushHistory = true,
                       bool appendConversation = true);

    void selectResult(int idx);
    void jumpToMeeting(int meetingIdx);
    void setCustomGraphTarget(int targetMeetingIdx);
    bool goBack();

    void setTeamFilter(const MyString& teamFilter);
    void setTemporalBoost(bool enabled);

    const DynamicArray<ConversationTurn>& getConversation() const { return conversation; }
    void toggleTraceExpanded(int convIdx);
    void selectConversationHit(int convIdx, int hitIdx);
    void clearConversation();

    MyString buildRelatedSearchQuery(int meetingIdx, MyString& outTeamScope) const;

    void speakText(const MyString& text);
    void speakSelectedContext();
    void stopSpeaking();

    bool runAndSaveBenchmarks(const MyString& logPath, MyString& outReport);

    // Getters
    bool isInitialized() const { return initialized; }
    const CorpusStats& getStats() const { return stats; }
    const CorpusStats& getCorpusStats() const { return stats; }
    const DynamicArray<PresetQuery>& getPresets() const { return presets; }
    const DynamicArray<PresetQuery>& getStarterQueries() const { return presets; }
    const DynamicArray<MyString>& getTeams() const { return teams; }
    const MyString& getCurrentQuery() const { return currentQuery; }
    const MyString& getActiveTeamFilter() const { return activeTeamFilter; }
    const MyString& getEffectiveTeamFilter() const { return effectiveTeamFilter; }
    bool wasTeamAutoDetected() const { return autoDetectedTeam; }
    bool isTemporalBoostEnabled() const { return temporalBoost; }
    bool getTemporalBoost() const { return temporalBoost; }

    int getHistoryCount() const { return backHistory.size(); }
    int getBackHistoryCount() const { return backHistory.size(); }

    const DynamicArray<SearchResult>& getResults() const { return currentResults; }
    const SearchDiagnostics& getDiagnostics() const { return lastDiag; }
    int getSelectedResultIdx() const { return selectedResultIdx; }
    int getSelectedHitIdx() const { return selectedResultIdx; }
    TurnNode* getSelectedTurn() const { return selectedTurn; }
    int getActiveCenterMeeting() const { return selectedTurn ? selectedTurn->meetingIdx : 0; }
    const DynamicArray<TurnNode*>& getContextWindow() const { return contextWindow; }
    const DynamicArray<GraphRec>& getGraphRecommendations() const { return graphRecs; }
    const DynamicArray<int>& getDijkstraTrail() const { return dijkstraTrail; }
    int getCustomGraphTargetIdx() const { return customGraphTargetIdx; }
    int getCustomGraphTarget() const { return customGraphTargetIdx; }
    double getLastDijkstraDist() const { return lastDijkstraDist; }
    const WeightedGraph& getGraph() const { return graph; }

    const GroundedAnswer& getLastAnswer() const { return lastAnswer; }
    const PipelineTrace& getLastTrace() const { return lastTrace; }
    MyString getSummaryText() const { return GroundedSynthesizer::formatForSpeech(lastAnswer); }
    const MyString& getSummaryStatus() const { return summaryStatus; }
    const MyString& getLastBenchmarkReport() const { return lastBenchmarkReport; }

    bool isVoiceAvailable() const { return voice.isAvailable(); }
    bool isSpeaking() const { return voice.isSpeaking(); }
    int getVoiceQueueSize() const { return voice.queuedCount(); }

    double getLastTrieMs() const { return lastTrieMs; }
    double getLastSearchMs() const { return lastSearchMs; }
    double getLastGraphMs() const { return lastGraphMs; }
    double getLastSynthesisMs() const { return lastSynthesisMs; }

    const Trie& getTrie() const { return trie; }
    const InvertedIndex& getIndex() const { return index; }
    const TeamIndexTable& getTeamTable() const { return teamTable; }
    const DoublyLinkedList& getTurns() const { return turns; }
    const DynamicArray<TurnNode*>& getTurnLookup() const { return turnLookup; }
};

#endif // APP_CONTROLLER_H
