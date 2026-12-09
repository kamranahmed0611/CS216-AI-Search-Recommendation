#ifndef BM25_RANKER_H
#define BM25_RANKER_H

#include <cmath>
#include "MyString.h"
#include "DynamicArray.h"
#include "DoublyLinkedList.h"
#include "HashTable.h"
#include "Heap.h"
#include "Graph.h"

// ============================================================================
// BM25Ranker.h — Team-Partitioned Inverted Index + Stemming + Spoken-Number
// Alignment + Framing Separation + Grounding Gate + Okapi BM25 -> MaxHeap
// Zero-STL implementation:
//   1. Tokenization: AMI underscore acronym merging, apostrophe contraction
//      joining (don't -> dont), and decimal preservation (12.50).
//   2. Unknown AMI-style team/meeting code rejection (fail-closed).
//   3. Framing vs Core term separation + bidirectional spoken-number <->
//      numeral alignment + US/UK spelling + silent-'e' stemming.
//   4. Sorted posting-list Intersection (AND) -> Union (OR) fallback ->
//      Word-boundary safe raw substring fallback.
//   5. Okapi BM25 (combined effective DF IDF) + Substance + Bigram &
//      Spoken-Number Phrase Alignment + Stage Precedence -> MaxHeap.
//   6. Strict Grounding Gate (SearchDiagnostics::hasSufficientEvidence).
// ============================================================================

struct SearchResult {
    TurnNode* turn;
    double bm25Score;
    double stageBonus;
    double finalScore;
    int matchedTerms;
    int totalQueryTerms;
    bool isAndMatch;
    bool isSubstringHit;

    SearchResult()
        : turn(nullptr),
          bm25Score(0.0),
          stageBonus(0.0),
          finalScore(0.0),
          matchedTerms(0),
          totalQueryTerms(0),
          isAndMatch(false),
          isSubstringHit(false) {}

    bool operator<(const SearchResult& other) const {
        if (finalScore != other.finalScore) return finalScore < other.finalScore;
        if (!turn || !other.turn) return false;
        return turn->turnId < other.turn->turnId; // newer turns break ties
    }
};

struct SearchDiagnostics {
    int rawTokens;
    int activeTokens;
    int prunedStopwords;
    int andCandidateCount;
    int unionCandidateCount;
    int scannedCorpusTurns;
    bool usedOrFallback;
    bool usedTeamPartition;
    bool usedSubstringFallback;
    MyString meetingScopeStr;
    double heapRankMs;

    // Grounding & Evidence Gate diagnostics (SPEC §3.1.3)
    int coreTokens;
    int matchedCoreTokens;
    int unindexedCoreTokens;
    double topFinalScore;
    double coreCoverage;          // 0.0 .. 1.0
    bool hasSufficientEvidence;
    bool unknownScopeCode;        // true when query specifies an unknown AMI team/meeting code
    MyString unknownScopeStr;
    MyString missingTermsStr;     // CSV of core query terms absent from scoped index
    MyString matchedTermsStr;     // CSV of matched query terms
    MyString groundingReason;     // Concise machine/human explanation

    SearchDiagnostics()
        : rawTokens(0),
          activeTokens(0),
          prunedStopwords(0),
          andCandidateCount(0),
          unionCandidateCount(0),
          scannedCorpusTurns(0),
          usedOrFallback(false),
          usedTeamPartition(false),
          usedSubstringFallback(false),
          meetingScopeStr(""),
          heapRankMs(0.0),
          coreTokens(0),
          matchedCoreTokens(0),
          unindexedCoreTokens(0),
          topFinalScore(0.0),
          coreCoverage(0.0),
          hasSufficientEvidence(false),
          unknownScopeCode(false),
          unknownScopeStr(""),
          missingTermsStr(""),
          matchedTermsStr(""),
          groundingReason("") {}
};

inline void tokenizeWords(const MyString& text, DynamicArray<MyString>& outTokens) {
    outTokens.clear();
    MyString curr;
    int len = text.length();
    for (int i = 0; i < len; ++i) {
        char c = text[i];
        if (myIsAlphaNum(c)) {
            curr.pushBack(myToLowerChar(c));
        } else if (c == '_' && !curr.isEmpty() && i + 1 < len && myIsAlphaNum(text[i + 1])) {
            // Merge AMI underscore acronyms like L_C_D_ -> lcd, T_V_ -> tv
            bool nextSingle = (i + 2 >= len) || !myIsAlphaNum(text[i + 2]);
            if (curr.length() == 1 || nextSingle) {
                continue;
            }
            outTokens.pushBack(curr);
            curr.clear();
        } else if (c == '\'' && !curr.isEmpty() && i > 0 && myIsAlphaNum(text[i - 1]) &&
                   i + 1 < len && myIsAlphaNum(text[i + 1])) {
            // Join apostrophe contractions/possessives between alphanumeric chars (don't -> dont, Adam's -> adams)
            continue;
        } else if (c == '.' && !curr.isEmpty() && i > 0 && myIsDigit(text[i - 1]) &&
                   i + 1 < len && myIsDigit(text[i + 1])) {
            // Preserve digit-dot-digit decimals (12.50 stays 12.50)
            curr.pushBack('.');
        } else {
            if (!curr.isEmpty()) {
                outTokens.pushBack(curr);
                curr.clear();
            }
        }
    }
    if (!curr.isEmpty()) {
        outTokens.pushBack(curr);
    }
}

class BM25Ranker {
private:
    struct SpokenPair {
        MyString w1;
        MyString w2;
        MyString numeral;
    };

    static bool isStageChar(char c) {
        char lc = myToLowerChar(c);
        return lc == 'a' || lc == 'b' || lc == 'c' || lc == 'd';
    }

    static bool hasAnyDigit(const MyString& s) {
        for (int i = 0; i < s.length(); ++i) {
            if (myIsDigit(s[i])) return true;
        }
        return false;
    }

    static bool isAllDigits(const MyString& s) {
        if (s.isEmpty()) return false;
        for (int i = 0; i < s.length(); ++i) {
            if (!myIsDigit(s[i])) return false;
        }
        return true;
    }

    // Detects AMI-style team/meeting codes matching [A-Za-z]{2}\d{4}[A-Za-z]?
    static bool isAmiStyleCode(const MyString& tok) {
        int len = tok.length();
        if (len != 6 && len != 7) return false;
        if (!myIsAlpha(tok[0]) || !myIsAlpha(tok[1])) return false;
        for (int i = 2; i < 6; ++i) {
            if (!myIsDigit(tok[i])) return false;
        }
        if (len == 7 && !myIsAlpha(tok[6])) return false;
        return true;
    }

