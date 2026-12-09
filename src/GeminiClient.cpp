#include "GeminiClient.h"
#include "SystemUtils.h"
#include "../modules/Heap.h"
#include <fstream>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winhttp.h>

// ============================================================================
// GeminiClient.cpp — Native WinHTTP HTTPS Client & Deterministic Fallback
// ----------------------------------------------------------------------------
// Synthesizes 3-section answers (Summary, Decisions, Tone Cues) from C++
// retrieved hits and [t-1, t, t+1] dialogue context. Uses manual JSON
// escaping/parsing and falls back deterministically offline when disabled.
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

MyString stripQuotes(const MyString& val) {
    MyString t = val.trim();
    if (t.length() >= 2) {
        if ((t[0] == '"' && t[t.length() - 1] == '"') ||
            (t[0] == '\'' && t[t.length() - 1] == '\'')) {
            return t.substr(1, t.length() - 2).trim();
        }
    }
    return t;
}

MyString clipSnippet(const MyString& raw, int maxLen) {
    MyString clean = raw.trim();
    if (clean.length() <= maxLen) return clean;
    int cut = maxLen - 3;
    while (cut > maxLen / 2 && !myIsSpace(clean[cut])) --cut;
    if (cut <= maxLen / 2) cut = maxLen - 3;
    return clean.substr(0, cut).trim() + "...";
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

int scoreDecisionRelevance(const TurnNode* t) {
    if (!t || t->wordCount < 4) return 0;
    static const char* const kDecWords[] = {
        "decid", "agree", "instead", "change", "drop", "replace", "switch",
        "cut", "keep", "kept", "propos", "conced", "settle", "going for",
        "euro", "cost", "budget", "price", "titanium", "kinetic", "battery",
        "rubber", "plastic", "lcd", "speech", "solar", "favour", "favor"
    };
    int score = 0;
    const int n = static_cast<int>(sizeof(kDecWords) / sizeof(kDecWords[0]));
    for (int i = 0; i < n; ++i) {
        if (t->text.containsIgnoreCase(kDecWords[i])) score += 2;
    }
    if (t->wordCount >= 8) score += 1;
    return score;
}

void collectBridgedTurns(const DynamicArray<SearchResult>& topHits,
                         const DoublyLinkedList& turns,
                         DynamicArray<TurnIdWrapper>& outBridged) {
    outBridged.clear();
    DynamicArray<int> seedIndices(12);
    for (int i = 0; i < topHits.size() && i < 4; ++i) {
        seedIndices.pushBack(i);
    }
    const char stages[4] = { 'd', 'c', 'b', 'a' };
    for (int s = 0; s < 4; ++s) {
        int picked = 0;
        for (int i = 0; i < topHits.size() && picked < 2 && seedIndices.size() < 10; ++i) {
            TurnNode* hit = topHits[i].turn;
            if (!hit) continue;
            if (myToLowerChar(hit->stage) == stages[s]) {
                if (!seedIndices.contains(i)) seedIndices.pushBack(i);
                ++picked;
            }
        }
    }
    for (int i = 0; i < topHits.size() && seedIndices.size() < 10; ++i) {
        if (!seedIndices.contains(i)) seedIndices.pushBack(i);
    }

    DynamicArray<int> seenIds(40);
    DynamicArray<TurnNode*> win(4);
    for (int s = 0; s < seedIndices.size() && outBridged.size() < 36; ++s) {
        TurnNode* hit = topHits[seedIndices[s]].turn;
        if (!hit) continue;
        turns.getContextWindow(hit, 1, win);
        for (int w = 0; w < win.size(); ++w) {
            TurnNode* ct = win[w];
            if (ct && !seenIds.contains(ct->turnId)) {
                seenIds.pushBack(ct->turnId);
                outBridged.pushBack(TurnIdWrapper(ct));
            }
        }
    }
    manualHeapSortAsc(outBridged);
}

} // namespace

GeminiClient::GeminiClient()
    : apiKey(""), modelName("gemini-2.5-flash-lite"), loaded(false) {}

