#include "GroundedSynthesizer.h"
#include "../modules/Heap.h"

// ============================================================================
// GroundedSynthesizer.cpp — Pure Local C++ Grounded RAG Synthesizer (Zero LLM)
// ============================================================================

namespace {

struct TurnIdWrapper {
    TurnNode* turn;
    TurnIdWrapper() : turn(nullptr) {}
    explicit TurnIdWrapper(TurnNode* t) : turn(t) {}
    bool operator<(const TurnIdWrapper& o) const {
        if (!turn || !o.turn) return false;
        return turn->turnId < o.turn->turnId;
    }
};

struct CandidateTurn {
    TurnNode* turn;
    double baseScore;
    double answerScore;
    int entityOverlap;
    int decisionScore;
    bool isDirectHit;
    bool isAndMatch;
    bool isNeighborCompletion;

    CandidateTurn()
        : turn(nullptr),
          baseScore(0.0),
          answerScore(0.0),
          entityOverlap(0),
          decisionScore(0),
          isDirectHit(false),
          isAndMatch(false),
          isNeighborCompletion(false) {}

    bool operator<(const CandidateTurn& o) const {
        if (answerScore != o.answerScore) return answerScore < o.answerScore;
        if (!turn || !o.turn) return false;
        return turn->turnId < o.turn->turnId;
    }
};

bool isProtectedShortWord(const MyString& lowerCore, char origFirstChar) {
    if (lowerCore.equals("i")) {
        return origFirstChar == 'I'; // Protect pronoun "I", allow lowercase stutter "i if" -> "if"
    }
    static const char* const kValidShort[] = {
        "a", "an", "as", "at", "be", "by", "do", "go", "he", "if",
        "in", "is", "it", "me", "my", "no", "of", "on", "or", "so", "to",
        "up", "us", "we", "all", "and", "are", "but", "can", "cut", "day",
        "did", "end", "far", "for", "get", "got", "had", "has", "her",
        "his", "how", "its", "let", "low", "man", "may", "men", "new",
        "not", "now", "off", "old", "one", "our", "out", "own", "pay",
        "per", "put", "red", "run", "say", "see", "set", "she", "six",
        "ten", "the", "too", "top", "two", "use", "was", "way", "who",
        "why", "yes", "yet", "you",
        "euro", "cost", "drop", "keep", "kept", "made", "make", "need",
        "only", "plan", "push", "show", "some", "that", "them", "then",
        "they", "this", "very", "want", "well", "were", "what", "when",
        "will", "with", "work"
    };
    const int n = static_cast<int>(sizeof(kValidShort) / sizeof(kValidShort[0]));
    for (int i = 0; i < n; ++i) {
        if (lowerCore.equals(kValidShort[i])) return true;
    }
    return false;
}

bool isProtectedMediumStem(const MyString& lowerCore) {
    static const char* const kMedium[] = {
        "program", "project", "product", "present", "develop", "control",
        "battery", "feature", "speaker", "meeting", "plastic", "special",
        "design", "button", "remote", "market", "budget", "animal", "yellow"
    };
    const int n = static_cast<int>(sizeof(kMedium) / sizeof(kMedium[0]));
    for (int i = 0; i < n; ++i) {
        if (lowerCore.equals(kMedium[i])) return true;
    }
    return false;
}

bool hasSentenceBreakPunct(const MyString& s) {
    for (int i = 0; i < s.length(); ++i) {
        char c = s[i];
        if (c == '.' || c == '?' || c == '!' || c == ';' || c == ':') return true;
    }
    return false;
}

bool endsWithTerminalPunct(const MyString& s) {
    MyString t = s.trim();
    if (t.isEmpty()) return true;
    char c = t[t.length() - 1];
    return c == '.' || c == '?' || c == '!';
}

void splitTokenParts(const MyString& tok, MyString& outLead, MyString& outCore, MyString& outTrail) {
    outLead.clear();
    outCore.clear();
    outTrail.clear();
    int n = tok.length();
    int l = 0;
    while (l < n && !myIsAlphaNum(tok[l])) {
        outLead.pushBack(tok[l]);
        ++l;
    }
    int r = n - 1;
    while (r >= l && !myIsAlphaNum(tok[r])) {
        --r;
    }
    for (int i = l; i <= r; ++i) {
        outCore.pushBack(tok[i]);
    }
    for (int i = r + 1; i < n; ++i) {
        outTrail.pushBack(tok[i]);
    }
}

MyString collapseUnderscoreAcronyms(const MyString& raw) {
    MyString out;
    int n = raw.length();
    int i = 0;
    while (i < n) {
        if (myIsAlpha(raw[i]) && (i == 0 || !myIsAlphaNum(raw[i - 1])) &&
            i + 2 < n && raw[i + 1] == '_' && myIsAlpha(raw[i + 2])) {
            // Check if this is a single-letter underscore acronym run: A_B_...
            int cursor = i;
            MyString acro;
            int letters = 0;
            while (cursor < n && myIsAlpha(raw[cursor])) {
                bool nextIsUnderscore = (cursor + 1 < n && raw[cursor + 1] == '_');
                bool atEndOfAcro = (cursor + 1 >= n || !myIsAlpha(raw[cursor + 1]));
                if (letters == 0) {
                    if (!nextIsUnderscore) break;
                    acro.pushBack(myToUpperChar(raw[cursor]));
                    ++letters;
                    cursor += 2; // skip letter + '_'
                } else if (nextIsUnderscore) {
                    acro.pushBack(myToUpperChar(raw[cursor]));
                    ++letters;
                    cursor += 2;
                } else if (atEndOfAcro) {
                    // Handles trailing letter without final '_' or plural 's' like T_V_s
                    char ch = raw[cursor];
                    if (ch == 's' && letters >= 2 && raw[cursor - 1] == '_') {
                        acro.pushBack('s');
                    } else {
                        acro.pushBack(myToUpperChar(ch));
                        ++letters;
                    }
                    ++cursor;
                    break;
                } else {
                    break;
                }
            }
            if (letters >= 2) {
                // Consume optional plural 's' right after trailing '_' (e.g. T_V_s already handled, or D_V_D_s)
                if (cursor < n && raw[cursor] == 's' &&
                    (cursor + 1 >= n || !myIsAlpha(raw[cursor + 1]))) {
                    acro.pushBack('s');
                    ++cursor;
                }
                out.append(acro);
                i = cursor;
                continue;
            }
        }
        out.pushBack(raw[i]);
        ++i;
    }
    return out;
}

MyString clipCleanSentence(const MyString& cleaned, int maxLen) {
    MyString t = cleaned.trim();
    if (t.length() <= maxLen) return t;
    int cut = maxLen - 3;
    while (cut > maxLen / 2 && !myIsSpace(t[cut])) --cut;
    if (cut <= maxLen / 2) cut = maxLen - 3;
    MyString sub = t.substr(0, cut).trim();
    while (!sub.isEmpty() && (sub[sub.length() - 1] == ',' || sub[sub.length() - 1] == ';')) {
        sub.popBack();
    }
    sub.append("...");
    return sub;
}

MyString formatRoleParen(const TurnNode* t) {
    if (!t) return MyString("");
    MyString out;
    out.append(t->meetingId);
    out.append(" (");
    out.append(t->timestamp);
    out.append(", ");
    out.append(t->speaker);
    out.append(" - ");
    out.append(t->speakerRole);
    out.append(")");
    return out;
}

bool isDecisionFramingOrEntity(const MyString& stem) {
    static const char* const kMarkers[] = {
        "decid", "agre", "instead", "chang", "drop", "replac", "switch",
        "cut", "keep", "kept", "propos", "conced", "settl", "becaus",
        "euro", "cost", "budget", "pric", "expens", "cheap", "simpl",
        "final", "sacrific", "compromis", "chosen", "choos", "favor", "favour"
    };
    const int n = static_cast<int>(sizeof(kMarkers) / sizeof(kMarkers[0]));
    for (int i = 0; i < n; ++i) {
        if (stem.equals(kMarkers[i])) return true;
    }
    return false;
}

int scoreDecisionMarkers(const TurnNode* t) {
    if (!t || t->wordCount < 3) return 0;
    DynamicArray<MyString> toks(32);
    tokenizeWords(t->text, toks);
    int score = 0;
    for (int i = 0; i < toks.size(); ++i) {
        MyString st = myStemToken(toks[i]);
        if (isDecisionFramingOrEntity(toks[i]) || isDecisionFramingOrEntity(st)) {
            score += 1;
        }
    }
    if (t->text.containsIgnoreCase("going for") ||
        t->text.containsIgnoreCase("go for") ||
        t->text.containsIgnoreCase("have to") ||
        t->text.containsIgnoreCase("rather than")) {
        score += 2;
    }
    return score;
}

void buildQueryCoreStems(const MyString& query,
                         const StopwordSet* stopwords,
                         DynamicArray<MyString>& outStems) {
    outStems.clear();
    DynamicArray<MyString> toks(16);
    tokenizeWords(query, toks);
    for (int i = 0; i < toks.size(); ++i) {
        const MyString& tok = toks[i];
        if (tok.length() < 2) continue;
        if (stopwords && stopwords->contains(tok)) continue;
        // Skip AMI team/meeting codes as content overlap tokens
        if ((tok.length() == 6 || tok.length() == 7) &&
            myIsAlpha(tok[0]) && myIsAlpha(tok[1]) &&
            myIsDigit(tok[2]) && myIsDigit(tok[3]) &&
            myIsDigit(tok[4]) && myIsDigit(tok[5])) {
            continue;
        }
        MyString st = myStemToken(tok);
        if (!outStems.contains(st)) outStems.pushBack(st);
        if (!outStems.contains(tok)) outStems.pushBack(tok);
        if (tok.equals("favorite")) {
            MyString uk("favourite");
            if (!outStems.contains(uk)) outStems.pushBack(uk);
        } else if (tok.equals("favourite")) {
            MyString us("favorite");
            if (!outStems.contains(us)) outStems.pushBack(us);
        } else if (tok.equals("color") || tok.equals("colors")) {
            MyString uk("colour");
            if (!outStems.contains(uk)) outStems.pushBack(uk);
        } else if (tok.equals("89")) {
            MyString w1("eighty"), w2("nine");
            if (!outStems.contains(w1)) outStems.pushBack(w1);
            if (!outStems.contains(w2)) outStems.pushBack(w2);
        }
    }
}

int countEntityOverlap(const TurnNode* t, const DynamicArray<MyString>& queryStems) {
    if (!t || queryStems.isEmpty()) return 0;
    DynamicArray<MyString> toks(48);
    tokenizeWords(t->text, toks);
    DynamicArray<MyString> matched(8);
    for (int i = 0; i < toks.size(); ++i) {
        MyString st = myStemToken(toks[i]);
        for (int q = 0; q < queryStems.size(); ++q) {
            if (toks[i].equals(queryStems[q]) || st.equals(queryStems[q])) {
                if (!matched.contains(queryStems[q])) {
                    matched.pushBack(queryStems[q]);
                }
            }
        }
    }
    return matched.size();
}

double stagePrecedenceBonus(char stage) {
    switch (myToLowerChar(stage)) {
        case 'd': return 1.50;
        case 'c': return 0.85;
        case 'b': return 0.35;
        default:  return 0.10;
    }
}

bool containsAnyToken(const DynamicArray<MyString>& toks, const char* const* list,
                      int count, MyString& outMatched) {
    for (int i = 0; i < toks.size(); ++i) {
        for (int j = 0; j < count; ++j) {
            if (toks[i].equals(list[j])) {
                outMatched = MyString(list[j]);
                return true;
            }
        }
    }
    return false;
}

MyString stripForSpeech(const MyString& s) {
    MyString out;
    bool prevSpace = false;
    for (int i = 0; i < s.length(); ++i) {
        unsigned char uc = static_cast<unsigned char>(s[i]);
        if (uc < 32 || uc > 126) {
            if (!prevSpace) { out.pushBack(' '); prevSpace = true; }
            continue;
        }
        char c = static_cast<char>(uc);
        if (c == '-' && i + 1 < s.length() && s[i + 1] == '>') {
            if (!prevSpace) out.pushBack(' ');
            out.append("to ");
            prevSpace = true;
            ++i;
            continue;
        }
        if (c == '|' || c == '[' || c == ']') {
            if (!prevSpace) { out.pushBack(' '); prevSpace = true; }
            continue;
        }
        if (myIsSpace(c)) {
            if (!prevSpace) { out.pushBack(' '); prevSpace = true; }
        } else {
            out.pushBack(c);
            prevSpace = false;
        }
    }
    return out.trim();
}

} // namespace

