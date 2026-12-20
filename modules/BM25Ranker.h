#ifndef BM25_RANKER_H
#define BM25_RANKER_H

#include <cmath>
#include "MyString.h"
#include "DynamicArray.h"
#include "DoublyLinkedList.h"
#include "HashTable.h"
#include "Heap.h"

// ============================================================================
// BM25Ranker.h - Category-Partitioned Inverted Index + Okapi BM25 -> MaxHeap
//                + Extractive Citation Synthesis
// ----------------------------------------------------------------------------
// 1. O(1) CategoryIndexTable lookup when categoryFilter is active.
// 2. StopwordSet pruning + exact & myStemWord() dual-form posting lookup.
// 3. Linear two-pointer sorted AND intersection over posting lists, with OR
//    union fallback when fewer than topK AND candidates exist.
// 4. Okapi BM25 (k1=1.5, b=0.75) + title match boost (+2.2/term) + bigram
//    proximity bonus (+1.5) -> MaxHeap<SearchResult> Top-K.
// 5. Extractive answer synthesis with inline [1] [2] [3] citation markers.
// ============================================================================

struct SearchResult {
    SentenceNode* sentence;
    double bm25Score;
    double titleBonus;
    double finalScore;
    int matchedTerms;
    int totalQueryTerms;
    bool isAndMatch;

    SearchResult()
        : sentence(nullptr),
          bm25Score(0.0),
          titleBonus(0.0),
          finalScore(0.0),
          matchedTerms(0),
          totalQueryTerms(0),
          isAndMatch(false) {}

    bool operator<(const SearchResult& o) const {
        if (finalScore != o.finalScore) return finalScore < o.finalScore;
        return (sentence && o.sentence) ? (sentence->sentenceId < o.sentence->sentenceId) : false;
    }
};

struct Citation {
    int num;
    int docIdx;
    MyString title;
    MyString author;
    MyString source;
    int year;
    MyString category;
    MyString url;
    SentenceNode* sentence;

    Citation()
        : num(0), docIdx(-1), title(""), author(""), source(""),
          year(0), category(""), url(""), sentence(nullptr) {}
};

struct SearchDiagnostics {
    int rawTokens;
    int activeTokens;
    int prunedStopwords;
    int andCandidates;
    int orCandidates;
    int scannedSentences;
    bool usedOrFallback;
    bool usedCategoryPartition;

    SearchDiagnostics()
        : rawTokens(0),
          activeTokens(0),
          prunedStopwords(0),
          andCandidates(0),
          orCandidates(0),
          scannedSentences(0),
          usedOrFallback(false),
          usedCategoryPartition(false) {}
};

struct ExtractiveAnswer {
    bool hasAnswer;
    MyString answerText;
    DynamicArray<Citation> citations;

    ExtractiveAnswer() : hasAnswer(false), answerText(""), citations(4) {}
};

// Lowercase alphanumeric tokenizer (preserves acronyms and hyphenated splits)
inline void tokenizeWords(const MyString& text, DynamicArray<MyString>& outTokens) {
    outTokens.clear();
    MyString curr;
    int len = text.length();
    for (int i = 0; i < len; ++i) {
        char c = text[i];
        if (myIsAlphaNum(c)) {
            curr.pushBack(myToLowerChar(c));
        } else if (c == '-' && curr.length() == 1 && (curr[0] >= 'a' && curr[0] <= 'z') &&
                   i + 1 < len && myIsAlphaNum(text[i + 1])) {
            continue;
        } else if (c == '+' && curr.length() == 1 && (curr[0] >= 'a' && curr[0] <= 'z')) {
            curr.pushBack('p');
            curr.pushBack('l');
            curr.pushBack('u');
            curr.pushBack('s');
            while (i + 1 < len && text[i + 1] == '+') ++i;
            outTokens.pushBack(curr);
            curr.clear();
        } else if (!curr.isEmpty()) {
            outTokens.pushBack(curr);
            curr.clear();
        }
    }
    if (!curr.isEmpty()) outTokens.pushBack(curr);
}