bool GeminiClient::loadEnv(const MyString& envPath) {
    std::ifstream in(envPath.c_str());
    if (!in.is_open()) {
        loaded = false;
        return false;
    }
    MyString line;
    while (SysUtil::readStreamLine(in, line)) {
        MyString trimmed = line.trim();
        if (trimmed.isEmpty() || trimmed[0] == '#') continue;

        int eq = -1;
        for (int i = 0; i < trimmed.length(); ++i) {
            if (trimmed[i] == '=') { eq = i; break; }
        }
        if (eq <= 0) continue;

        MyString k = trimmed.substr(0, eq).trim();
        MyString v = stripQuotes(trimmed.substr(eq + 1, trimmed.length() - eq - 1));
        if (k.equals("GEMINI_API_KEY")) {
            apiKey = v;
        } else if (k.equals("GEMINI_MODEL") && !v.isEmpty()) {
            modelName = v;
        }
    }
    loaded = true;
    return true;
}

bool GeminiClient::isConfigured() const {
    if (apiKey.isEmpty()) return false;
    if (apiKey.equalsIgnoreCase("your_gemini_api_key_here")) return false;
    return apiKey.length() >= 10;
}

MyString GeminiClient::escapeJson(const MyString& raw) {
    MyString out;
    for (int i = 0; i < raw.length(); ++i) {
        unsigned char c = static_cast<unsigned char>(raw[i]);
        if (c == '"') out.append("\\\"");
        else if (c == '\\') out.append("\\\\");
        else if (c == '\n') out.append("\\n");
        else if (c == '\r') out.append("\\r");
        else if (c == '\t') out.append("\\t");
        else if (c >= 32 && c <= 126) out.pushBack(static_cast<char>(c));
        else out.pushBack(' ');
    }
    return out;
}

MyString GeminiClient::sanitizeAscii(const MyString& raw) {
    MyString out;
    int i = 0;
    int n = raw.length();
    while (i < n) {
        unsigned char b = static_cast<unsigned char>(raw[i]);
        if (b < 0x80) {
            if (b == '\r') { ++i; continue; }
            out.pushBack(static_cast<char>(b));
            ++i;
        } else if (b == 0xE2 && i + 2 < n) {
            unsigned char b1 = static_cast<unsigned char>(raw[i + 1]);
            unsigned char b2 = static_cast<unsigned char>(raw[i + 2]);
            if (b1 == 0x80 && (b2 == 0x98 || b2 == 0x99)) out.pushBack('\'');
            else if (b1 == 0x80 && (b2 == 0x9C || b2 == 0x9D)) out.pushBack('"');
            else if (b1 == 0x80 && (b2 == 0x93 || b2 == 0x94)) out.pushBack('-');
            else if (b1 == 0x80 && b2 == 0xA6) out.append("...");
            else if (b1 == 0x86 && b2 == 0x92) out.append("->");
            else out.pushBack(' ');
            i += 3;
        } else if ((b & 0xE0) == 0xC0 && i + 1 < n) {
            out.pushBack(' ');
            i += 2;
        } else if ((b & 0xF0) == 0xE0 && i + 2 < n) {
            out.pushBack(' ');
            i += 3;
        } else if ((b & 0xF8) == 0xF0 && i + 3 < n) {
            out.pushBack(' ');
            i += 4;
        } else {
            ++i;
        }
    }
    return out;
}