MyString GroundedSynthesizer::cleanAsrDisfluencies(const MyString& raw) {
    if (raw.isEmpty()) return MyString("");

    MyString acroFixed = collapseUnderscoreAcronyms(raw);

    // Split by whitespace
    DynamicArray<MyString> toks(48);
    MyString curr;
    for (int i = 0; i < acroFixed.length(); ++i) {
        char c = acroFixed[i];
        if (myIsSpace(c)) {
            if (!curr.isEmpty()) {
                toks.pushBack(curr);
                curr.clear();
            }
        } else {
            curr.pushBack(c);
        }
    }
    if (!curr.isEmpty()) toks.pushBack(curr);
    if (toks.isEmpty()) return MyString("");

    DynamicArray<bool> keep(toks.size());
    for (int i = 0; i < toks.size(); ++i) keep.pushBack(true);

    MyString lead1, core1, trail1;
    MyString lead2, core2, trail2;

    for (int i = 0; i + 1 < toks.size(); ++i) {
        splitTokenParts(toks[i], lead1, core1, trail1);
        splitTokenParts(toks[i + 1], lead2, core2, trail2);

        if (core1.isEmpty() || core2.isEmpty()) continue;
        if (!lead1.isEmpty() || hasSentenceBreakPunct(trail1)) continue;

        MyString lc1 = core1.toLower();
        MyString lc2 = core2.toLower();

        bool drop = false;
        if (lc1.equals(lc2) && trail1.isEmpty()) {
            // Exact adjacent repetition ("the the" -> "the")
            drop = true;
        } else if (trail1.isEmpty() && lead2.isEmpty() &&
                   lc1.length() < lc2.length() && lc2.startsWith(lc1.c_str())) {
            if (lc1.length() <= 6) {
                if (!isProtectedShortWord(lc1, core1[0])) {
                    drop = true;
                }
            } else if (lc1.length() <= 10 && (lc2.length() - lc1.length() >= 3)) {
                if (!isProtectedMediumStem(lc1)) {
                    drop = true;
                }
            }
        }

        if (drop) {
            keep[i] = false;
            // Preserve sentence-initial capitalization if token[i] was capitalized
            if (myIsAlpha(core1[0]) && core1[0] >= 'A' && core1[0] <= 'Z') {
                for (int k = 0; k < toks[i + 1].length(); ++k) {
                    if (myIsAlpha(toks[i + 1][k])) {
                        toks[i + 1][k] = myToUpperChar(toks[i + 1][k]);
                        break;
                    }
                }
            }
        }
    }

    MyString out;
    for (int i = 0; i < toks.size(); ++i) {
        if (!keep[i]) continue;
        if (!out.isEmpty()) out.pushBack(' ');
        out.append(toks[i]);
    }
    return out.trim();
}

