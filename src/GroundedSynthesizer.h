#ifndef GROUNDED_SYNTHESIZER_H
#define GROUNDED_SYNTHESIZER_H

#include "../modules/MyString.h"
#include "../modules/DynamicArray.h"
#include "../modules/DoublyLinkedList.h"
#include "../modules/HashTable.h"
#include "../modules/BM25Ranker.h"

// ============================================================================
// GroundedSynthesizer.h — Pure Local C++ Grounded RAG Synthesizer (Zero LLM)
// ----------------------------------------------------------------------------
// Replaces external HTTP LLM calls with deterministic, strictly grounded
// local C++ synthesis over retrieved BM25 hits and [t-1, t, t+1] neighbors:
//   - Collapses AMI underscore acronyms (L_C_D_ -> LCD) & prefix stutters
//   - Preserves verbatim TurnNode::text untouched for trace/context views
//   - Enforces SearchDiagnostics::hasSufficientEvidence (never fabricates)
//   - Produces 2-4 grounded sentences with (MeetingID, Timestamp, Speaker - Role),
//     chronological a->b->c->d decision progression, and [t-1, t, t+1] cues
// ============================================================================

struct EvidenceSnippet {
    TurnNode* turn;
    double score;
    bool isAndMatch;
    MyString cleanText;
    MyString citation; // e.g. "TS3006d | 00:22:58 | Speaker D (Marketing Expert)"

    EvidenceSnippet()
        : turn(nullptr),
          score(0.0),
          isAndMatch(false),
          cleanText(""),
          citation("") {}
};

struct GroundedAnswer {
    bool hasSufficientEvidence;
    MyString headlineSummary;     // 2-4 clean grounded sentences directly answering the query
    MyString decisionProgression; // Chronological a -> b -> c -> d shifts (empty if none)
    MyString dialogueCues;        // Observed tone/cost/pushback cues from [t-1,t,t+1] (empty if none)
    MyString insufficientNotice;  // Explicit explanation when unsupported (missing terms, scope checked)
    DynamicArray<EvidenceSnippet> citations;

    GroundedAnswer()
        : hasSufficientEvidence(false),
          headlineSummary(""),
          decisionProgression(""),
          dialogueCues(""),
          insufficientNotice(""),
          citations(8) {}
};

class GroundedSynthesizer {
public:
    static MyString cleanAsrDisfluencies(const MyString& raw);

    static MyString formatCitation(const TurnNode* turn);

    static MyString formatForSpeech(const GroundedAnswer& ans);

    static GroundedAnswer synthesize(const MyString& query,
                                     const MyString& teamFilter,
                                     const DynamicArray<SearchResult>& topHits,
                                     const SearchDiagnostics& diag,
                                     const DoublyLinkedList& turns,
                                     const StopwordSet* stopwords = nullptr);
};

#endif // GROUNDED_SYNTHESIZER_H