bool GeminiClient::extractGeminiText(const MyString& json, MyString& outText) {
    outText.clear();
    int partsPos = json.find("\"parts\"", false);
    if (partsPos < 0) return false;

    int cursor = partsPos + 7;
    int len = json.length();
    MyString combined;

    while (cursor < len) {
        int keyPos = json.findFrom("\"text\"", cursor, false);
        if (keyPos < 0) break;
        int lookBack = (keyPos - 64 > partsPos) ? (keyPos - 64) : partsPos;
        MyString windowBefore = json.substr(lookBack, keyPos - lookBack);
        bool isThoughtPart = windowBefore.containsIgnoreCase("\"thought\":true") ||
                             windowBefore.containsIgnoreCase("\"thought\": true");

        int pos = keyPos + 6;
        while (pos < len && myIsSpace(json[pos])) ++pos;
        if (pos >= len || json[pos] != ':') { cursor = keyPos + 6; continue; }
        ++pos;
        while (pos < len && myIsSpace(json[pos])) ++pos;
        if (pos >= len || json[pos] != '"') { cursor = keyPos + 6; continue; }
        ++pos;

        MyString parsed;
        while (pos < len) {
            char c = json[pos++];
            if (c == '"') break;
            if (c == '\\' && pos < len) {
                char esc = json[pos++];
                if (esc == 'n') parsed.pushBack('\n');
                else if (esc == 'r') {}
                else if (esc == 't') parsed.pushBack(' ');
                else if (esc == '"') parsed.pushBack('"');
                else if (esc == '\\') parsed.pushBack('\\');
                else if (esc == '/') parsed.pushBack('/');
                else if (esc == 'u' && pos + 4 <= len) {
                    int code = 0;
                    for (int k = 0; k < 4; ++k) {
                        char hc = myToLowerChar(json[pos + k]);
                        int d = (hc >= '0' && hc <= '9') ? (hc - '0')
                              : (hc >= 'a' && hc <= 'f') ? (10 + hc - 'a') : 0;
                        code = code * 16 + d;
                    }
                    if (code >= 32 && code <= 126) parsed.pushBack(static_cast<char>(code));
                    else if (code == 0x2018 || code == 0x2019) parsed.pushBack('\'');
                    else if (code == 0x201C || code == 0x201D) parsed.pushBack('"');
                    else if (code == 0x2013 || code == 0x2014) parsed.pushBack('-');
                    else if (code == 0x2026) parsed.append("...");
                    else parsed.pushBack(' ');
                    pos += 4;
                } else {
                    parsed.pushBack(esc);
                }
            } else {
                parsed.pushBack(c);
            }
        }

        int afterLen = (len - pos < 48) ? (len - pos) : 48;
        if (afterLen > 0) {
            MyString windowAfter = json.substr(pos, afterLen);
            if (windowAfter.containsIgnoreCase("\"thought\":true") ||
                windowAfter.containsIgnoreCase("\"thought\": true")) {
                isThoughtPart = true;
            }
        }

        if (!isThoughtPart) {
            MyString clean = sanitizeAscii(parsed);
            if (!clean.trim().isEmpty()) {
                combined.append(clean);
            }
        }
        cursor = pos;
    }

    MyString trimmedOut = combined.trim();
    if (!trimmedOut.isEmpty()) {
        outText = trimmedOut;
        return true;
    }
    return false;
}

bool GeminiClient::callGeminiHttp(const MyString& modelId, const MyString& prompt,
                                  int maxTokens, MyString& outAnswer, int& outStatus) const {
    outAnswer.clear();
    outStatus = 0;

    MyString body("{\"contents\":[{\"parts\":[{\"text\":\"");
    body.append(escapeJson(prompt));
    body.append("\"}]}],\"generationConfig\":{\"temperature\":0.2,\"maxOutputTokens\":");
    body.appendInt(maxTokens);
    body.append("}}");

    MyString path("/v1beta/models/");
    path.append(modelId);
    path.append(":generateContent?key=");
    path.append(apiKey);

    wchar_t* wPath = SysUtil::toWideAlloc(path);
    HINTERNET hSession = WinHttpOpen(
        L"CS216-AI-Search/2.0",
        WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
        WINHTTP_NO_PROXY_NAME,
        WINHTTP_NO_PROXY_BYPASS,
        0
    );

    MyString rawResp;
    bool httpOk = false;
    DWORD statusCode = 0;

    if (hSession) {
        WinHttpSetTimeouts(hSession, 5000, 6000, 10000, 12000);
        HINTERNET hConnect = WinHttpConnect(
            hSession,
            L"generativelanguage.googleapis.com",
            INTERNET_DEFAULT_HTTPS_PORT,
            0
        );
        if (hConnect) {
            HINTERNET hRequest = WinHttpOpenRequest(
                hConnect,
                L"POST",
                wPath,
                nullptr,
                WINHTTP_NO_REFERER,
                WINHTTP_DEFAULT_ACCEPT_TYPES,
                WINHTTP_FLAG_SECURE
            );
            if (hRequest) {
                const wchar_t* hdr = L"Content-Type: application/json\r\n";
                BOOL sent = WinHttpSendRequest(
                    hRequest,
                    hdr,
                    static_cast<DWORD>(-1L),
                    const_cast<char*>(body.c_str()),
                    static_cast<DWORD>(body.length()),
                    static_cast<DWORD>(body.length()),
                    0
                );
                if (sent && WinHttpReceiveResponse(hRequest, nullptr)) {
                    DWORD sz = sizeof(statusCode);
                    WinHttpQueryHeaders(
                        hRequest,
                        WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX,
                        &statusCode,
                        &sz,
                        WINHTTP_NO_HEADER_INDEX
                    );

                    DWORD avail = 0;
                    while (WinHttpQueryDataAvailable(hRequest, &avail) && avail > 0) {
                        char* chunk = new char[avail + 1];
                        DWORD read = 0;
                        if (WinHttpReadData(hRequest, chunk, avail, &read) && read > 0) {
                            chunk[read] = '\0';
                            rawResp.append(chunk);
                        }
                        delete[] chunk;
                    }
                    httpOk = (statusCode == 200);
                }
                WinHttpCloseHandle(hRequest);
            }
            WinHttpCloseHandle(hConnect);
        }
        WinHttpCloseHandle(hSession);
    }
    delete[] wPath;

    outStatus = static_cast<int>(statusCode);
    if (httpOk) {
        return extractGeminiText(rawResp, outAnswer);
    }
    return false;
}

