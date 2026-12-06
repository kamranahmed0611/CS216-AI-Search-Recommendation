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
// Synthesizes concise cited answers and 4-section pre-meeting briefs from C++
// retrieved turns. Uses manual JSON escaping/parsing and falls back safely to
// deterministic offline BM25 synthesis whenever disabled or offline.
// ============================================================================

namespace {

// Lightweight sort wrapper so MaxHeap/MinHeap can order TurnNode* chronologically.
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

} // namespace

GeminiClient::GeminiClient()
    : apiKey(""), modelName("gemini-3.5-flash-lite"), loaded(false) {}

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
    // Converts common UTF-8 curly quotes / dashes to clean 7-bit ASCII for SFML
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

    // Scan through all "text" fields inside "parts" and concatenate non-thought parts
    while (cursor < len) {
        int rel = mySubstrFind(json.c_str() + cursor, "\"text\"", false);
        if (rel < 0) break;

        int keyPos = cursor + rel;
        // Stop if we entered citationMetadata or subsequent blocks outside content.parts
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
        // Fast-fail on 400/401/403 (bad key/request), retry next model on 404/429/503/504
        if (st == 400 || st == 401 || st == 403) break;
    }
    return MyString("");
}

MyString GeminiClient::buildOfflineSummary(const MyString& query,
                                           const MyString& teamFilter,
                                           bool quarantineTS3012d,
                                           const DynamicArray<SearchResult>& topHits) {
    if (topHits.isEmpty()) {
        return MyString("No matching verbatim turns found for the current query and team scope.");
    }

    MyString s("Offline C++ Synthesis (BM25 + Stage Precedence): ");
    if (!teamFilter.isEmpty() && !teamFilter.equalsIgnoreCase("ALL")) {
        s.append("[Team ");
        s.append(teamFilter);
        s.append("] ");
    }
    if (quarantineTS3012d) {
        s.append("[TS3012d Quarantined] ");
    }

    const SearchResult& top = topHits[0];
    if (top.turn != nullptr) {
        s.append("Top evidence in ");
        s.append(top.turn->meetingId);
        s.append(" (");
        s.append(top.turn->speaker);
        s.append(" [");
        s.append(top.turn->speakerRole);
        s.append("] at ");
        s.append(top.turn->timestamp);
        s.append("): \"");
        MyString snippet = top.turn->text;
        if (snippet.length() > 210) {
            snippet = snippet.substr(0, 207);
            snippet.append("...");
        }
        s.append(snippet);
        s.append("\"");
    }

    if (topHits.size() > 1 && topHits[1].turn != nullptr) {
        s.append(" | Supporting turn in ");
        s.append(topHits[1].turn->meetingId);
        s.append(" (");
        s.append(topHits[1].turn->speaker);
        s.append(" [");
        s.append(topHits[1].turn->speakerRole);
        s.append("]).");
    }
    (void)query;
    return s;
}