class BM25Ranker {
private:
    static const char* expandAlias(const MyString& tok) {
        if (tok.equals("ai")) return "intelligence";
        if (tok.equals("rag")) return "retrieval";
        if (tok.equals("ml")) return "learning";
        if (tok.equals("encryption") || tok.equals("encrypt")) return "cryptosystem";
        return nullptr;
    }

    static bool passesFilter(const SentenceNode* s, const MyString& categoryFilter, bool useFilter) {
        if (!s) return false;
        if (!useFilter) return true;
        return s->category.equalsIgnoreCase(categoryFilter);
    }

    static void mergePostings(const InvertedIndex::Entry* exactEntry,
                              const InvertedIndex::Entry* stemEntry,
                              const MyString& categoryFilter,
                              bool useFilter,
                              bool skipFilterCheck,
                              DynamicArray<Posting>& outPostings) {
        outPostings.clear();
        int i = 0, j = 0;
        int nA = exactEntry ? exactEntry->postings.size() : 0;
        int nB = (stemEntry && stemEntry != exactEntry) ? stemEntry->postings.size() : 0;

        while (i < nA && j < nB) {
            const Posting& pA = exactEntry->postings[i];
            const Posting& pB = stemEntry->postings[j];
            int idA = pA.sentence->sentenceId;
            int idB = pB.sentence->sentenceId;
            if (idA == idB) {
                if (skipFilterCheck || passesFilter(pA.sentence, categoryFilter, useFilter)) {
                    int tf = (pA.termFreq >= pB.termFreq) ? pA.termFreq : pB.termFreq;
                    outPostings.pushBack(Posting(pA.sentence, tf));
                }
                ++i;
                ++j;
            } else if (idA < idB) {
                if (skipFilterCheck || passesFilter(pA.sentence, categoryFilter, useFilter)) {
                    outPostings.pushBack(pA);
                }
                ++i;
            } else {
                if (skipFilterCheck || passesFilter(pB.sentence, categoryFilter, useFilter)) {
                    outPostings.pushBack(pB);
                }
                ++j;
            }
        }
        while (i < nA) {
            const Posting& pA = exactEntry->postings[i++];
            if (skipFilterCheck || passesFilter(pA.sentence, categoryFilter, useFilter)) {
                outPostings.pushBack(pA);
            }
        }
        while (j < nB) {
            const Posting& pB = stemEntry->postings[j++];
            if (skipFilterCheck || passesFilter(pB.sentence, categoryFilter, useFilter)) {
                outPostings.pushBack(pB);
            }
        }
    }

    static void intersectSentenceLists(const DynamicArray<SentenceNode*>& a,
                                       const DynamicArray<SentenceNode*>& b,
                                       DynamicArray<SentenceNode*>& out) {
        out.clear();
        int i = 0, j = 0;
        while (i < a.size() && j < b.size()) {
            int idA = a[i]->sentenceId, idB = b[j]->sentenceId;
            if (idA == idB) { out.pushBack(a[i]); ++i; ++j; }
            else if (idA < idB) ++i;
            else ++j;
        }
    }

    static void unionSentenceLists(const DynamicArray<SentenceNode*>& a,
                                   const DynamicArray<SentenceNode*>& b,
                                   DynamicArray<SentenceNode*>& out) {
        out.clear();
        int i = 0, j = 0;
        while (i < a.size() && j < b.size()) {
            int idA = a[i]->sentenceId, idB = b[j]->sentenceId;
            if (idA == idB) { out.pushBack(a[i]); ++i; ++j; }
            else if (idA < idB) out.pushBack(a[i++]);
            else out.pushBack(b[j++]);
        }
        while (i < a.size()) out.pushBack(a[i++]);
        while (j < b.size()) out.pushBack(b[j++]);
    }

    static int findPostingTF(const DynamicArray<Posting>& postings, int sentenceId) {
        int lo = 0, hi = postings.size() - 1;
        while (lo <= hi) {
            int mid = lo + (hi - lo) / 2;
            int midId = postings[mid].sentence->sentenceId;
            if (midId == sentenceId) return postings[mid].termFreq;
            if (midId < sentenceId) lo = mid + 1;
            else hi = mid - 1;
        }
        return 0;
    }