    static MyString formatAmiCode(const MyString& tok) {
        MyString out(tok);
        if (out.length() >= 2) {
            out[0] = myToUpperChar(out[0]);
            out[1] = myToUpperChar(out[1]);
        }
        if (out.length() == 7) {
            out[6] = myToLowerChar(out[6]);
        }
        return out;
    }

    static bool isKnownTeamInCorpus(const MyString& teamTok,
                                    const TeamIndexTable* teamTable,
                                    const DynamicArray<TurnNode*>* allTurns,
                                    const WeightedGraph* graph) {
        if (teamTable != nullptr) {
            return teamTable->lookupTeam(teamTok) != nullptr;
        }
        if (graph != nullptr) {
            for (int i = 0; i < graph->getNodeCount(); ++i) {
                if (graph->getNode(i).teamId.equalsIgnoreCase(teamTok)) return true;
            }
            return false;
        }
        if (allTurns != nullptr) {
            for (int i = 0; i < allTurns->size(); ++i) {
                if ((*allTurns)[i] && (*allTurns)[i]->teamId.equalsIgnoreCase(teamTok)) {
                    return true;
                }
            }
            return false;
        }
        return true;
    }

    static bool isKnownMeetingInCorpus(const MyString& meetingTok,
                                       const TeamIndexTable* teamTable,
                                       const DynamicArray<TurnNode*>* allTurns,
                                       const WeightedGraph* graph) {
        if (graph != nullptr) {
            return graph->findMeetingIndex(meetingTok) >= 0;
        }
        if (teamTable != nullptr) {
            MyString prefix = meetingTok.substr(0, 6);
            const TeamIndexTable::TeamBucket* b = teamTable->lookupTeam(prefix);
            if (!b) return false;
            if (!b->turns.isEmpty()) {
                for (int i = 0; i < b->turns.size(); ++i) {
                    if (b->turns[i] && b->turns[i]->meetingId.equalsIgnoreCase(meetingTok)) {
                        return true;
                    }
                }
                return false;
            }
        }
        if (allTurns != nullptr) {
            for (int i = 0; i < allTurns->size(); ++i) {
                if ((*allTurns)[i] && (*allTurns)[i]->meetingId.equalsIgnoreCase(meetingTok)) {
                    return true;
                }
            }
            return false;
        }
        return isStageChar(meetingTok[6]);
    }

    // Zero-STL US <-> UK spelling normalizer for AMI corpus queries
    static MyString usUkVariant(const MyString& w) {
        static const char* const kPairs[][2] = {
            {"favorite", "favourite"}, {"favorites", "favourites"},
            {"color", "colour"},       {"colors", "colours"},
            {"colored", "coloured"},   {"colorful", "colourful"},
            {"behavior", "behaviour"}, {"behaviors", "behaviours"},
            {"humor", "humour"},       {"center", "centre"},
            {"centers", "centres"},    {"program", "programme"},
            {"programs", "programmes"},{"realize", "realise"},
            {"realized", "realised"},  {"organize", "organise"},
            {"organized", "organised"},{"analyze", "analyse"},
            {"analyzed", "analysed"},  {"gray", "grey"},
            {"canceled", "cancelled"}, {"labeled", "labelled"}
        };
        const int count = static_cast<int>(sizeof(kPairs) / sizeof(kPairs[0]));
        for (int i = 0; i < count; ++i) {
            if (w.equals(kPairs[i][0])) return MyString(kPairs[i][1]);
            if (w.equals(kPairs[i][1])) return MyString(kPairs[i][0]);
        }
        return MyString("");
    }

    static int parseSpokenNumberWord(const MyString& w) {
        static const char* const kUnits[20] = {
            "zero", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine",
            "ten", "eleven", "twelve", "thirteen", "fourteen", "fifteen", "sixteen",
            "seventeen", "eighteen", "nineteen"
        };
        for (int i = 0; i < 20; ++i) {
            if (w.equals(kUnits[i])) return i;
        }
        static const char* const kTens[8] = {
            "twenty", "thirty", "forty", "fifty", "sixty", "seventy", "eighty", "ninety"
        };
        for (int i = 0; i < 8; ++i) {
            if (w.equals(kTens[i])) return (i + 2) * 10;
        }
        return -1;
    }

    static const char* intToSpokenWord(int v) {
        static const char* const kUnits[20] = {
            "zero", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine",
            "ten", "eleven", "twelve", "thirteen", "fourteen", "fifteen", "sixteen",
            "seventeen", "eighteen", "nineteen"
        };
        static const char* const kTens[8] = {
            "twenty", "thirty", "forty", "fifty", "sixty", "seventy", "eighty", "ninety"
        };
        if (v >= 0 && v < 20) return kUnits[v];
        if (v >= 20 && v <= 90 && (v % 10 == 0)) return kTens[(v / 10) - 2];
        return nullptr;
    }

    // Expands single numeral -> single spoken word (e.g. "50"->"fifty", "15"->"fifteen", "10"->"ten")
    // or spoken word -> numeral ("fifty"->"50", "fifteen"->"15", "ten"->"10")
    static MyString singleNumberEquivalent(const MyString& tok) {
        if (isAllDigits(tok) && tok.length() <= 3) {
            int val = myParseInt(tok.c_str(), -1);
            const char* sw = intToSpokenWord(val);
            if (sw != nullptr) return MyString(sw);
            return MyString("");
        }
        int sval = parseSpokenNumberWord(tok);
        if (sval >= 10) {
            char buf[16];
            myIntToStr(sval, buf, 16);
            return MyString(buf);
        }
        return MyString("");
    }

    // Expands compound numeral ("89", "25", "12.50", "12.20") into spoken adjacent word pairs
    static void expandCompoundNumeral(const MyString& tok, DynamicArray<SpokenPair>& outPairs) {
        int dotPos = tok.find(".", false);
        if (dotPos > 0 && dotPos + 1 < tok.length()) {
            MyString leftStr = tok.substr(0, dotPos);
            MyString rightStr = tok.substr(dotPos + 1, tok.length() - dotPos - 1);
            if (isAllDigits(leftStr) && isAllDigits(rightStr)) {
                int leftVal = myParseInt(leftStr.c_str(), -1);
                int rightVal = myParseInt(rightStr.c_str(), -1);
                if (rightStr.length() == 1 && rightVal > 0) {
                    rightVal *= 10; // e.g. 12.5 -> twelve fifty
                }
                const char* w1 = intToSpokenWord(leftVal);
                const char* w2 = intToSpokenWord(rightVal);
                if (w1 != nullptr && w2 != nullptr) {
                    SpokenPair sp;
                    sp.w1 = MyString(w1);
                    sp.w2 = MyString(w2);
                    sp.numeral = tok;
                    outPairs.pushBack(sp);
                }
            }
            return;
        }
        if (isAllDigits(tok) && tok.length() == 2) {
            int val = myParseInt(tok.c_str(), -1);
            if (val >= 21 && val <= 99 && (val % 10) != 0) {
                const char* w1 = intToSpokenWord((val / 10) * 10);
                const char* w2 = intToSpokenWord(val % 10);
                if (w1 != nullptr && w2 != nullptr) {
                    SpokenPair sp;
                    sp.w1 = MyString(w1);
                    sp.w2 = MyString(w2);
                    sp.numeral = tok;
                    outPairs.pushBack(sp);
                }
            }
        }
    }

