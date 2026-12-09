#ifndef GEMINI_CLIENT_H
#define GEMINI_CLIENT_H

#include "../modules/MyString.h"
#include "../modules/DynamicArray.h"
#include "../modules/DoublyLinkedList.h"
#include "../modules/BM25Ranker.h"

// ============================================================================
// GeminiClient.h — Native WinHTTP Gemini Synthesizer + Offline C++ Fallback
// Strictly Zero-STL: uses <winhttp.h> and manual JSON parsing via MyString.
// Features:
//   - Chronological multi-meeting bridged context ([t-1, t, t+1] + roles)
//   - Thinking-part-safe JSON extraction + UTF-8/Unicode punctuation cleanup
//   - Model fallback chain (configured model -> gemini-2.5-flash-lite -> 2.5-flash)
//   - Structured 3-section output: Summary, Decisions, and Tone Cues
// ============================================================================

class GeminiClient {
private:
    MyString apiKey;
    MyString modelName;
    bool loaded;

    static MyString escapeJson(const MyString& raw);
    static MyString sanitizeAscii(const MyString& raw);
    static bool extractGeminiText(const MyString& json, MyString& outText);
    bool callGeminiHttp(const MyString& modelId, const MyString& prompt,
                        int maxTokens, MyString& outAnswer, int& outStatus) const;
    MyString callWithFallback(const MyString& prompt, int maxTokens,
                              bool& outUsedGemini, MyString& outUsedModel,
                              int& outLastStatus) const;

public:
    GeminiClient();

    bool loadEnv(const MyString& envPath = MyString(".env"));
    bool isConfigured() const;
    const MyString& getModelName() const { return modelName; }

    static MyString buildOfflineSummary(const MyString& query,
                                        const MyString& teamFilter,
                                        const DynamicArray<SearchResult>& topHits,
                                        const DoublyLinkedList& turns);

    MyString synthesize(const MyString& query,
                        const MyString& teamFilter,
                        const DynamicArray<SearchResult>& topHits,
                        const DoublyLinkedList& turns,
                        bool requestGemini,
                        bool& outUsedGemini,
                        MyString& outStatusMsg) const;
};

#endif // GEMINI_CLIENT_H