    static MyString formatCitedSentence(const MyString& rawText, int citationNum) {
        MyString t = rawText.trim();
        if (t.isEmpty()) return t;
        char last = t[t.length() - 1];
        MyString marker(" [");
        marker.appendInt(citationNum);
        marker.append("]");
        if (last == '.' || last == '!' || last == '?') {
            MyString body = t.substr(0, t.length() - 1);
            body.append(marker);
            body.pushBack(last);
            return body;
        }
        t.append(marker);
        t.pushBack('.');
        return t;
    }

public:
    static void search(const MyString& query, const MyString& categoryFilter, int topK,
                       const InvertedIndex& globalIndex, const StopwordSet& stopwords,
                       int totalSentences, double avgDocLen,
                       DynamicArray<SearchResult>& outResults,
                       SearchDiagnostics& outDiag,
                       const CategoryIndexTable* categoryTable = nullptr) {
        outResults.clear();
        outDiag = SearchDiagnostics();
        if (totalSentences <= 0 || topK <= 0) return;

        // 1. O(1) CategoryIndexTable partition lookup when categoryFilter is active
        bool useFilter = !categoryFilter.isEmpty() && !categoryFilter.equalsIgnoreCase("ALL");
        const InvertedIndex* activeIndex = &globalIndex;
        int corpusN = totalSentences;
        if (useFilter && categoryTable != nullptr) {
            const CategoryIndexTable::CategoryBucket* bucket = categoryTable->lookupCategory(categoryFilter);
            if (bucket != nullptr && bucket->index != nullptr) {
                activeIndex = bucket->index;
                outDiag.usedCategoryPartition = true;
                if (bucket->sentences.size() > 0) corpusN = bucket->sentences.size();
            }
        }
        outDiag.scannedSentences = corpusN;

        // 2. Tokenize query and prune stopwords
        DynamicArray<MyString> rawToks(16), queryTerms(16), queryStems(16);
        tokenizeWords(query, rawToks);
        outDiag.rawTokens = rawToks.size();
        int userTokenCount = 0;
        for (int i = 0; i < rawToks.size(); ++i) {
            const MyString& tok = rawToks[i];
            if (tok.length() < 2 || stopwords.contains(tok)) {
                ++outDiag.prunedStopwords;
                continue;
            }
            if (!queryTerms.contains(tok)) {
                queryTerms.pushBack(tok);
                queryStems.pushBack(myStemWord(tok));
                ++userTokenCount;
            }
            const char* aliasStr = expandAlias(tok);
            if (aliasStr) {
                MyString alias(aliasStr);
                if (!queryTerms.contains(alias)) {
                    queryTerms.pushBack(alias);
                    queryStems.pushBack(myStemWord(alias));
                }
            }
        }
        outDiag.activeTokens = queryTerms.size();
        if (queryTerms.isEmpty()) return;

        // 3. Collect merged exact + stemmed posting lists for each query term
        int qCount = queryTerms.size();
        DynamicArray<DynamicArray<Posting>> termPostings(qCount);
        DynamicArray<DynamicArray<SentenceNode*>> termLists(qCount);
        bool skipFilterCheck = outDiag.usedCategoryPartition;
        bool allHaveHits = true;

        for (int q = 0; q < qCount; ++q) {
            const InvertedIndex::Entry* exactEntry = activeIndex->lookup(queryTerms[q]);
            const InvertedIndex::Entry* stemEntry =
                queryStems[q].equals(queryTerms[q]) ? nullptr : activeIndex->lookup(queryStems[q]);

            DynamicArray<Posting> merged(16);
            mergePostings(exactEntry, stemEntry, categoryFilter, useFilter, skipFilterCheck, merged);

            DynamicArray<SentenceNode*> list(merged.size() + 4);
            for (int p = 0; p < merged.size(); ++p) {
                list.pushBack(merged[p].sentence);
            }
            if (list.isEmpty()) allHaveHits = false;
            termPostings.pushBack(merged);
            termLists.pushBack(list);
        }

        // 4. Two-pointer AND intersection with OR union fallback when andHits < topK
        DynamicArray<SentenceNode*> andHits(16), orHits(32), tmp(32);
        if (allHaveHits) {
            andHits = termLists[0];
            for (int q = 1; q < qCount && !andHits.isEmpty(); ++q) {
                intersectSentenceLists(andHits, termLists[q], tmp);
                andHits = tmp;
            }
        }
        outDiag.andCandidates = andHits.size();

        const DynamicArray<SentenceNode*>* candidates = &andHits;
        if (andHits.size() < topK) {
            outDiag.usedOrFallback = true;
            for (int q = 0; q < qCount; ++q) {
                if (termLists[q].isEmpty()) continue;
                if (orHits.isEmpty()) orHits = termLists[q];
                else { unionSentenceLists(orHits, termLists[q], tmp); orHits = tmp; }
            }
            outDiag.orCandidates = orHits.size();
            candidates = &orHits;
        }
        if (candidates->isEmpty()) return;

        // 5. Okapi BM25 (k1=1.5, b=0.75) + title boost (+2.2/term) + bigram proximity (+1.5)
        const double k1 = 1.5, b = 0.75;
        const double safeAvgLen = (avgDocLen > 1.0) ? avgDocLen : 16.0;
        MaxHeap<SearchResult> heap;

        for (int i = 0; i < candidates->size(); ++i) {
            SentenceNode* s = (*candidates)[i];
            if (!s) continue;
            double dl = (s->wordCount > 0) ? static_cast<double>(s->wordCount) : 1.0;
            double bm25 = 0.0;
            double titleBonus = 0.0;
            int matched = 0;
            DynamicArray<MyString> titleToks(8);
            tokenizeWords(s->docTitle, titleToks);

            for (int q = 0; q < qCount; ++q) {
                bool inTitle = s->docTitle.containsIgnoreCase(queryTerms[q].c_str()) ||
                               (!queryStems[q].equals(queryTerms[q]) &&
                                s->docTitle.containsIgnoreCase(queryStems[q].c_str()));
                if (!inTitle) {
                    for (int t = 0; t < titleToks.size(); ++t) {
                        if (titleToks[t].equals(queryTerms[q]) ||
                            myStemWord(titleToks[t]).equals(queryStems[q])) {
                            inTitle = true;
                            break;
                        }
                    }
                }
                if (inTitle) {
                    titleBonus += 2.2;
                }
                const DynamicArray<Posting>& posts = termPostings[q];
                int tf = findPostingTF(posts, s->sentenceId);
                if (tf <= 0) continue;
                ++matched;
                double df = static_cast<double>(posts.size());
                double denomN = static_cast<double>(corpusN);
                if (df > denomN) df = denomN;
                double idf = std::log((denomN - df + 0.5) / (df + 0.5) + 1.0);
                double denom = static_cast<double>(tf) + k1 * (1.0 - b + b * (dl / safeAvgLen));
                bm25 += idf * ((static_cast<double>(tf) * (k1 + 1.0)) / denom);
            }
            if (matched == 0) continue;

            double bigramBonus = 0.0;
            if (qCount >= 2 && matched >= 2) {
                for (int q = 0; q + 1 < qCount; ++q) {
                    MyString pair = queryTerms[q] + " " + queryTerms[q + 1];
                    if (s->text.containsIgnoreCase(pair.c_str())) {
                        bigramBonus += 1.5;
                    }
                }
            }

            SearchResult res;
            res.sentence = s;
            res.bm25Score = bm25;
            res.titleBonus = titleBonus;
            res.finalScore = bm25 + titleBonus + bigramBonus;
            res.matchedTerms = matched;
            res.totalQueryTerms = qCount;
            res.isAndMatch = (matched == qCount);
            heap.push(res);
        }

        SearchResult topItem;
        while (outResults.size() < topK && heap.pop(topItem)) {
            outResults.pushBack(topItem);
        }

        // Out-of-scope grounding guard: reject weak 1-term accidental OR matches on multi-term user queries
        if (userTokenCount >= 2 && qCount >= 2 && outDiag.andCandidates == 0 && !outResults.isEmpty()) {
            bool anyStrong = false;
            for (int i = 0; i < outResults.size(); ++i) {
                if (outResults[i].matchedTerms >= 2 || outResults[i].titleBonus > 0.0) {
                    anyStrong = true;
                    break;
                }
            }
            if (!anyStrong && outResults[0].finalScore < 5.5 && outResults[0].sentence != nullptr) {
                int topDoc = outResults[0].sentence->docIdx;
                int docTermHits = 0;
                for (int q = 0; q < qCount; ++q) {
                    const DynamicArray<Posting>& posts = termPostings[q];
                    for (int p = 0; p < posts.size(); ++p) {
                        if (posts[p].sentence && posts[p].sentence->docIdx == topDoc) {
                            ++docTermHits;
                            break;
                        }
                    }
                }
                if (docTermHits >= 2) anyStrong = true;
            }
            if (!anyStrong && outResults[0].finalScore < 5.5) {
                outResults.clear();
            }
        }
    }