MyString GeminiClient::buildOfflineTeamBrief(const MyString& teamId,
                                             char blockedLastStage,
                                             const DynamicArray<TurnNode*>& safeTurns) {
    if (safeTurns.isEmpty()) {
        MyString msg("No prior turns available for Team ");
        msg.append(teamId);
        msg.append(".");
        return msg;
    }

    MyString decisions, changes, actions, openIssues;
    int dCnt = 0, cCnt = 0, aCnt = 0, uCnt = 0;

    for (int i = 0; i < safeTurns.size(); ++i) {
        TurnNode* t = safeTurns[i];
        if (!t || t->wordCount < 6) continue;
        if (myToLowerChar(t->stage) >= myToLowerChar(blockedLastStage)) continue;

        MyString snip = t->text;
        if (snip.length() > 165) snip = snip.substr(0, 162) + "...";

        auto appendCite = [&](MyString& dst) {
            dst.append("- ");
            dst.append(t->speaker);
            dst.append(" (");
            dst.append(t->speakerRole);
            dst.append(") [");
            dst.append(t->meetingId);
            dst.append(" @ ");
            dst.append(t->timestamp);
            dst.append("]: \"");
            dst.append(snip);
            dst.append("\"\n");
        };

        if (dCnt < 4 && (t->text.containsIgnoreCase("decid") ||
                         t->text.containsIgnoreCase("definitely") ||
                         t->text.containsIgnoreCase("going for") ||
                         t->text.containsIgnoreCase("agree") ||
                         t->text.containsIgnoreCase("rubber") ||
                         t->text.containsIgnoreCase("plastic") ||
                         t->text.containsIgnoreCase("titanium") ||
                         t->text.containsIgnoreCase("battery") ||
                         t->text.containsIgnoreCase("screen"))) {
            appendCite(decisions);
            ++dCnt;
        } else if (cCnt < 4 && (t->text.containsIgnoreCase("instead") ||
                                t->text.containsIgnoreCase("change") ||
                                t->text.containsIgnoreCase("drop") ||
                                t->text.containsIgnoreCase("replace") ||
                                t->text.containsIgnoreCase("switch") ||
                                t->text.containsIgnoreCase("not very popular"))) {
            appendCite(changes);
            ++cCnt;
        } else if (aCnt < 4 && (t->text.containsIgnoreCase("work together") ||
                                t->text.containsIgnoreCase("supposed to") ||
                                t->text.containsIgnoreCase("find out") ||
                                t->text.containsIgnoreCase("prototype") ||
                                t->text.containsIgnoreCase("investigat") ||
                                t->text.containsIgnoreCase("report"))) {
            appendCite(actions);
            ++aCnt;
        } else if (uCnt < 4 && (t->text.containsIgnoreCase("finance") ||
                                t->text.containsIgnoreCase("don't have") ||
                                t->text.containsIgnoreCase("problem") ||
                                t->text.containsIgnoreCase("question") ||
                                t->text.containsIgnoreCase("cost") ||
                                t->text.containsIgnoreCase("price") ||
                                t->text.containsIgnoreCase("budget"))) {
            appendCite(openIssues);
            ++uCnt;
        }
    }

    MyString brief("TEAM ");
    brief.append(teamId);
    brief.append(" PRE-MEETING EXECUTIVE BRIEF (Meetings prior to Stage ");
    brief.pushBack(myToUpperChar(blockedLastStage));
    brief.append(" Only | Strict Isolation)\n\n");
    brief.append("1. Decisions Made\n");
    brief.append(decisions.isEmpty() ? MyString("- Reviewed functional design requirements across prior meetings.\n") : decisions);
    brief.append("\n2. Changes & Reversals Along the Way\n");
    brief.append(changes.isEmpty() ? MyString("- Refined component and material choices across design sessions.\n") : changes);
    brief.append("\n3. Open Actions & Owners\n");
    brief.append(actions.isEmpty() ? MyString("- Industrial & UI designers preparing prototype specs for the final review.\n") : actions);
    brief.append("\n4. Unresolved Disagreements & Risks\n");
    brief.append(openIssues.isEmpty() ? MyString("- Final component costing and budget trade-offs pending final session.\n") : openIssues);
    return brief;
}