    // Forms compound numeral from adjacent spoken tokens (e.g. "eighty"+"nine"->"89", "twelve"+"fifty"->"12.50")
    static MyString spokenPairToNumeral(const MyString& a, const MyString& b) {
        int va = parseSpokenNumberWord(a);
        int vb = parseSpokenNumberWord(b);
        if (va < 0 || vb < 0) return MyString("");

        if (va >= 20 && va <= 90 && (va % 10) == 0 && vb >= 1 && vb <= 9) {
            char buf[16];
            myIntToStr(va + vb, buf, 16);
            return MyString(buf);
        }
        if (va >= 1 && va <= 99 && vb >= 10 && vb <= 90 && (vb <= 19 || (vb % 10) == 0)) {
            MyString out;
            out.appendInt(va);
            out.pushBack('.');
            if (vb < 10) out.pushBack('0');
            out.appendInt(vb);
            return out;
        }
        return MyString("");
    }

    static bool turnHasAdjacentPair(const TurnNode* turn, const MyString& w1,
                                    const MyString& w2, DynamicArray<MyString>& scratchToks) {
        if (!turn) return false;
        tokenizeWords(turn->text, scratchToks);
        for (int i = 0; i + 1 < scratchToks.size(); ++i) {
            if (scratchToks[i].equals(w1) && scratchToks[i + 1].equals(w2)) {
                return true;
            }
        }
        return false;
    }

    static bool isFramingTerm(const MyString& tok) {
        static const char* const kFraming[] = {
            "team", "meeting", "meetings", "speaker", "speakers",
            "planned", "plan", "forced", "force", "forcing",
            "choose", "chose", "chosen", "choosing",
            "show", "shown", "ultimately", "explain", "tell", "actually",
            "solution", "bracket", "pushed", "push",
            "advocated", "advocate", "advocating",
            "conceded", "concede", "conceding",
            "settled", "settle", "settling", "thing", "things",
            "exercise", "tone", "sacrifice", "sacrificed", "sacrificing",
            "leaned", "lean", "towards", "toward", "another", "add", "added", "put", "did",
            "one", "two", "three", "made", "make", "used", "use", "using",
            "want", "wanted", "gave", "give", "went", "got", "kept", "keep",
            "drop", "dropped", "cut", "cuts", "switch", "switched",
            "changed", "change", "changing", "replace", "replaced", "replacing", "total",
            "propose", "proposed", "proposing"
        };
        const int count = static_cast<int>(sizeof(kFraming) / sizeof(kFraming[0]));
        for (int i = 0; i < count; ++i) {
            if (tok.equals(kFraming[i])) return true;
        }
        return false;
    }

    static bool isGenericRemoteNoun(const MyString& tok) {
        static const char* const kGeneric[] = {
            "remote", "control", "design", "product", "device",
            "system", "button", "buttons", "feature", "features"
        };
        const int count = static_cast<int>(sizeof(kGeneric) / sizeof(kGeneric[0]));
        for (int i = 0; i < count; ++i) {
            if (tok.equals(kGeneric[i])) return true;
        }
        return false;
    }

    static bool containsWordBoundaryIgnoreCase(const MyString& text, const MyString& needle) {
        if (needle.isEmpty() || text.length() < needle.length()) return false;
        int start = 0;
        int nLen = needle.length();
        int tLen = text.length();
        while (start <= tLen - nLen) {
            int pos = text.findFrom(needle.c_str(), start, true);
            if (pos < 0) return false;
            bool leftOk = (pos == 0) || !myIsAlphaNum(text[pos - 1]);
            bool rightOk = (pos + nLen >= tLen) || !myIsAlphaNum(text[pos + nLen]);
            if (leftOk && rightOk) return true;
            start = pos + 1;
        }
        return false;
    }

    static bool passesFilter(const TurnNode* t, const MyString& teamFilter,
                             const DynamicArray<MyString>& targetMeetings) {
        if (!t) return false;
        if (!teamFilter.isEmpty() && !teamFilter.equalsIgnoreCase("ALL") &&
            !teamFilter.equalsIgnoreCase("AUTO")) {
            if (teamFilter.length() == 7) {
                if (!t->meetingId.equalsIgnoreCase(teamFilter)) return false;
            } else if (!t->teamId.equalsIgnoreCase(teamFilter)) {
                return false;
            }
        }
        if (!targetMeetings.isEmpty()) {
            bool matchM = false;
            for (int i = 0; i < targetMeetings.size(); ++i) {
                if (t->meetingId.equalsIgnoreCase(targetMeetings[i])) {
                    matchM = true;
                    break;
                }
            }
            if (!matchM) return false;
        }
        return true;
    }

    static double stageWeight(char stage) {
        switch (myToLowerChar(stage)) {
            case 'd': return 0.90;
            case 'c': return 0.55;
            case 'b': return 0.25;
            default:  return 0.00;
        }
    }

    static void intersectTurnLists(const DynamicArray<TurnNode*>& a,
                                   const DynamicArray<TurnNode*>& b,
                                   DynamicArray<TurnNode*>& out) {
        out.clear();
        int i = 0, j = 0;
        while (i < a.size() && j < b.size()) {
            int idA = a[i]->turnId;
            int idB = b[j]->turnId;
            if (idA == idB) {
                out.pushBack(a[i]);
                ++i;
                ++j;
            } else if (idA < idB) {
                ++i;
            } else {
                ++j;
            }
        }
    }