MyString GeminiClient::callWithFallback(const MyString& prompt, int maxTokens,
                                        bool& outUsedGemini, MyString& outUsedModel,
                                        int& outLastStatus) const {
    outUsedGemini = false;
    outLastStatus = 0;

    DynamicArray<MyString> chain(4);
    chain.pushBack(modelName);
    if (!modelName.equalsIgnoreCase("gemini-2.5-flash-lite")) {
        chain.pushBack(MyString("gemini-2.5-flash-lite"));
    }
    if (!modelName.equalsIgnoreCase("gemini-2.5-flash")) {
        chain.pushBack(MyString("gemini-2.5-flash"));
    }

    MyString answer;
    for (int i = 0; i < chain.size(); ++i) {
        int st = 0;
        if (callGeminiHttp(chain[i], prompt, maxTokens, answer, st)) {
            outUsedGemini = true;
            outUsedModel = chain[i];
            outLastStatus = st;
            return answer;
        }
        outLastStatus = st;
        if (st == 400 || st == 401 || st == 403) break;
    }
    return MyString("");
}

MyString GeminiClient::buildOfflineSummary(const MyString& query,
                                           const MyString& teamFilter,
                                           const DynamicArray<SearchResult>& topHits,
                                           const DoublyLinkedList& turns) {
    if (topHits.isEmpty()) {
        return MyString(
            "Summary: No matching verbatim turns were found for the current query and team scope.\n"
            "Decisions: No cross-meeting decision turns matched this query.\n"
            "Tone Cues: No dialogue context turns available to assess."
        );
    }

    // 1. Summary: 1-2 grammatical sentences citing exact meeting IDs and speaker roles
    MyString summaryLine("Summary: ");
    const TurnNode* top = topHits[0].turn;
    if (top != nullptr) {
        if (!teamFilter.isEmpty() && !teamFilter.equalsIgnoreCase("ALL")) {
            summaryLine.append("Within Team ");
            summaryLine.append(teamFilter);
            summaryLine.append(", ");
        } else {
            summaryLine.append("Across the retrieved meetings, ");
        }
        summaryLine.append("the strongest evidence appears in ");
        summaryLine.append(top->meetingId);
        summaryLine.append(", where ");
        summaryLine.append(top->speaker);
        summaryLine.append(" (");
        summaryLine.append(top->speakerRole);
        summaryLine.append(" at ");
        summaryLine.append(top->timestamp);
        summaryLine.append(") states: \"");
        summaryLine.append(clipSnippet(top->text, 150));
        summaryLine.append("\".");
    }

    const TurnNode* second = nullptr;
    for (int i = 1; i < topHits.size() && i < 10; ++i) {
        TurnNode* cand = topHits[i].turn;
        if (!cand) continue;
        if (!top || !cand->meetingId.equalsIgnoreCase(top->meetingId) ||
            !cand->speaker.equalsIgnoreCase(top->speaker)) {
            second = cand;
            break;
        }
    }
    if (!second && topHits.size() > 1) second = topHits[1].turn;
    if (second != nullptr) {
        summaryLine.append(" Supporting context from ");
        summaryLine.append(second->meetingId);
        summaryLine.append(" (");
        summaryLine.append(second->speaker);
        summaryLine.append(", ");
        summaryLine.append(second->speakerRole);
        summaryLine.append(") adds: \"");
        summaryLine.append(clipSnippet(second->text, 115));
        summaryLine.append("\".");
    }

    // Collect bridged [t-1, t, t+1] context across up to top-10 hits
    DynamicArray<TurnIdWrapper> bridged(40);
    collectBridgedTurns(topHits, turns, bridged);

    // 2. Decisions: cross-meeting stage progression (a -> b -> c -> d)
    TurnNode* stageBest[4] = { nullptr, nullptr, nullptr, nullptr };
    int stageScore[4] = { -1, -1, -1, -1 };

    // Prefer top-ranked hits and decision-bearing bridged neighbors per stage
    for (int i = 0; i < topHits.size() && i < 10; ++i) {
        TurnNode* t = topHits[i].turn;
        if (!t) continue;
        int stIdx = myToLowerChar(t->stage) - 'a';
        if (stIdx < 0 || stIdx > 3) continue;
        int sc = 10 - i + scoreDecisionRelevance(t);
        if (sc > stageScore[stIdx]) {
            stageScore[stIdx] = sc;
            stageBest[stIdx] = t;
        }
    }
    for (int i = 0; i < bridged.size(); ++i) {
        TurnNode* t = bridged[i].turn;
        if (!t) continue;
        int stIdx = myToLowerChar(t->stage) - 'a';
        if (stIdx < 0 || stIdx > 3) continue;
        int rel = scoreDecisionRelevance(t);
        if (rel > 0 && rel > stageScore[stIdx]) {
            stageScore[stIdx] = rel;
            stageBest[stIdx] = t;
        }
    }

    MyString decisionsLine("Decisions: ");
    int stagesShown = 0;
    for (int s = 0; s < 4; ++s) {
        TurnNode* st = stageBest[s];
        if (!st) continue;
        if (stagesShown > 0) decisionsLine.append(" -> ");
        decisionsLine.append(st->meetingId);
        decisionsLine.append(" (");
        decisionsLine.append(st->speakerRole);
        decisionsLine.append("): \"");
        decisionsLine.append(clipSnippet(st->text, 95));
        decisionsLine.append("\"");
        ++stagesShown;
    }
    if (stagesShown == 0) {
        decisionsLine.append("No multi-stage proposal or concession shifts detected in the top results.");
    }

    // 3. Tone Cues: scan [t-1, t, t+1] context turns for spoken dialogue cues
    static const char* const kHedgeWords[] = {
        "maybe", "guess", "probably", "suppose", "might", "unsure"
    };
    static const char* const kUrgencyWords[] = {
        "problem", "problems", "cost", "costs", "drop", "dropped",
        "budget", "expensive", "cheap", "euro", "euros", "cut", "price", "limit"
    };
    static const char* const kAgreeWords[] = {
        "definitely", "agree", "agreed", "great", "like", "love",
        "cool", "good", "yes", "favorite", "favourite", "perfect"
    };
    static const char* const kPushbackWords[] = {
        "no", "but", "instead", "however", "rather", "conflict", "disagree"
    };

    MyString hedgeCue, hedgeWhere;
    MyString urgencyCue, urgencyWhere;
    MyString agreeCue, agreeWhere;
    MyString pushCue, pushWhere;

    DynamicArray<MyString> toks(48);
    for (int i = 0; i < bridged.size(); ++i) {
        TurnNode* t = bridged[i].turn;
        if (!t) continue;
        tokenizeWords(t->text, toks);

        MyString matched;
        if (hedgeCue.isEmpty()) {
            if (t->text.containsIgnoreCase("not sure")) hedgeCue = MyString("not sure");
            else if (t->text.containsIgnoreCase("sort of")) hedgeCue = MyString("sort of");
            else if (t->text.containsIgnoreCase("kind of")) hedgeCue = MyString("kind of");
            else if (containsAnyToken(toks, kHedgeWords, 6, matched)) hedgeCue = matched;
            if (!hedgeCue.isEmpty()) {
                hedgeWhere = t->meetingId + " " + t->speaker;
            }
        }
        if (urgencyCue.isEmpty() && containsAnyToken(toks, kUrgencyWords, 14, matched)) {
            urgencyCue = matched;
            urgencyWhere = t->meetingId + " " + t->speaker;
        }
        if (agreeCue.isEmpty() && containsAnyToken(toks, kAgreeWords, 12, matched)) {
            agreeCue = matched;
            agreeWhere = t->meetingId + " " + t->speaker;
        }
        if (pushCue.isEmpty()) {
            if (containsAnyToken(toks, kPushbackWords, 7, matched)) pushCue = matched;
            else if (t->text.containsIgnoreCase("don't")) pushCue = MyString("don't");
            else if (t->text.containsIgnoreCase("can't")) pushCue = MyString("can't");
            else if (t->text.containsIgnoreCase("won't")) pushCue = MyString("won't");
            if (!pushCue.isEmpty()) {
                pushWhere = t->meetingId + " " + t->speaker;
            }
        }
    }

    MyString toneLine("Tone Cues: ");
    int cueCount = 0;
    auto appendCue = [&](const char* label, const MyString& word, const MyString& where) {
        if (word.isEmpty()) return;
        if (cueCount > 0) toneLine.append("; ");
        toneLine.append(label);
        toneLine.append(" (\"");
        toneLine.append(word);
        toneLine.append("\" in ");
        toneLine.append(where);
        toneLine.append(")");
        ++cueCount;
    };
    appendCue("Urgency/cost concern", urgencyCue, urgencyWhere);
    appendCue("Pushback/disagreement", pushCue, pushWhere);
    appendCue("Hedging/uncertainty", hedgeCue, hedgeWhere);
    appendCue("Agreement/enthusiasm", agreeCue, agreeWhere);

    if (cueCount == 0) {
        toneLine.append("Neutral, task-focused discussion across the retrieved [t-1, t, t+1] context turns.");
    } else {
        toneLine.pushBack('.');
    }

    (void)query;
    MyString out(summaryLine);
    out.pushBack('\n');
    out.append(decisionsLine);
    out.pushBack('\n');
    out.append(toneLine);
    return out;
}