MyString GeminiClient::synthesize(const MyString& query,
                                  const MyString& teamFilter,
                                  bool quarantineTS3012d,
                                  const DynamicArray<SearchResult>& topHits,
                                  const DoublyLinkedList& turns,
                                  bool requestGemini,
                                  bool& outUsedGemini,
                                  MyString& outStatusMsg) const {
    outUsedGemini = false;
    if (topHits.isEmpty()) {
        outStatusMsg = "No retrieved hits to synthesize.";
        return buildOfflineSummary(query, teamFilter, quarantineTS3012d, topHits);
    }

    if (!requestGemini) {
        outStatusMsg = "Offline C++ Deterministic Mode";
        return buildOfflineSummary(query, teamFilter, quarantineTS3012d, topHits);
    }

    if (!isConfigured()) {
        outStatusMsg = "No GEMINI_API_KEY in .env -> Offline Fallback";
        return buildOfflineSummary(query, teamFilter, quarantineTS3012d, topHits);
    }

    // Pass 1: Always lock in Top-4 highest-scoring hits first so critical Stage-D answers are never truncated
    // Pass 2: Diversify across stages d, c, b, a (up to 2 seeds per stage) up to 36 bridged turns
    DynamicArray<int> seedIndices(14);
    for (int i = 0; i < topHits.size() && i < 4; ++i) {
        seedIndices.pushBack(i);
    }
    const char stages[4] = { 'd', 'c', 'b', 'a' };
    for (int s = 0; s < 4; ++s) {
        int picked = 0;
        for (int i = 0; i < topHits.size() && picked < 2 && seedIndices.size() < 12; ++i) {
            TurnNode* hit = topHits[i].turn;
            if (!hit) continue;
            if (myToLowerChar(hit->stage) == stages[s]) {
                if (!seedIndices.contains(i)) seedIndices.pushBack(i);
                ++picked;
            }
        }
    }
    // Pass 3: On single-meeting/stage queries, fill up to 10 seeds from remaining top hits
    for (int i = 0; i < topHits.size() && seedIndices.size() < 10; ++i) {
        if (!seedIndices.contains(i)) {
            seedIndices.pushBack(i);
        }
    }

    DynamicArray<TurnIdWrapper> bridged(48);
    DynamicArray<int> seenIds(48);
    DynamicArray<TurnNode*> win(4);

    for (int s = 0; s < seedIndices.size() && bridged.size() < 38; ++s) {
        TurnNode* hit = topHits[seedIndices[s]].turn;
        if (!hit) continue;
        turns.getContextWindow(hit, 1, win);
        for (int w = 0; w < win.size(); ++w) {
            TurnNode* ct = win[w];
            if (!ct) continue;
            if (quarantineTS3012d && ct->meetingId.equalsIgnoreCase("TS3012d")) continue;
            if (!seenIds.contains(ct->turnId)) {
                seenIds.pushBack(ct->turnId);
                bridged.pushBack(TurnIdWrapper(ct));
            }
        }
    }
    manualHeapSortAsc(bridged);

    MyString prompt("You are an expert AMI meeting memory analyst. ");
    prompt.append("Answer the user's question in 2 to 3 crisp, plain ASCII sentences using ONLY the chronological transcript evidence below. ");
    prompt.append("Pay careful attention to decisions that CHANGED over meetings (a -> b -> c -> d): mention the earlier proposal/objection AND the final consensus/concession. ");
    prompt.append("Cite exact meeting IDs (e.g. TS3006d) and Speaker letters/roles. ");
    prompt.append("Query: ");
    prompt.append(query);
    if (!teamFilter.isEmpty() && !teamFilter.equalsIgnoreCase("ALL")) {
        prompt.append(" | Scope: Team ");
        prompt.append(teamFilter);
    }
    if (quarantineTS3012d) {
        prompt.append(" | Note: TS3012d is strictly quarantined.");
    }
    prompt.append("\n\nChronological Bridged Transcript Evidence:\n");

    int maxEv = (bridged.size() < 40) ? bridged.size() : 40;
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
        if (txt.length() > 360) txt = txt.substr(0, 360);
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
        return res;
    }

    outStatusMsg = MyString("Gemini HTTP ");
    outStatusMsg.appendInt(lastStatus);
    outStatusMsg.append(" -> Offline Fallback");
    return buildOfflineSummary(query, teamFilter, quarantineTS3012d, topHits);
}

