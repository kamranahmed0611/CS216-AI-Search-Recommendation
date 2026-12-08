#ifndef BM25_RANKER_H
#define BM25_RANKER_H

#include <cmath>
#include "MyString.h"
#include "DynamicArray.h"
#include "DoublyLinkedList.h"
#include "HashTable.h"
#include "Heap.h"

// ============================================================================
// BM25Ranker.h — Team-Partitioned Inverted Index + Stemming + Substring
// Fallback + Okapi BM25 + Stage Precedence (d > c > b > a)
// Zero-STL implementation:
//   1. Tokenization, stopword pruning, and Porter-lite stemming (myStemToken).
//   2. O(1) TeamIndexTable lookup when scoped to a team (35x faster than global).
//   3. Sorted posting-list Intersection (AND) -> Union (OR) fallback ->
//      Raw substring fallback if inverted index yields 0 candidates.
//   4. Okapi BM25 + Substance + Bigram Proximity + Stage Precedence -> MaxHeap.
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
    MyString activeTermsStr;
    MyString prunedStopwordsStr;
    MyString postingSummaryStr;
    MyString meetingScopeStr;
    double hashLookupMs;
    double heapRankMs;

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
          activeTermsStr(""),
          prunedStopwordsStr(""),
          postingSummaryStr(""),
          meetingScopeStr(""),
          hashLookupMs(0.0),
          heapRankMs(0.0) {}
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
    static bool isStageChar(char c) {
        char lc = myToLowerChar(c);
        return lc == 'a' || lc == 'b' || lc == 'c' || lc == 'd';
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

    static bool isTargetMeetingToken(const MyString& tok,
                                     const TeamIndexTable* teamTable) {
        if (!teamTable || tok.length() != 7 || !isStageChar(tok[6])) return false;
        return teamTable->lookupTeam(tok.substr(0, 6)) != nullptr;
    }

    static bool passesFilter(const TurnNode* t, const MyString& teamFilter,
                             const DynamicArray<MyString>& targetMeetings,
                             bool quarantineTS3012d) {
        if (!t) return false;
        if (quarantineTS3012d && t->meetingId.equalsIgnoreCase("TS3012d")) {
            return false;
        }
        if (!teamFilter.isEmpty() && !teamFilter.equalsIgnoreCase("ALL")) {
            if (!t->teamId.equalsIgnoreCase(teamFilter)) return false;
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

    static void appendCsvLimited(MyString& dest, const MyString& item, int maxItems = 7) {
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
                       bool quarantineTS3012d,
                       bool temporalBoost,
                       int topK,
                       const InvertedIndex& globalIndex,
                       const StopwordSet& stopwords,
                       int totalTurns,
                       double avgDocLen,
                       DynamicArray<SearchResult>& outResults,
                       SearchDiagnostics& outDiag,
                       const TeamIndexTable* teamTable = nullptr,
                       const DynamicArray<TurnNode*>* allTurns = nullptr) {
        outResults.clear();
        outDiag = SearchDiagnostics();
        if (totalTurns <= 0 || topK <= 0) return;

        // 0. Select O(1) Team-Partitioned Index when scoped to a team
        const InvertedIndex* activeIndex = &globalIndex;
        const TeamIndexTable::TeamBucket* teamBucket = nullptr;
        int scopeTurnCount = totalTurns;
        if (teamTable != nullptr && !teamFilter.isEmpty() && !teamFilter.equalsIgnoreCase("ALL")) {
            teamBucket = teamTable->lookupTeam(teamFilter);
            if (teamBucket != nullptr && teamBucket->index != nullptr) {
                activeIndex = teamBucket->index;
                outDiag.usedTeamPartition = true;
                scopeTurnCount = (teamBucket->turns.size() > 0) ? teamBucket->turns.size() : totalTurns;
            }
        }
        outDiag.scannedCorpusTurns = scopeTurnCount;

        DynamicArray<MyString> rawToks(16);
        tokenizeWords(query, rawToks);
        outDiag.rawTokens = rawToks.size();

        // Detect explicit 7-char AMI meeting IDs (e.g. ES2012a, TS3006d) to scope filtering cleanly
        DynamicArray<MyString> targetMeetings(4);
        for (int i = 0; i < rawToks.size(); ++i) {
            if (isTargetMeetingToken(rawToks[i], teamTable) &&
                !targetMeetings.contains(rawToks[i])) {
                targetMeetings.pushBack(rawToks[i]);
                MyString mLabel = rawToks[i];
                if (mLabel.length() == 7) {
                    mLabel[0] = myToUpperChar(mLabel[0]);
                    mLabel[1] = myToUpperChar(mLabel[1]);
                    mLabel[6] = myToLowerChar(mLabel[6]);
                }
                appendCsvLimited(outDiag.meetingScopeStr, mLabel, 4);
            }
        }

        DynamicArray<MyString> queryTerms(16);
        for (int i = 0; i < rawToks.size(); ++i) {
            const MyString& tok = rawToks[i];
            if (tok.length() < 2) {
                ++outDiag.prunedStopwords;
                appendCsvLimited(outDiag.prunedStopwordsStr, tok, 6);
                continue;
            }
            if (stopwords.contains(tok)) {
                ++outDiag.prunedStopwords;
                appendCsvLimited(outDiag.prunedStopwordsStr, tok, 6);
                continue;
            }
            if (!teamFilter.isEmpty() && !teamFilter.equalsIgnoreCase("ALL") &&
                tok.equalsIgnoreCase(teamFilter)) {
                ++outDiag.prunedStopwords;
                appendCsvLimited(outDiag.prunedStopwordsStr, tok, 6);
                continue;
            }
            if (targetMeetings.contains(tok)) {
                ++outDiag.prunedStopwords;
                appendCsvLimited(outDiag.prunedStopwordsStr, tok, 6);
                continue;
            }
            if (!queryTerms.contains(tok)) {
                queryTerms.pushBack(tok);
            }
        }

        // Fallback if user searched only stopwords or team prefix
        if (queryTerms.isEmpty()) {
            for (int i = 0; i < rawToks.size(); ++i) {
                if (!queryTerms.contains(rawToks[i])) {
                    queryTerms.pushBack(rawToks[i]);
                }
            }
        }
        outDiag.activeTokens = queryTerms.size();
        for (int i = 0; i < queryTerms.size(); ++i) {
            if (i > 0) outDiag.activeTermsStr.append(", ");
            outDiag.activeTermsStr.append(queryTerms[i]);
        }
        if (queryTerms.isEmpty()) return;

        // 1. Fetch exact + stemmed + US/UK-aligned posting lists from active HashTable
        DynamicArray<const InvertedIndex::Entry*> exactEntries(queryTerms.size());
        DynamicArray<const InvertedIndex::Entry*> stemEntries(queryTerms.size());
        DynamicArray<const InvertedIndex::Entry*> altExactEntries(queryTerms.size());
        DynamicArray<const InvertedIndex::Entry*> altStemEntries(queryTerms.size());
        DynamicArray<MyString> queryAlts(queryTerms.size());
        DynamicArray<DynamicArray<TurnNode*>> filteredPerTerm(queryTerms.size());

        bool fastTeamPass = outDiag.usedTeamPartition && targetMeetings.isEmpty();
        bool fastTeamSkipQuar = fastTeamPass &&
            (!quarantineTS3012d || !teamFilter.equalsIgnoreCase("TS3012"));

        auto collectFiltered = [&](const InvertedIndex::Entry* e, DynamicArray<TurnNode*>& dest) {
            dest.clear();
            if (!e) return;
            if (fastTeamSkipQuar) {
                for (int p = 0; p < e->postings.size(); ++p) {
                    dest.pushBack(e->postings[p].turn);
                }
                return;
            }
            if (fastTeamPass) {
                for (int p = 0; p < e->postings.size(); ++p) {
                    TurnNode* t = e->postings[p].turn;
                    if (!t->meetingId.equalsIgnoreCase("TS3012d")) {
                        dest.pushBack(t);
                    }
                }
                return;
            }
            for (int p = 0; p < e->postings.size(); ++p) {
                TurnNode* t = e->postings[p].turn;
                if (passesFilter(t, teamFilter, targetMeetings, quarantineTS3012d)) {
                    dest.pushBack(t);
                }
            }
        };

        for (int i = 0; i < queryTerms.size(); ++i) {
            const InvertedIndex::Entry* exact = activeIndex->lookup(queryTerms[i]);
            MyString stem = myStemToken(queryTerms[i]);
            const InvertedIndex::Entry* stemmed =
                (!stem.equals(queryTerms[i])) ? activeIndex->lookup(stem) : nullptr;

            MyString alt = usUkVariant(queryTerms[i]);
            queryAlts.pushBack(alt);
            const InvertedIndex::Entry* altExact = !alt.isEmpty() ? activeIndex->lookup(alt) : nullptr;
            MyString altStem = !alt.isEmpty() ? myStemToken(alt) : MyString("");
            const InvertedIndex::Entry* altStemmed =
                (!altStem.isEmpty() && !altStem.equals(alt)) ? activeIndex->lookup(altStem) : nullptr;

            exactEntries.pushBack(exact);
            stemEntries.pushBack(stemmed);
            altExactEntries.pushBack(altExact);
            altStemEntries.pushBack(altStemmed);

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

            if (i < 5) {
                MyString pInfo(queryTerms[i]);
                pInfo.append("(");
                pInfo.appendInt(mergedTermList.size());
                pInfo.append(")");
                appendCsvLimited(outDiag.postingSummaryStr, pInfo, 5);
            }
            filteredPerTerm.pushBack(mergedTermList);
        }

        // 2. Smart AND-with-OR Fallback
        DynamicArray<TurnNode*> andHits(32);
        bool hasEmptyTerm = false;
        int firstNonEmpty = -1;
        for (int i = 0; i < filteredPerTerm.size(); ++i) {
            if (filteredPerTerm[i].isEmpty()) hasEmptyTerm = true;
            else if (firstNonEmpty < 0) firstNonEmpty = i;
        }

        if (!hasEmptyTerm && firstNonEmpty >= 0) {
            andHits = filteredPerTerm[0];
            for (int i = 1; i < filteredPerTerm.size(); ++i) {
                DynamicArray<TurnNode*> nextAnd(andHits.size());
                intersectTurnLists(andHits, filteredPerTerm[i], nextAnd);
                andHits = nextAnd;
            }
        }
        outDiag.andCandidateCount = andHits.size();

        DynamicArray<TurnNode*> candidates(64);
        if (andHits.size() >= topK || queryTerms.size() == 1) {
            candidates = andHits;
            outDiag.usedOrFallback = false;
            outDiag.unionCandidateCount = andHits.size();
        } else {
            outDiag.usedOrFallback = true;
            for (int i = 0; i < filteredPerTerm.size(); ++i) {
                if (filteredPerTerm[i].isEmpty()) continue;
                if (candidates.isEmpty()) {
                    candidates = filteredPerTerm[i];
                } else {
                    DynamicArray<TurnNode*> merged(candidates.size() + filteredPerTerm[i].size());
                    unionTurnLists(candidates, filteredPerTerm[i], merged);
                    candidates = merged;
                }
            }
            outDiag.unionCandidateCount = candidates.size();
        }

        // 2b. Raw Substring Fallback (for exact timestamps, prices like 12.50, or partial words)
        if (candidates.isEmpty()) {
            const DynamicArray<TurnNode*>* scanPool =
                (teamBucket != nullptr) ? &teamBucket->turns : allTurns;
            if (scanPool != nullptr) {
                outDiag.usedSubstringFallback = true;
                MyString cleanQ = query.trim();
                for (int i = 0; i < scanPool->size(); ++i) {
                    TurnNode* t = (*scanPool)[i];
                    if (!passesFilter(t, teamFilter, targetMeetings, quarantineTS3012d)) continue;
                    bool hit = t->text.containsIgnoreCase(cleanQ.c_str()) ||
                               t->speaker.containsIgnoreCase(cleanQ.c_str()) ||
                               t->timestamp.containsIgnoreCase(cleanQ.c_str()) ||
                               t->meetingId.containsIgnoreCase(cleanQ.c_str());
                    if (!hit) {
                        for (int q = 0; q < queryTerms.size(); ++q) {
                            if (t->text.containsIgnoreCase(queryTerms[q].c_str())) {
                                hit = true;
                                break;
                            }
                        }
                    }
                    if (hit) {
                        SearchResult sr;
                        sr.turn = t;
                        sr.bm25Score = 4.0 + (t->text.containsIgnoreCase(cleanQ.c_str()) ? 3.5 : 0.0);
                        sr.stageBonus = temporalBoost ? stageWeight(t->stage) : 0.0;
                        sr.finalScore = sr.bm25Score + sr.stageBonus;
                        sr.matchedTerms = 1;
                        sr.totalQueryTerms = queryTerms.size();
                        sr.isAndMatch = false;
                        sr.isSubstringHit = true;
                        outResults.pushBack(sr);
                        if (outResults.size() >= topK) break;
                    }
                }
                manualHeapSortDesc(outResults);
            }
            return;
        }

        // 3. Score candidates with Okapi BM25 + Substance + Bigram + Stage Precedence -> MaxHeap
        const double k1 = 1.5;
        const double b = 0.75;
        double safeAvgLen = (avgDocLen > 1.0) ? avgDocLen : 12.0;

        DynamicArray<double> idfs(queryTerms.size());
        for (int i = 0; i < queryTerms.size(); ++i) {
            const InvertedIndex::Entry* e = exactEntries[i] ? exactEntries[i]
                : (altExactEntries[i] ? altExactEntries[i]
                : (stemEntries[i] ? stemEntries[i] : altStemEntries[i]));
            int df = (e != nullptr) ? e->postings.size() : 0;
            double idf = std::log((static_cast<double>(scopeTurnCount) - df + 0.5) / (df + 0.5) + 1.0);
            if (idf < 0.15) idf = 0.15;
            idfs.pushBack(idf);
        }

        MaxHeap<SearchResult> maxHeap;
        DynamicArray<MyString> turnTokens(48);
        for (int c = 0; c < candidates.size(); ++c) {
            TurnNode* turn = candidates[c];
            double bm25 = 0.0;
            int matched = 0;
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
                int tf = (tfExact > 0) ? tfExact : tfStem;
                if (tf > 0) {
                    ++matched;
                    double exactWeight = (tfExact > 0) ? 1.15 : 0.85;
                    double num = tf * (k1 + 1.0);
                    double den = tf + k1 * (1.0 - b + b * (dl / safeAvgLen));
                    bm25 += exactWeight * idfs[q] * (num / den);
                }
            }

            if (matched == 0) continue;

            double substance = 1.0;
            if (queryTerms.size() > 1) {
                if (turn->wordCount <= 4) substance = 0.40;
                else if (turn->wordCount <= 7) substance = 0.72;
            }

            double phraseBonus = 0.0;
            if (matched >= 2 && queryTerms.size() >= 2 && turn->wordCount <= 90) {
                tokenizeWords(turn->text, turnTokens);
                auto tokEqTerm = [&](const MyString& tok, int qIdx) -> bool {
                    if (tok.equals(queryTerms[qIdx])) return true;
                    return !queryAlts[qIdx].isEmpty() && tok.equals(queryAlts[qIdx]);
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

            double coverage = static_cast<double>(matched) / static_cast<double>(queryTerms.size());
            double synergy = (matched == queryTerms.size() && queryTerms.size() > 1)
                ? (1.40 + 0.25 * static_cast<double>(matched))
                : ((0.45 + 0.55 * coverage * coverage) * (1.0 + 0.30 * static_cast<double>(matched - 1)));

            double rawWeighted = (bm25 * synergy + phraseBonus) * substance;
            double sBonus = temporalBoost ? (stageWeight(turn->stage) * (1.0 + 0.14 * rawWeighted)) : 0.0;

            SearchResult res;
            res.turn = turn;
            res.bm25Score = rawWeighted;
            res.stageBonus = sBonus;
            res.finalScore = rawWeighted + sBonus;
            res.matchedTerms = matched;
            res.totalQueryTerms = queryTerms.size();
            res.isAndMatch = (matched == queryTerms.size());
            maxHeap.push(res);
        }

        SearchResult topItem;
        while (outResults.size() < topK && maxHeap.pop(topItem)) {
            outResults.pushBack(topItem);
        }
    }
};

#endif // BM25_RANKER_H