MyString GroundedSynthesizer::formatCitation(const TurnNode* turn) {
    if (!turn) return MyString("");
    MyString c;
    c.append(turn->meetingId);
    c.append(" | ");
    c.append(turn->timestamp);
    c.append(" | ");
    c.append(turn->speaker);
    c.append(" (");
    c.append(turn->speakerRole);
    c.append(")");
    return c;
}

MyString GroundedSynthesizer::formatForSpeech(const GroundedAnswer& ans) {
    MyString raw;
    if (!ans.hasSufficientEvidence) {
        raw.append(ans.headlineSummary);
        if (!ans.insufficientNotice.isEmpty()) {
            raw.pushBack(' ');
            raw.append(ans.insufficientNotice);
        }
        return stripForSpeech(raw);
    }

    raw.append(ans.headlineSummary);
    if (!ans.decisionProgression.isEmpty()) {
        raw.append(" Decision progression: ");
        raw.append(ans.decisionProgression);
    }
    if (!ans.dialogueCues.isEmpty()) {
        raw.append(" Dialogue cues: ");
        raw.append(ans.dialogueCues);
    }
    return stripForSpeech(raw);
}

GroundedAnswer GroundedSynthesizer::synthesize(const MyString& query,
                                               const MyString& teamFilter,
                                               const DynamicArray<SearchResult>& topHits,
                                               const SearchDiagnostics& diag,
                                               const DoublyLinkedList& turns,
                                               const StopwordSet* stopwords) {
    GroundedAnswer ans;

    // 1. Strict Insufficient-Evidence Gate (never fabricate)
    if (!diag.hasSufficientEvidence || topHits.isEmpty()) {
        ans.hasSufficientEvidence = false;
        ans.headlineSummary = MyString("Insufficient evidence in the 27-transcript AMI corpus to answer this query.");

        MyString notice("Scope checked: ");
        if (diag.unknownScopeCode && !diag.unknownScopeStr.isEmpty()) {
            notice.append("Unknown code ");
            notice.append(diag.unknownScopeStr);
        } else if (!teamFilter.isEmpty() && !teamFilter.equalsIgnoreCase("ALL")) {
            notice.append(teamFilter);
        } else {
            notice.append("ALL 27 meetings");
        }
        notice.append(" (");
        notice.appendInt(diag.scannedCorpusTurns);
        notice.append(" turns scanned). ");
        if (!diag.groundingReason.isEmpty()) {
            notice.append(diag.groundingReason);
        }
        if (!diag.missingTermsStr.isEmpty()) {
            notice.append(" Missing core term(s) in scoped corpus: ");
            notice.append(diag.missingTermsStr);
            notice.pushBack('.');
        }
        if (!diag.matchedTermsStr.isEmpty()) {
            notice.append(" Matched term(s) only: ");
            notice.append(diag.matchedTermsStr);
            notice.pushBack('.');
        }
        ans.insufficientNotice = notice.trim();
        ans.decisionProgression.clear();
        ans.dialogueCues.clear();
        return ans;
    }

    ans.hasSufficientEvidence = true;

    // 2. Build query stems & gather topHits[0..9] + [t-1, t, t+1] DoublyLinkedList neighbors
    DynamicArray<MyString> queryStems(16);
    buildQueryCoreStems(query, stopwords, queryStems);

    DynamicArray<CandidateTurn> pool(40);
    DynamicArray<int> seenTurnIds(40);
    DynamicArray<TurnNode*> win(4);

    int hitLimit = (topHits.size() < 10) ? topHits.size() : 10;
    for (int i = 0; i < hitLimit; ++i) {
        TurnNode* hit = topHits[i].turn;
        if (!hit) continue;

        turns.getContextWindow(hit, 1, win);
        for (int w = 0; w < win.size(); ++w) {
            TurnNode* ct = win[w];
            if (!ct) continue;
            bool isDirect = (ct == hit);
            double contribBase = isDirect ? topHits[i].finalScore : (topHits[i].finalScore * 0.68);
            bool completesPrev = (!isDirect && ct->turnId == hit->turnId + 1 && !endsWithTerminalPunct(hit->text));
            bool answersQuestion = (!isDirect && ct->turnId == hit->turnId + 1 && hit->text.containsIgnoreCase("?"));

            int existing = -1;
            for (int k = 0; k < seenTurnIds.size(); ++k) {
                if (seenTurnIds[k] == ct->turnId) {
                    existing = k;
                    break;
                }
            }

            if (existing < 0) {
                CandidateTurn cand;
                cand.turn = ct;
                cand.baseScore = contribBase;
                cand.isDirectHit = isDirect;
                cand.isAndMatch = isDirect ? topHits[i].isAndMatch : false;
                cand.isNeighborCompletion = (completesPrev || answersQuestion);
                cand.entityOverlap = countEntityOverlap(ct, queryStems);
                cand.decisionScore = scoreDecisionMarkers(ct);

                double decPart = static_cast<double>(cand.decisionScore < 4 ? cand.decisionScore : 4) * 0.75;
                double compBonus = cand.isNeighborCompletion ? 1.85 : 0.0;
                double shortPen = (ct->wordCount < 5 && !cand.isNeighborCompletion) ? -2.0 : 0.0;
                cand.answerScore = cand.baseScore
                                 + 1.35 * static_cast<double>(cand.entityOverlap)
                                 + decPart
                                 + stagePrecedenceBonus(ct->stage)
                                 + compBonus
                                 + shortPen;

                seenTurnIds.pushBack(ct->turnId);
                pool.pushBack(cand);
            } else {
                if (isDirect) {
                    pool[existing].isDirectHit = true;
                    if (topHits[i].isAndMatch) pool[existing].isAndMatch = true;
                }
                if (contribBase > pool[existing].baseScore) {
                    pool[existing].baseScore = contribBase;
                }
                if (completesPrev || answersQuestion) {
                    pool[existing].isNeighborCompletion = true;
                }
                double decPart = static_cast<double>(pool[existing].decisionScore < 4 ? pool[existing].decisionScore : 4) * 0.75;
                double compBonus = pool[existing].isNeighborCompletion ? 1.85 : 0.0;
                double shortPen = (ct->wordCount < 5 && !pool[existing].isNeighborCompletion) ? -2.0 : 0.0;
                pool[existing].answerScore = pool[existing].baseScore
                                           + 1.35 * static_cast<double>(pool[existing].entityOverlap)
                                           + decPart
                                           + stagePrecedenceBonus(ct->stage)
                                           + compBonus
                                           + shortPen;
            }
        }
    }

    manualHeapSortDesc(pool);

    // 3. Populate Citations (up to 5 top distinct answer-bearing evidence snippets)
    DynamicArray<int> citedTurnIds(8);
    auto addCitation = [&](const CandidateTurn& ct) {
        if (!ct.turn || citedTurnIds.contains(ct.turn->turnId)) return;
        EvidenceSnippet snip;
        snip.turn = ct.turn;
        snip.score = ct.baseScore;
        snip.isAndMatch = ct.isAndMatch;
        snip.cleanText = cleanAsrDisfluencies(ct.turn->text);
        snip.citation = formatCitation(ct.turn);
        ans.citations.pushBack(snip);
        citedTurnIds.pushBack(ct.turn->turnId);
    };

    // Always include top BM25 hit first if present in pool
    for (int i = 0; i < pool.size(); ++i) {
        if (pool[i].turn == topHits[0].turn) {
            addCitation(pool[i]);
            break;
        }
    }
    for (int i = 0; i < pool.size() && ans.citations.size() < 5; ++i) {
        addCitation(pool[i]);
    }

    // 4. Synthesize 2-4 crisp grounded sentences in headlineSummary
    DynamicArray<CandidateTurn> selected(4);
    DynamicArray<int> selectedIds(4);
    if (!pool.isEmpty()) {
        // Primary anchor: top answer-bearing candidate (tie-broken toward direct top hit)
        int bestIdx = 0;
        if (pool[0].turn != topHits[0].turn && pool[0].answerScore < topHits[0].finalScore + 1.2) {
            for (int i = 0; i < pool.size(); ++i) {
                if (pool[i].turn == topHits[0].turn) {
                    bestIdx = i;
                    break;
                }
            }
        }
        selected.pushBack(pool[bestIdx]);
        selectedIds.pushBack(pool[bestIdx].turn->turnId);

        // If the primary turn ends mid-clause or is followed directly by a high-value [t+1] reply, pair it
        TurnNode* primary = pool[bestIdx].turn;
        if (primary && primary->next && primary->next->meetingId.equals(primary->meetingId)) {
            for (int i = 0; i < pool.size(); ++i) {
                if (pool[i].turn == primary->next &&
                    (!endsWithTerminalPunct(primary->text) || pool[i].entityOverlap > 0 || pool[i].isNeighborCompletion)) {
                    selected.pushBack(pool[i]);
                    selectedIds.pushBack(pool[i].turn->turnId);
                    break;
                }
            }
        }

        // Add up to 2 more distinct turns prioritizing unseen stages (especially 'd' or 'c') & speakers
        for (int pass = 0; pass < 2 && selected.size() < 4; ++pass) {
            int pick = -1;
            for (int i = 0; i < pool.size(); ++i) {
                TurnNode* t = pool[i].turn;
                if (!t || selectedIds.contains(t->turnId)) continue;
                if (t->wordCount < 5 && !pool[i].isNeighborCompletion) continue;
                if (pool[i].entityOverlap == 0 && !pool[i].isDirectHit) continue;

                bool newStageOrSpeaker = true;
                for (int s = 0; s < selected.size(); ++s) {
                    if (selected[s].turn->stage == t->stage &&
                        selected[s].turn->speaker.equals(t->speaker)) {
                        newStageOrSpeaker = false;
                        break;
                    }
                }
                if (pass == 0 && !newStageOrSpeaker) continue;
                pick = i;
                break;
            }
            if (pick >= 0) {
                selected.pushBack(pool[pick]);
                selectedIds.pushBack(pool[pick].turn->turnId);
            }
        }
    }

    MyString headline;
    for (int i = 0; i < selected.size(); ++i) {
        TurnNode* t = selected[i].turn;
        if (!t) continue;
        if (i > 0) headline.pushBack(' ');

        MyString clean = clipCleanSentence(cleanAsrDisfluencies(t->text), (i == 0) ? 185 : 155);
        if (i == 0) {
            headline.append("In ");
            headline.append(formatRoleParen(t));
            headline.append(", the discussion states: \"");
            headline.append(clean);
            headline.append("\".");
        } else if (selected[0].turn && t->turnId == selected[0].turn->turnId + 1) {
            headline.append("Immediately following in ");
            headline.append(formatRoleParen(t));
            headline.append(" adds: \"");
            headline.append(clean);
            headline.append("\".");
        } else if (myToLowerChar(t->stage) == 'd') {
            headline.append("In later decision meeting ");
            headline.append(formatRoleParen(t));
            headline.append(" notes: \"");
            headline.append(clean);
            headline.append("\".");
        } else {
            headline.append("Additionally, ");
            headline.append(formatRoleParen(t));
            headline.append(" records: \"");
            headline.append(clean);
            headline.append("\".");
        }
    }
    ans.headlineSummary = headline.trim();

    // 5. Chronological Decision Progression across stages a -> b -> c -> d
    TurnNode* stageBest[4] = { nullptr, nullptr, nullptr, nullptr };
    double stageBestScore[4] = { -1e9, -1e9, -1e9, -1e9 };

    for (int i = 0; i < pool.size(); ++i) {
        TurnNode* t = pool[i].turn;
        if (!t || t->wordCount < 5) continue;
        int stIdx = myToLowerChar(t->stage) - 'a';
        if (stIdx < 0 || stIdx > 3) continue;
        if (pool[i].entityOverlap == 0 && pool[i].decisionScore == 0) continue;

        double sc = pool[i].answerScore + static_cast<double>(pool[i].decisionScore) * 1.4;
        if (sc > stageBestScore[stIdx]) {
            stageBestScore[stIdx] = sc;
            stageBest[stIdx] = t;
        }
    }

    int stagesCount = 0;
    for (int s = 0; s < 4; ++s) {
        if (stageBest[s] != nullptr) ++stagesCount;
    }

    if (stagesCount >= 2) {
        MyString prog;
        int shown = 0;
        for (int s = 0; s < 4; ++s) {
            TurnNode* st = stageBest[s];
            if (!st) continue;
            if (shown > 0) prog.append(" -> ");
            prog.append(formatRoleParen(st));
            prog.append(": \"");
            prog.append(clipCleanSentence(cleanAsrDisfluencies(st->text), 110));
            prog.append("\"");
            ++shown;
        }
        ans.decisionProgression = prog;
    } else {
        ans.decisionProgression.clear();
    }

    // 6. Dialogue Cues scanned strictly from chronological [t-1, t, t+1] turns (empty if none)
    DynamicArray<TurnIdWrapper> bridged(pool.size() + 4);
    for (int i = 0; i < pool.size(); ++i) {
        if (pool[i].turn) bridged.pushBack(TurnIdWrapper(pool[i].turn));
    }
    manualHeapSortAsc(bridged);

    static const char* const kUrgencyWords[] = {
        "problem", "problems", "cost", "costs", "drop", "dropped",
        "budget", "expensive", "cheap", "euro", "euros", "cut", "price", "limit"
    };
    static const char* const kPushbackWords[] = {
        "no", "but", "instead", "however", "rather", "conflict", "disagree"
    };
    static const char* const kHedgeWords[] = {
        "maybe", "guess", "probably", "suppose", "might", "unsure"
    };
    static const char* const kAgreeWords[] = {
        "definitely", "agree", "agreed", "great", "like", "love",
        "cool", "good", "yes", "favorite", "favourite", "perfect", "funny"
    };

    MyString urgencyCue, urgencyWhere;
    MyString pushCue, pushWhere;
    MyString hedgeCue, hedgeWhere;
    MyString agreeCue, agreeWhere;

    DynamicArray<MyString> toks(48);
    for (int i = 0; i < bridged.size(); ++i) {
        TurnNode* t = bridged[i].turn;
        if (!t) continue;
        tokenizeWords(t->text, toks);

        MyString matched;
        if (urgencyCue.isEmpty() && containsAnyToken(toks, kUrgencyWords, 14, matched)) {
            urgencyCue = matched;
            urgencyWhere = formatRoleParen(t);
        }
        if (pushCue.isEmpty()) {
            if (containsAnyToken(toks, kPushbackWords, 7, matched)) pushCue = matched;
            else if (t->text.containsIgnoreCase("don't")) pushCue = MyString("don't");
            else if (t->text.containsIgnoreCase("can't")) pushCue = MyString("can't");
            else if (t->text.containsIgnoreCase("won't")) pushCue = MyString("won't");
            if (!pushCue.isEmpty()) pushWhere = formatRoleParen(t);
        }
        if (hedgeCue.isEmpty()) {
            if (t->text.containsIgnoreCase("not sure")) hedgeCue = MyString("not sure");
            else if (t->text.containsIgnoreCase("sort of")) hedgeCue = MyString("sort of");
            else if (t->text.containsIgnoreCase("kind of")) hedgeCue = MyString("kind of");
            else if (containsAnyToken(toks, kHedgeWords, 6, matched)) hedgeCue = matched;
            if (!hedgeCue.isEmpty()) hedgeWhere = formatRoleParen(t);
        }
        if (agreeCue.isEmpty() && containsAnyToken(toks, kAgreeWords, 13, matched)) {
            agreeCue = matched;
            agreeWhere = formatRoleParen(t);
        }
    }

    MyString cues;
    int cueCount = 0;
    auto appendCue = [&](const char* label, const MyString& word, const MyString& where) {
        if (word.isEmpty()) return;
        if (cueCount > 0) cues.append("; ");
        cues.append(label);
        cues.append(" (\"");
        cues.append(word);
        cues.append("\" in ");
        cues.append(where);
        cues.append(")");
        ++cueCount;
    };
    appendCue("Urgency/cost concern", urgencyCue, urgencyWhere);
    appendCue("Pushback/disagreement", pushCue, pushWhere);
    appendCue("Hedging/uncertainty", hedgeCue, hedgeWhere);
    appendCue("Agreement/enthusiasm", agreeCue, agreeWhere);
    if (cueCount > 0) cues.pushBack('.');
    ans.dialogueCues = cues;

    return ans;
}