    static void unionTurnLists(const DynamicArray<TurnNode*>& a,
                               const DynamicArray<TurnNode*>& b,
                               DynamicArray<TurnNode*>& out) {
        out.clear();
        int i = 0, j = 0;
        while (i < a.size() && j < b.size()) {
            int idA = a[i]->turnId;
            int idB = b[j]->turnId;
            if (idA == idB) {
                out.pushBack(a[i]);
                ++i;
                ++j;
            } else if (idA < idB) {
                out.pushBack(a[i]);
                ++i;
            } else {
                out.pushBack(b[j]);
                ++j;
            }
        }
        while (i < a.size()) out.pushBack(a[i++]);
        while (j < b.size()) out.pushBack(b[j++]);
    }

    static void insertTurnSorted(DynamicArray<TurnNode*>& list, TurnNode* t) {
        if (!t) return;
        for (int i = 0; i < list.size(); ++i) {
            if (list[i]->turnId == t->turnId) return;
            if (list[i]->turnId > t->turnId) {
                list.pushBack(nullptr);
                for (int k = list.size() - 1; k > i; --k) {
                    list[k] = list[k - 1];
                }
                list[i] = t;
                return;
            }
        }
        list.pushBack(t);
    }

    static int findPostingTF(const DynamicArray<Posting>& postings, int turnId) {
        int lo = 0;
        int hi = postings.size() - 1;
        while (lo <= hi) {
            int mid = lo + (hi - lo) / 2;
            int midId = postings[mid].turn->turnId;
            if (midId == turnId) return postings[mid].termFreq;
            if (midId < turnId) lo = mid + 1;
            else hi = mid - 1;
        }
        return 0;
    }