MyString GeminiClient::synthesize(const MyString& query,
                                  const MyString& teamFilter,
                                  const DynamicArray<SearchResult>& topHits,
                                  const DoublyLinkedList& turns,
                                  bool requestGemini,
                                  bool& outUsedGemini,
                                  MyString& outStatusMsg) const {
    outUsedGemini = false;
    if (topHits.isEmpty()) {
        outStatusMsg = "No retrieved hits to synthesize.";
        return buildOfflineSummary(query, teamFilter, topHits, turns);
    }

    if (!requestGemini) {
        outStatusMsg = "Offline C++ Deterministic Mode";
        return buildOfflineSummary(query, teamFilter, topHits, turns);
    }

    if (!isConfigured()) {
        outStatusMsg = "No GEMINI_API_KEY in .env -> Offline Fallback";
        return buildOfflineSummary(query, teamFilter, topHits, turns);
    }

    DynamicArray<TurnIdWrapper> bridged(40);
    collectBridgedTurns(topHits, turns, bridged);

    MyString prompt(
        "You are an AMI meeting analyst. Using ONLY the chronological [t-1, t, t+1] "
        "transcript evidence below, respond with EXACTLY three plain-ASCII labeled lines "
        "(no markdown bullets, no extra headers):\n"
        "Summary: <1-2 grammatical sentences answering the query, citing exact meeting IDs and speaker roles>\n"
        "Decisions: <cross-meeting decision progression across stages a -> b -> c -> d, noting proposals vs changes/concessions>\n"
        "Tone Cues: <observed spoken dialogue tone cues from the turns, such as hedging/uncertainty, urgency/cost concern, agreement/enthusiasm, or pushback/disagreement>\n"
        "Query: "
    );
    prompt.append(query);
    if (!teamFilter.isEmpty() && !teamFilter.equalsIgnoreCase("ALL")) {
        prompt.append(" | Scope: Team ");
        prompt.append(teamFilter);
    }
    prompt.append("\n\nChronological Bridged Transcript Evidence:\n");

    int maxEv = (bridged.size() < 36) ? bridged.size() : 36;
    for (int i = 0; i < maxEv; ++i) {
        TurnNode* t = bridged[i].turn;
        if (!t) continue;
        prompt.append("[");
        prompt.append(t->meetingId);
        prompt.append(" | ");
        prompt.append(t->speaker);
        prompt.append(" (");
        prompt.append(t->speakerRole);
        prompt.append(") | ");
        prompt.append(t->timestamp);
        prompt.append("] ");
        MyString txt = t->text;
        if (txt.length() > 340) txt = txt.substr(0, 340);
        prompt.append(txt);
        prompt.append("\n");
    }

    MyString usedModel;
    int lastStatus = 0;
    MyString res = callWithFallback(prompt, 420, outUsedGemini, usedModel, lastStatus);
    if (outUsedGemini && !res.isEmpty()) {
        outStatusMsg = MyString("Gemini Live (");
        outStatusMsg.append(usedModel);
        outStatusMsg.append(")");
        return sanitizeAscii(res);
    }

    outStatusMsg = MyString("Gemini HTTP ");
    outStatusMsg.appendInt(lastStatus);
    outStatusMsg.append(" -> Offline Fallback");
    return buildOfflineSummary(query, teamFilter, topHits, turns);
}