    // Builds a concise extractive answer with inline [1] [2] [3] citations.
    static void buildExtractiveAnswer(const MyString& query,
                                      const DynamicArray<SearchResult>& results,
                                      const DoublyLinkedList& sentences,
                                      ExtractiveAnswer& outAnswer) {
        outAnswer.hasAnswer = false;
        outAnswer.answerText.clear();
        outAnswer.citations.clear();

        if (results.isEmpty()) {
            outAnswer.answerText =
                "No matching sources found in the knowledge base. Try different keywords or switch Category to All.";
            return;
        }

        const int maxSentences = 3;
        DynamicArray<SentenceNode*> chosen(maxSentences);
        DynamicArray<int> chosenCiteNum(maxSentences);
        DynamicArray<int> docToCiteNumDoc(maxSentences);
        DynamicArray<int> docToCiteNumVal(maxSentences);

        auto getOrAddCitation = [&](SentenceNode* s) -> int {
            for (int k = 0; k < docToCiteNumDoc.size(); ++k) {
                if (docToCiteNumDoc[k] == s->docIdx) return docToCiteNumVal[k];
            }
            int cNum = outAnswer.citations.size() + 1;
            Citation c;
            c.num = cNum;
            c.docIdx = s->docIdx;
            c.title = s->docTitle;
            c.author = s->author;
            c.source = s->source;
            c.year = s->year;
            c.category = s->category;
            c.url = s->url;
            c.sentence = s;
            outAnswer.citations.pushBack(c);
            docToCiteNumDoc.pushBack(s->docIdx);
            docToCiteNumVal.pushBack(cNum);
            return cNum;
        };

        auto isAlreadyChosen = [&](SentenceNode* s) -> bool {
            for (int j = 0; j < chosen.size(); ++j) {
                if (chosen[j]->sentenceId == s->sentenceId ||
                    chosen[j]->text.equalsIgnoreCase(s->text)) {
                    return true;
                }
            }
            return false;
        };

        double topScore = results[0].finalScore;
        int topMatched = results[0].matchedTerms;
        SentenceNode* lead = results[0].sentence;
        int topDocIdx = lead ? lead->docIdx : -1;
        bool strongPrimaryDoc = (results[0].titleBonus > 0.0);

        MyString qLower = query.toLower();
        bool isDefQuery = (qLower.find("what is") >= 0 || qLower.find("what are") >= 0 ||
                           qLower.find("explain") >= 0 || qLower.find("define") >= 0);

        // Step 1: On definitional queries with a primary doc owner, lead with the opening definition.
        if (isDefQuery && strongPrimaryDoc && lead != nullptr) {
            SentenceNode* docStart = lead;
            while (docStart->prev != nullptr && docStart->prev->docIdx == topDocIdx) {
                docStart = docStart->prev;
            }
            if (docStart != lead && !docStart->text.trim().isEmpty()) {
                chosen.pushBack(docStart);
                chosenCiteNum.pushBack(getOrAddCitation(docStart));
            }
        }
        if (lead && !lead->text.trim().isEmpty() && !isAlreadyChosen(lead) && chosen.size() < maxSentences) {
            chosen.pushBack(lead);
            chosenCiteNum.pushBack(getOrAddCitation(lead));
        }

        // Step 2: When a primary document directly owns the queried topic (title match)
        // and the query is focused on it (single-term or dominant top doc), include
        // 1-2 cohesive follow-up sentences from that same article via DoublyLinkedList
        // before pulling in secondary sources — just like Perplexity.
        if (strongPrimaryDoc && lead != nullptr) {
            int sameDocTarget = 2;
            // First try other high-scoring hits from the same primary document
            for (int i = 1; i < results.size() && chosen.size() < sameDocTarget; ++i) {
                SentenceNode* s = results[i].sentence;
                if (!s || s->docIdx != topDocIdx || s->text.trim().isEmpty()) continue;
                if (isAlreadyChosen(s)) continue;
                chosen.pushBack(s);
                chosenCiteNum.pushBack(getOrAddCitation(s));
            }
            // If still below target, walk forward via DoublyLinkedList (s->next) for natural flow
            SentenceNode* cur = lead->next;
            while (cur != nullptr && cur->docIdx == topDocIdx && chosen.size() < sameDocTarget) {
                if (!cur->text.trim().isEmpty() && !isAlreadyChosen(cur)) {
                    chosen.pushBack(cur);
                    chosenCiteNum.pushBack(getOrAddCitation(cur));
                }
                cur = cur->next;
            }
        }

        // Step 3: Add genuinely relevant secondary sources (strict threshold so passing
        // mentions like Word2Vec/Backprop don't pollute a focused concept query).
        for (int i = 1; i < results.size() && chosen.size() < maxSentences; ++i) {
            SentenceNode* s = results[i].sentence;
            if (!s || s->text.trim().isEmpty()) continue;
            if (s->docIdx == topDocIdx) continue;
            if (docToCiteNumDoc.contains(s->docIdx)) continue;

            double minRatio = strongPrimaryDoc ? 0.72 : 0.55;
            bool titleRelevant = (results[i].titleBonus > 0.0);
            if (!titleRelevant && results[i].finalScore < topScore * minRatio) continue;
            if (titleRelevant && results[i].finalScore < topScore * 0.35) continue;
            if (topMatched >= 2 && results[i].matchedTerms < 2 && !titleRelevant &&
                results[i].finalScore < topScore * 0.72) {
                continue;
            }
            if (!isAlreadyChosen(s)) {
                chosen.pushBack(s);
                chosenCiteNum.pushBack(getOrAddCitation(s));
            }
        }

        // Step 4: If fewer than 3 sentences chosen, fill from remaining high-scoring hits.
        for (int i = 1; i < results.size() && chosen.size() < maxSentences; ++i) {
            SentenceNode* s = results[i].sentence;
            if (!s || s->text.trim().isEmpty()) continue;
            if (s->docIdx != topDocIdx && results[i].titleBonus <= 0.0 && results[i].finalScore < topScore * 0.70) continue;
            if (!isAlreadyChosen(s)) {
                chosen.pushBack(s);
                chosenCiteNum.pushBack(getOrAddCitation(s));
            }
        }

        if (chosen.isEmpty()) {
            outAnswer.answerText =
                "No matching sources found in the knowledge base. Try different keywords or switch Category to All.";
            return;
        }

        MyString prose;
        for (int i = 0; i < chosen.size(); ++i) {
            SentenceNode* s = chosen[i];
            int cNum = chosenCiteNum[i];

            MyString snippet = s->text.trim();
            if (i == 0 && s->wordCount < 8) {
                DynamicArray<SentenceNode*> win(3);
                sentences.getContextWindow(s, 1, win);
                for (int w = 0; w < win.size(); ++w) {
                    if (win[w] && win[w]->sentenceId > s->sentenceId) {
                        snippet.append(" ");
                        snippet.append(win[w]->text.trim());
                        break;
                    }
                }
            }

            if (i > 0) prose.append(" ");
            prose.append(formatCitedSentence(snippet, cNum));
        }

        outAnswer.hasAnswer = true;
        outAnswer.answerText = prose;
    }
};

#endif // BM25_RANKER_H