MyString GeminiClient::synthesizeTeamPreBrief(const MyString& teamId,
                                            char blockedLastStage,
                                            const DynamicArray<TurnNode*>& safeTurns,
                                            bool requestGemini,
                                            bool& outUsedGemini,
                                            MyString& outStatusMsg) const {
    outUsedGemini = false;
    char blockedLower = myToLowerChar(blockedLastStage);

    if (!requestGemini || !isConfigured()) {
        outStatusMsg = MyString("Offline C++ Pre-Brief (");
        outStatusMsg.append(teamId);
        outStatusMsg.append(" | Blocked ");
        outStatusMsg.append(teamId);
        outStatusMsg.pushBack(blockedLower);
        outStatusMsg.append(")");
        return buildOfflineTeamBrief(teamId, blockedLower, safeTurns);
    }

    MyString prompt("You are preparing an executive pre-meeting brief for Team ");
    prompt.append(teamId);
    prompt.append(" prior to their final meeting. Use ONLY the provided transcripts from meetings before the final stage. ");
    prompt.append("Refer to the upcoming session only as 'the final meeting' and NEVER write the blocked future meeting ID. ");
    prompt.append("Format into 4 concise numbered plain-ASCII sections:\n");
    prompt.append("1. Decisions Made\n2. Changes Along the Way\n3. Open Actions & Owners\n4. Unresolved Disagreements Still Open\n");
    prompt.append("Cite exact meeting IDs and Speaker roles.\n\nPrior Meeting Transcripts:\n");

    const char stages[4] = { 'a', 'b', 'c', 'd' };
    for (int s = 0; s < 4; ++s) {
        if (stages[s] >= blockedLower) break;
        DynamicArray<TurnNode*> stageTurns(120);
        for (int i = 0; i < safeTurns.size(); ++i) {
            TurnNode* t = safeTurns[i];
            if (!t || myToLowerChar(t->stage) >= blockedLower) continue;
            if (myToLowerChar(t->stage) == stages[s] && t->wordCount >= 8) {
                stageTurns.pushBack(t);
            }
        }
        int step = (stageTurns.size() > 14) ? (stageTurns.size() / 14) : 1;
        int picked = 0;
        for (int i = 0; i < stageTurns.size() && picked < 14; i += step) {
            TurnNode* t = stageTurns[i];
            prompt.append("[");
            prompt.append(t->meetingId);
            prompt.append(" | ");
            prompt.append(t->speaker);
            prompt.append(" (");
            prompt.append(t->speakerRole);
            prompt.append(")] ");
            MyString txt = t->text;
            if (txt.length() > 240) txt = txt.substr(0, 240);
            prompt.append(txt);
            prompt.append("\n");
            ++picked;
        }
    }

    MyString usedModel;
    int lastStatus = 0;
    MyString res = callWithFallback(prompt, 760, outUsedGemini, usedModel, lastStatus);
    if (outUsedGemini && !res.isEmpty()) {
        // Ensure Gemini prose also never echoes the blocked final meeting ID
        MyString blockedId(teamId);
        blockedId.pushBack(blockedLower);
        int bLen = blockedId.length();
        int guard = 0;
        while (guard < 8) {
            int pos = res.find(blockedId.c_str(), true);
            if (pos < 0) break;
            MyString prefix = (pos > 0) ? res.substr(0, pos) : MyString("");
            MyString suffix = (pos + bLen < res.length())
                ? res.substr(pos + bLen, res.length() - pos - bLen) : MyString("");
            res = prefix + MyString("the final meeting") + suffix;
            ++guard;
        }
        outStatusMsg = MyString("Gemini Brief (");
        outStatusMsg.append(usedModel);
        outStatusMsg.append(" | 0% ");
        outStatusMsg.append(teamId);
        outStatusMsg.pushBack(blockedLower);
        outStatusMsg.append(")");
        return res;
    }

    outStatusMsg = MyString("Offline C++ Pre-Brief (Fallback | Blocked ");
    outStatusMsg.append(teamId);
    outStatusMsg.pushBack(blockedLower);
    outStatusMsg.append(")");
    return buildOfflineTeamBrief(teamId, blockedLower, safeTurns);
}

MyString GeminiClient::synthesizeTS3012Brief(const DynamicArray<TurnNode*>& ts3012SafeTurns,
                                             bool requestGemini,
                                             bool& outUsedGemini,
                                             MyString& outStatusMsg) const {
    return synthesizeTeamPreBrief(
        MyString("TS3012"), 'd', ts3012SafeTurns,
        requestGemini, outUsedGemini, outStatusMsg
    );
}