    static void appendCsvLimited(MyString& dest, const MyString& item, int maxItems = 10) {
        if (item.isEmpty()) return;
        int commas = 0;
        for (int i = 0; i < dest.length(); ++i) {
            if (dest[i] == ',') ++commas;
        }
        if (commas >= maxItems - 1 && !dest.isEmpty()) return;
        if (!dest.isEmpty()) dest.append(", ");
        dest.append(item);
    }

public:
    static void search(const MyString& query,
                       const MyString& teamFilter,
                       bool temporalBoost,
                       int topK,
                       const InvertedIndex& globalIndex,
                       const StopwordSet& stopwords,
                       int totalTurns,
                       double avgDocLen,
                       DynamicArray<SearchResult>& outResults,
                       SearchDiagnostics& outDiag,
                       const TeamIndexTable* teamTable = nullptr,
                       const DynamicArray<TurnNode*>* allTurns = nullptr,
                       const WeightedGraph* graph = nullptr) {
        outResults.clear();
        outDiag = SearchDiagnostics();
        if (totalTurns <= 0 || topK <= 0) return;

        bool isWildcardFilter = teamFilter.isEmpty() ||
                                teamFilter.equalsIgnoreCase("ALL") ||
                                teamFilter.equalsIgnoreCase("AUTO");

        // 0a. Validate explicit teamFilter against known corpus teams/meetings (fail closed)
        if (!isWildcardFilter) {
            if (isAmiStyleCode(teamFilter)) {
                if (teamFilter.length() == 6) {
                    if (!isKnownTeamInCorpus(teamFilter, teamTable, allTurns, graph)) {
                        outDiag.unknownScopeCode = true;
                        outDiag.unknownScopeStr = formatAmiCode(teamFilter);
                        outDiag.hasSufficientEvidence = false;
                        outDiag.groundingReason = "Unknown team/meeting code not present in the 27-transcript corpus.";
                        return;
                    }
                } else {
                    if (!isKnownMeetingInCorpus(teamFilter, teamTable, allTurns, graph)) {
                        outDiag.unknownScopeCode = true;
                        outDiag.unknownScopeStr = formatAmiCode(teamFilter);
                        outDiag.hasSufficientEvidence = false;
                        outDiag.groundingReason = "Unknown team/meeting code not present in the 27-transcript corpus.";
                        return;
                    }
                }
            } else if (teamTable != nullptr && teamTable->lookupTeam(teamFilter) == nullptr) {
                outDiag.unknownScopeCode = true;
                outDiag.unknownScopeStr = teamFilter;
                outDiag.hasSufficientEvidence = false;
                outDiag.groundingReason = "Unknown team/meeting code not present in the 27-transcript corpus.";
                return;
            }
        }

        // 0b. Tokenize query and validate any explicit AMI-style team/meeting codes in query
        DynamicArray<MyString> rawToks(16);
        tokenizeWords(query, rawToks);
        outDiag.rawTokens = rawToks.size();

        DynamicArray<MyString> targetMeetings(4);
        MyString inferredTeamScope;
        for (int i = 0; i < rawToks.size(); ++i) {
            const MyString& tok = rawToks[i];
            if (!isAmiStyleCode(tok)) continue;

            if (tok.length() == 6) {
                if (!isKnownTeamInCorpus(tok, teamTable, allTurns, graph)) {
                    outDiag.unknownScopeCode = true;
                    outDiag.unknownScopeStr = formatAmiCode(tok);
                    outDiag.hasSufficientEvidence = false;
                    outDiag.groundingReason = "Unknown team/meeting code not present in the 27-transcript corpus.";
                    return;
                }
                if (inferredTeamScope.isEmpty()) inferredTeamScope = formatAmiCode(tok);
            } else {
                if (!isKnownMeetingInCorpus(tok, teamTable, allTurns, graph)) {
                    outDiag.unknownScopeCode = true;
                    outDiag.unknownScopeStr = formatAmiCode(tok);
                    outDiag.hasSufficientEvidence = false;
                    outDiag.groundingReason = "Unknown team/meeting code not present in the 27-transcript corpus.";
                    return;
                }
                if (!targetMeetings.contains(tok)) {
                    targetMeetings.pushBack(tok);
                    appendCsvLimited(outDiag.meetingScopeStr, formatAmiCode(tok), 4);
                }
                if (inferredTeamScope.isEmpty()) inferredTeamScope = formatAmiCode(tok.substr(0, 6));
            }
        }

        // 0c. Select O(1) Team-Partitioned Index when scoped to a team
        MyString effectiveFilter = teamFilter;
        if (teamFilter.equalsIgnoreCase("AUTO") && !inferredTeamScope.isEmpty()) {
            effectiveFilter = inferredTeamScope;
            isWildcardFilter = false;
        }

        const InvertedIndex* activeIndex = &globalIndex;
        const TeamIndexTable::TeamBucket* teamBucket = nullptr;
        int scopeTurnCount = totalTurns;
        if (teamTable != nullptr && !isWildcardFilter) {
            MyString teamKey = (effectiveFilter.length() == 7)
                ? effectiveFilter.substr(0, 6)
                : effectiveFilter;
            teamBucket = teamTable->lookupTeam(teamKey);
            if (teamBucket != nullptr && teamBucket->index != nullptr) {
                activeIndex = teamBucket->index;
                outDiag.usedTeamPartition = true;
                scopeTurnCount = (teamBucket->turns.size() > 0) ? teamBucket->turns.size() : totalTurns;
            }
        }
        outDiag.scannedCorpusTurns = scopeTurnCount;

        // 0d. Detect adjacent spoken-number pairs in rawToks (e.g. "eighty"+"nine" -> "89")
        DynamicArray<SpokenPair> querySpokenPairs(4);
        DynamicArray<int> rawTokenPairIdx(rawToks.size());
        for (int i = 0; i < rawToks.size(); ++i) rawTokenPairIdx.pushBack(-1);

        for (int i = 0; i + 1 < rawToks.size(); ++i) {
            MyString comp = spokenPairToNumeral(rawToks[i], rawToks[i + 1]);
            if (!comp.isEmpty()) {
                SpokenPair sp;
                sp.w1 = rawToks[i];
                sp.w2 = rawToks[i + 1];
                sp.numeral = comp;
                int idx = querySpokenPairs.size();
                querySpokenPairs.pushBack(sp);
                rawTokenPairIdx[i] = idx;
                rawTokenPairIdx[i + 1] = idx;
            }
        }

        // 0e. Prune stopwords, single-char tokens, and scope codes (NEVER re-insert stopwords)
        DynamicArray<MyString> queryTerms(16);
        DynamicArray<bool> isCoreTerm(16);
        DynamicArray<int> termCompoundPairIdx(16); // >=0 if token came from adjacent spoken-number pair

        for (int i = 0; i < rawToks.size(); ++i) {
            const MyString& tok = rawToks[i];
            if (tok.length() < 2) {
                ++outDiag.prunedStopwords;
                continue;
            }
            if (stopwords.contains(tok)) {
                ++outDiag.prunedStopwords;
                continue;
            }
            if (!isWildcardFilter && tok.equalsIgnoreCase(effectiveFilter)) {
                ++outDiag.prunedStopwords;
                continue;
            }
            if (isAmiStyleCode(tok)) {
                // Known 6-char team or 7-char meeting scope token
                if (targetMeetings.contains(tok) ||
                    (tok.length() == 6 && (isWildcardFilter || tok.equalsIgnoreCase(effectiveFilter)))) {
                    ++outDiag.prunedStopwords;
                    continue;
                }
            }

            int existingIdx = -1;
            for (int q = 0; q < queryTerms.size(); ++q) {
                if (queryTerms[q].equals(tok)) {
                    existingIdx = q;
                    break;
                }
            }
            bool partOfSpokenPair = (rawTokenPairIdx[i] >= 0);
            bool coreFlag = partOfSpokenPair || !isFramingTerm(tok);

            if (existingIdx < 0) {
                queryTerms.pushBack(tok);
                isCoreTerm.pushBack(coreFlag);
                termCompoundPairIdx.pushBack(rawTokenPairIdx[i]);
            } else {
                if (coreFlag) isCoreTerm[existingIdx] = true;
                if (termCompoundPairIdx[existingIdx] < 0 && rawTokenPairIdx[i] >= 0) {
                    termCompoundPairIdx[existingIdx] = rawTokenPairIdx[i];
                }
            }
        }

        outDiag.activeTokens = queryTerms.size();
        if (queryTerms.isEmpty()) {
            outDiag.hasSufficientEvidence = false;
            outDiag.groundingReason = "Query contains only stopwords or scope tokens with no searchable terms.";
            return;
        }

        // Promote framing terms to core if query has ONLY framing terms
        int coreCount = 0;
        for (int i = 0; i < queryTerms.size(); ++i) {
            if (isCoreTerm[i]) ++coreCount;
        }
        if (coreCount == 0) {
            for (int i = 0; i < queryTerms.size(); ++i) {
                isCoreTerm[i] = true;
            }
            coreCount = queryTerms.size();
        }
        outDiag.coreTokens = coreCount;

        // 1. Fetch exact + stemmed + US/UK + spoken-number aligned posting lists from active HashTable
        DynamicArray<const InvertedIndex::Entry*> exactEntries(queryTerms.size());
        DynamicArray<const InvertedIndex::Entry*> stemEntries(queryTerms.size());
        DynamicArray<const InvertedIndex::Entry*> altExactEntries(queryTerms.size());
        DynamicArray<const InvertedIndex::Entry*> altStemEntries(queryTerms.size());
        DynamicArray<const InvertedIndex::Entry*> numAltEntries(queryTerms.size());
        DynamicArray<const InvertedIndex::Entry*> compNumEntries(queryTerms.size());
        DynamicArray<MyString> queryAlts(queryTerms.size());
        DynamicArray<DynamicArray<TurnNode*>> filteredPerTerm(queryTerms.size());
        DynamicArray<DynamicArray<int>> pairMatchedTurnIds(queryTerms.size());
        DynamicArray<SpokenPair> allNumeralPairs(8);

        // Include spoken pairs from query words (for phrase-alignment bonus)
        for (int p = 0; p < querySpokenPairs.size(); ++p) {
            allNumeralPairs.pushBack(querySpokenPairs[p]);
        }

        bool fastTeamPass = outDiag.usedTeamPartition && targetMeetings.isEmpty();

        auto collectFiltered = [&](const InvertedIndex::Entry* e, DynamicArray<TurnNode*>& dest) {
            dest.clear();
            if (!e) return;
            if (fastTeamPass) {
                for (int p = 0; p < e->postings.size(); ++p) {
                    dest.pushBack(e->postings[p].turn);
                }
                return;
            }
            for (int p = 0; p < e->postings.size(); ++p) {
                TurnNode* t = e->postings[p].turn;
                if (passesFilter(t, effectiveFilter, targetMeetings)) {
                    dest.pushBack(t);
                }
            }
        };

        DynamicArray<MyString> scratchToks(48);
        for (int i = 0; i < queryTerms.size(); ++i) {
            const MyString& qTerm = queryTerms[i];
            const InvertedIndex::Entry* exact = activeIndex->lookup(qTerm);
            MyString stem = myStemToken(qTerm);
            const InvertedIndex::Entry* stemmed =
                (!stem.equals(qTerm)) ? activeIndex->lookup(stem) : nullptr;

            MyString alt = usUkVariant(qTerm);
            queryAlts.pushBack(alt);
            const InvertedIndex::Entry* altExact = !alt.isEmpty() ? activeIndex->lookup(alt) : nullptr;
            MyString altStem = !alt.isEmpty() ? myStemToken(alt) : MyString("");
            const InvertedIndex::Entry* altStemmed =
                (!altStem.isEmpty() && !altStem.equals(alt)) ? activeIndex->lookup(altStem) : nullptr;

            // Single spoken <-> numeral alignment (e.g. "50"<->"fifty", "15"<->"fifteen", "10"<->"ten")
            MyString numSingle = singleNumberEquivalent(qTerm);
            const InvertedIndex::Entry* numSingleEntry =
                !numSingle.isEmpty() ? activeIndex->lookup(numSingle) : nullptr;

            // If token came from adjacent spoken pair ("eighty"+"nine", "twelve"+"twenty"),
            // always also check literal compound numeral ("89", "12.20") even if single numeral exists
            const InvertedIndex::Entry* compNumEntry = nullptr;
            if (termCompoundPairIdx[i] >= 0) {
                const MyString& compNum = querySpokenPairs[termCompoundPairIdx[i]].numeral;
                const InvertedIndex::Entry* candComp = activeIndex->lookup(compNum);
                if (candComp != nullptr && candComp != numSingleEntry) {
                    compNumEntry = candComp;
                }
            }

            exactEntries.pushBack(exact);
            stemEntries.pushBack(stemmed);
            altExactEntries.pushBack(altExact);
            altStemEntries.pushBack(altStemmed);
            numAltEntries.pushBack(numSingleEntry);
            compNumEntries.pushBack(compNumEntry);

            DynamicArray<TurnNode*> exactList(16), stemList(16), mergedTermList(32), scratchList(32);
            collectFiltered(exact, exactList);
            collectFiltered(stemmed, stemList);
            if (stemList.isEmpty()) mergedTermList = exactList;
            else if (exactList.isEmpty()) mergedTermList = stemList;
            else unionTurnLists(exactList, stemList, mergedTermList);

            if (altExact) {
                collectFiltered(altExact, scratchList);
                if (!scratchList.isEmpty()) {
                    DynamicArray<TurnNode*> combined(mergedTermList.size() + scratchList.size());
                    unionTurnLists(mergedTermList, scratchList, combined);
                    mergedTermList = combined;
                }
            }
            if (altStemmed) {
                collectFiltered(altStemmed, scratchList);
                if (!scratchList.isEmpty()) {
                    DynamicArray<TurnNode*> combined(mergedTermList.size() + scratchList.size());
                    unionTurnLists(mergedTermList, scratchList, combined);
                    mergedTermList = combined;
                }
            }
            if (numSingleEntry) {
                collectFiltered(numSingleEntry, scratchList);
                if (!scratchList.isEmpty()) {
                    DynamicArray<TurnNode*> combined(mergedTermList.size() + scratchList.size());
                    unionTurnLists(mergedTermList, scratchList, combined);
                    mergedTermList = combined;
                }
            }
            if (compNumEntry) {
                collectFiltered(compNumEntry, scratchList);
                if (!scratchList.isEmpty()) {
                    DynamicArray<TurnNode*> combined(mergedTermList.size() + scratchList.size());
                    unionTurnLists(mergedTermList, scratchList, combined);
                    mergedTermList = combined;
                }
            }

            // Compound numeral -> adjacent spoken pair alignment ("89" -> "eighty"+"nine", "12.50" -> "twelve"+"fifty")
            DynamicArray<int> matchedPairIds(4);
            DynamicArray<SpokenPair> expandedPairs(2);
            expandCompoundNumeral(qTerm, expandedPairs);
            for (int p = 0; p < expandedPairs.size(); ++p) {
                allNumeralPairs.pushBack(expandedPairs[p]);
                const InvertedIndex::Entry* eA = activeIndex->lookup(expandedPairs[p].w1);
                const InvertedIndex::Entry* eB = activeIndex->lookup(expandedPairs[p].w2);
                if (eA && eB) {
                    DynamicArray<TurnNode*> listA(16), listB(16), bothList(16);
                    collectFiltered(eA, listA);
                    collectFiltered(eB, listB);
                    intersectTurnLists(listA, listB, bothList);
                    for (int bIdx = 0; bIdx < bothList.size(); ++bIdx) {
                        TurnNode* cand = bothList[bIdx];
                        if (turnHasAdjacentPair(cand, expandedPairs[p].w1, expandedPairs[p].w2, scratchToks)) {
                            insertTurnSorted(mergedTermList, cand);
                            if (!matchedPairIds.contains(cand->turnId)) {
                                matchedPairIds.pushBack(cand->turnId);
                            }
                        }
                    }
                }
            }

            pairMatchedTurnIds.pushBack(matchedPairIds);
            filteredPerTerm.pushBack(mergedTermList);
        }

        // 2. Smart AND-with-OR Fallback over CORE terms
        DynamicArray<int> coreIndices(queryTerms.size());
        for (int i = 0; i < queryTerms.size(); ++i) {
            if (isCoreTerm[i]) coreIndices.pushBack(i);
        }

        DynamicArray<TurnNode*> andHits(32);
        bool hasEmptyCoreTerm = false;
        for (int c = 0; c < coreIndices.size(); ++c) {
            if (filteredPerTerm[coreIndices[c]].isEmpty()) {
                hasEmptyCoreTerm = true;
                break;
            }
        }

        if (!hasEmptyCoreTerm && !coreIndices.isEmpty()) {
            andHits = filteredPerTerm[coreIndices[0]];
            for (int c = 1; c < coreIndices.size(); ++c) {
                DynamicArray<TurnNode*> nextAnd(andHits.size());
                intersectTurnLists(andHits, filteredPerTerm[coreIndices[c]], nextAnd);
                andHits = nextAnd;
            }
        }
        outDiag.andCandidateCount = andHits.size();

        DynamicArray<TurnNode*> candidates(64);
        if (andHits.size() >= topK || coreIndices.size() == 1) {
            candidates = andHits;
            outDiag.usedOrFallback = false;
            outDiag.unionCandidateCount = andHits.size();
        } else {
            outDiag.usedOrFallback = true;
            for (int c = 0; c < coreIndices.size(); ++c) {
                int idx = coreIndices[c];
                if (filteredPerTerm[idx].isEmpty()) continue;
                if (candidates.isEmpty()) {
                    candidates = filteredPerTerm[idx];
                } else {
                    DynamicArray<TurnNode*> merged(candidates.size() + filteredPerTerm[idx].size());
                    unionTurnLists(candidates, filteredPerTerm[idx], merged);
                    candidates = merged;
                }
            }
            outDiag.unionCandidateCount = candidates.size();
        }

        // Compute core coverage & discriminating count from scoped index
        int discriminatingCoreMatched = 0;
        for (int c = 0; c < coreIndices.size(); ++c) {
            int q = coreIndices[c];
            int df = filteredPerTerm[q].size();
            if (df > scopeTurnCount) df = scopeTurnCount;
            if (df > 0) {
                ++outDiag.matchedCoreTokens;
                appendCsvLimited(outDiag.matchedTermsStr, queryTerms[q], 10);
                if (!isGenericRemoteNoun(queryTerms[q]) &&
                    static_cast<double>(df) <= 0.12 * static_cast<double>(scopeTurnCount)) {
                    ++discriminatingCoreMatched;
                }
            } else {
                ++outDiag.unindexedCoreTokens;
                appendCsvLimited(outDiag.missingTermsStr, queryTerms[q], 10);
            }
        }
        outDiag.coreCoverage = (outDiag.coreTokens > 0)
            ? (static_cast<double>(outDiag.matchedCoreTokens) / static_cast<double>(outDiag.coreTokens))
            : 0.0;

        // 2b. Word-Boundary Safe Raw Substring Fallback (only for tokens length >= 4 or digits/decimals)
        if (candidates.isEmpty()) {
            const DynamicArray<TurnNode*>* scanPool =
                (teamBucket != nullptr) ? &teamBucket->turns : allTurns;
            if (scanPool != nullptr) {
                outDiag.usedSubstringFallback = true;
                MyString cleanQ = query.trim();
                bool cleanQEligible = (cleanQ.length() >= 4 || hasAnyDigit(cleanQ));
                DynamicArray<bool> coreMatchedInFallback(coreIndices.size());
                for (int c = 0; c < coreIndices.size(); ++c) coreMatchedInFallback.pushBack(false);

                for (int i = 0; i < scanPool->size(); ++i) {
                    TurnNode* t = (*scanPool)[i];
                    if (!passesFilter(t, effectiveFilter, targetMeetings)) continue;

                    bool fullPhraseHit = cleanQEligible &&
                        (containsWordBoundaryIgnoreCase(t->text, cleanQ) ||
                         t->speaker.containsIgnoreCase(cleanQ.c_str()) ||
                         t->timestamp.containsIgnoreCase(cleanQ.c_str()) ||
                         t->meetingId.containsIgnoreCase(cleanQ.c_str()));

                    int subMatchedCount = 0;
                    if (!fullPhraseHit) {
                        for (int c = 0; c < coreIndices.size(); ++c) {
                            const MyString& term = queryTerms[coreIndices[c]];
                            if (term.length() < 4 && !hasAnyDigit(term)) continue;
                            if (containsWordBoundaryIgnoreCase(t->text, term)) {
                                ++subMatchedCount;
                                coreMatchedInFallback[c] = true;
                            }
                        }
                    } else {
                        subMatchedCount = coreIndices.size();
                        for (int c = 0; c < coreIndices.size(); ++c) coreMatchedInFallback[c] = true;
                    }

                    if (fullPhraseHit || subMatchedCount > 0) {
                        SearchResult sr;
                        sr.turn = t;
                        sr.bm25Score = fullPhraseHit ? 6.0 : (1.5 * static_cast<double>(subMatchedCount));
                        sr.stageBonus = temporalBoost ? stageWeight(t->stage) : 0.0;
                        sr.finalScore = sr.bm25Score + sr.stageBonus;
                        sr.matchedTerms = subMatchedCount;
                        sr.totalQueryTerms = coreIndices.size();
                        sr.isAndMatch = fullPhraseHit;
                        sr.isSubstringHit = true;
                        outResults.pushBack(sr);
                        if (outResults.size() >= topK) break;
                    }
                }
                manualHeapSortDesc(outResults);

                if (!outResults.isEmpty()) {
                    outDiag.matchedCoreTokens = 0;
                    outDiag.unindexedCoreTokens = 0;
                    outDiag.matchedTermsStr.clear();
                    outDiag.missingTermsStr.clear();
                    discriminatingCoreMatched = 0;
                    for (int c = 0; c < coreIndices.size(); ++c) {
                        int q = coreIndices[c];
                        if (coreMatchedInFallback[c]) {
                            ++outDiag.matchedCoreTokens;
                            appendCsvLimited(outDiag.matchedTermsStr, queryTerms[q], 10);
                            if (!isGenericRemoteNoun(queryTerms[q])) ++discriminatingCoreMatched;
                        } else {
                            ++outDiag.unindexedCoreTokens;
                            appendCsvLimited(outDiag.missingTermsStr, queryTerms[q], 10);
                        }
                    }
                    outDiag.coreCoverage = (outDiag.coreTokens > 0)
                        ? (static_cast<double>(outDiag.matchedCoreTokens) / static_cast<double>(outDiag.coreTokens))
                        : 0.0;
                }
            }

            outDiag.topFinalScore = (!outResults.isEmpty()) ? outResults[0].finalScore : 0.0;
            bool gateFail = outResults.isEmpty() || outDiag.matchedCoreTokens == 0 ||
                            (outDiag.unindexedCoreTokens > 0 &&
                             (discriminatingCoreMatched == 0 || outDiag.coreCoverage < 0.70)) ||
                            (outDiag.coreTokens >= 1 && outDiag.topFinalScore < 1.2);
            outDiag.hasSufficientEvidence = !gateFail;
            outDiag.groundingReason = gateFail
                ? MyString("Insufficient corpus evidence for core query terms.")
                : MyString("Grounded via exact phrase/token boundary match.");
            return;
        }

        // 3. Score candidates with Okapi BM25 (combined effective DF IDF) + Substance +
        //    Bigram & Spoken-Number Phrase Alignment + Stage Precedence -> MaxHeap
        const double k1 = 1.5;
        const double b = 0.75;
        double safeAvgLen = (avgDocLen > 1.0) ? avgDocLen : 12.0;

        DynamicArray<double> idfs(queryTerms.size());
        for (int i = 0; i < queryTerms.size(); ++i) {
            int df = filteredPerTerm[i].size();
            if (df > scopeTurnCount) df = scopeTurnCount;
            double idf = std::log((static_cast<double>(scopeTurnCount) - df + 0.5) / (df + 0.5) + 1.0);
            if (idf < 0.15) idf = 0.15;
            idfs.pushBack(idf);
        }

        MaxHeap<SearchResult> maxHeap;
        DynamicArray<MyString> turnTokens(48);
        for (int c = 0; c < candidates.size(); ++c) {
            TurnNode* turn = candidates[c];
            double bm25Core = 0.0;
            double bm25Framing = 0.0;
            int matchedCore = 0;
            int matchedTotal = 0;
            double dl = (turn->wordCount > 0) ? static_cast<double>(turn->wordCount) : 1.0;

            for (int q = 0; q < queryTerms.size(); ++q) {
                int tfExact = (exactEntries[q] != nullptr)
                    ? findPostingTF(exactEntries[q]->postings, turn->turnId) : 0;
                if (tfExact == 0 && altExactEntries[q] != nullptr) {
                    tfExact = findPostingTF(altExactEntries[q]->postings, turn->turnId);
                }
                int tfStem = (tfExact == 0 && stemEntries[q] != nullptr)
                    ? findPostingTF(stemEntries[q]->postings, turn->turnId) : 0;
                if (tfExact == 0 && tfStem == 0 && altStemEntries[q] != nullptr) {
                    tfStem = findPostingTF(altStemEntries[q]->postings, turn->turnId);
                }
                int tfNum = 0;
                if (tfExact == 0 && tfStem == 0) {
                    if (numAltEntries[q] != nullptr) {
                        tfNum = findPostingTF(numAltEntries[q]->postings, turn->turnId);
                    }
                    if (tfNum == 0 && compNumEntries[q] != nullptr) {
                        tfNum = findPostingTF(compNumEntries[q]->postings, turn->turnId);
                    }
                    if (tfNum == 0 && pairMatchedTurnIds[q].contains(turn->turnId)) {
                        tfNum = 1;
                    }
                }

                int tf = (tfExact > 0) ? tfExact : ((tfStem > 0) ? tfStem : tfNum);
                if (tf > 0) {
                    ++matchedTotal;
                    if (isCoreTerm[q]) ++matchedCore;
                    double exactWeight = (tfExact > 0) ? 1.15 : ((tfStem > 0) ? 0.85 : 1.05);
                    double num = tf * (k1 + 1.0);
                    double den = tf + k1 * (1.0 - b + b * (dl / safeAvgLen));
                    double termScore = exactWeight * idfs[q] * (num / den);
                    if (isCoreTerm[q]) {
                        bm25Core += termScore;
                    } else {
                        bm25Framing += 0.25 * termScore;
                    }
                }
            }

            if (matchedCore == 0) continue;

            double substance = 1.0;
            if (coreCount > 1) {
                if (turn->wordCount <= 4) substance = 0.40;
                else if (turn->wordCount <= 7) substance = 0.72;
            }

            double phraseBonus = 0.0;
            bool needTokens = (matchedTotal >= 2 && queryTerms.size() >= 2 && turn->wordCount <= 90) ||
                              (!allNumeralPairs.isEmpty());
            if (needTokens) {
                tokenizeWords(turn->text, turnTokens);
                if (matchedTotal >= 2 && queryTerms.size() >= 2 && turn->wordCount <= 90) {
                    auto tokEqTerm = [&](const MyString& tok, int qIdx) -> bool {
                        if (tok.equals(queryTerms[qIdx])) return true;
                        if (!queryAlts[qIdx].isEmpty() && tok.equals(queryAlts[qIdx])) return true;
                        return false;
                    };
                    for (int q = 0; q + 1 < queryTerms.size(); ++q) {
                        bool pairMatched = false;
                        for (int tIdx = 0; tIdx + 1 < turnTokens.size() && !pairMatched; ++tIdx) {
                            if (tokEqTerm(turnTokens[tIdx], q) &&
                                (tokEqTerm(turnTokens[tIdx + 1], q + 1) ||
                                 (tIdx + 2 < turnTokens.size() && tokEqTerm(turnTokens[tIdx + 2], q + 1)))) {
                                phraseBonus += 1.65;
                                pairMatched = true;
                            }
                        }
                    }
                }

                // Spoken-number <-> numeral phrase-alignment bonus
                for (int p = 0; p < allNumeralPairs.size(); ++p) {
                    bool pairHit = false;
                    for (int tIdx = 0; tIdx < turnTokens.size() && !pairHit; ++tIdx) {
                        if (turnTokens[tIdx].equals(allNumeralPairs[p].numeral)) {
                            pairHit = true;
                        } else if (tIdx + 1 < turnTokens.size() &&
                                   turnTokens[tIdx].equals(allNumeralPairs[p].w1) &&
                                   turnTokens[tIdx + 1].equals(allNumeralPairs[p].w2)) {
                            pairHit = true;
                        }
                    }
                    if (pairHit) {
                        phraseBonus += 2.20;
                    }
                }
            }

            double coverage = static_cast<double>(matchedCore) / static_cast<double>(coreCount);
            double synergy = (matchedCore == coreCount && coreCount > 1)
                ? (1.40 + 0.25 * static_cast<double>(matchedCore))
                : ((0.45 + 0.55 * coverage * coverage) * (1.0 + 0.30 * static_cast<double>(matchedCore - 1)));

            double rawWeighted = (bm25Core * synergy + bm25Framing + phraseBonus) * substance;
            double sBonus = temporalBoost ? (stageWeight(turn->stage) * (1.0 + 0.14 * rawWeighted)) : 0.0;

            SearchResult res;
            res.turn = turn;
            res.bm25Score = rawWeighted;
            res.stageBonus = sBonus;
            res.finalScore = rawWeighted + sBonus;
            res.matchedTerms = matchedCore;
            res.totalQueryTerms = coreCount;
            res.isAndMatch = (matchedCore == coreCount);
            maxHeap.push(res);
        }

        SearchResult topItem;
        while (outResults.size() < topK && maxHeap.pop(topItem)) {
            outResults.pushBack(topItem);
        }

        // 4. Final Grounding Gate (SPEC §3.1.3)
        outDiag.topFinalScore = (!outResults.isEmpty()) ? outResults[0].finalScore : 0.0;
        bool gateFail = false;
        if (outDiag.unknownScopeCode || outResults.isEmpty() || outDiag.matchedCoreTokens == 0) {
            gateFail = true;
            outDiag.groundingReason = "No matching core terms found in the scoped corpus.";
        } else if (outDiag.unindexedCoreTokens > 0 &&
                   (discriminatingCoreMatched == 0 || outDiag.coreCoverage < 0.70)) {
            gateFail = true;
            outDiag.groundingReason = "Missing core query term(s) in scoped corpus with insufficient discriminating coverage.";
        } else if (outDiag.coreTokens >= 1 && outDiag.topFinalScore < 1.2) {
            gateFail = true;
            outDiag.groundingReason = "Top retrieval score below grounding confidence threshold.";
        } else {
            outDiag.groundingReason = "Grounded in scoped corpus evidence.";
        }
        outDiag.hasSufficientEvidence = !gateFail;
    }
};

#endif // BM25_RANKER_H
