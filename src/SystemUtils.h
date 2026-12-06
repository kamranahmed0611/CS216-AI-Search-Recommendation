#ifndef SYSTEM_UTILS_H
#define SYSTEM_UTILS_H

#include "../modules/MyString.h"
#include <fstream>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

// ============================================================================
// SystemUtils.h — Shared Zero-STL File I/O & Windows Platform Utilities
// ----------------------------------------------------------------------------
// Centralizes common infrastructure shared across TranscriptParser,
// AppController, GeminiClient, and VoiceEngine so no I/O or Win32 helper code
// is duplicated across source files.
// ============================================================================

namespace SysUtil {

// Reads a single line of arbitrary length from a text stream into outLine,
// stripping trailing '\r' (CRLF -> LF) without using std::string / std::getline.
// Returns true if at least one byte or an empty newline before EOF was consumed.
inline bool readStreamLine(std::ifstream& in, MyString& outLine) {
    outLine.clear();
    if (!in.good()) return false;

    char buf[1024];
    bool readAny = false;
    while (in.good()) {
        in.getline(buf, sizeof(buf));
        if (in.gcount() > 0 || !in.eof()) {
            readAny = true;
            int len = myStrLen(buf);
            if (len > 0 && buf[len - 1] == '\r') {
                buf[len - 1] = '\0';
            }
            outLine.append(buf);
        }
        // If a single transcript line exceeds 1023 chars, failbit is set without EOF:
        // clear failbit and continue appending chunks until '\n' or EOF is reached.
        if (in.fail() && !in.eof()) {
            in.clear();
            continue;
        }
        break;
    }
    return readAny || !outLine.isEmpty();
}

// Converts a 7-bit ASCII / UTF-8 MyString into a heap-allocated UTF-16 wchar_t*
// buffer required by Windows WinHTTP and SAPI COM APIs. Caller must delete[].
inline wchar_t* toWideAlloc(const MyString& s) {
    int n = s.length();
    wchar_t* w = new wchar_t[n + 1];
    for (int i = 0; i < n; ++i) {
        w[i] = static_cast<wchar_t>(static_cast<unsigned char>(s[i]));
    }
    w[n] = L'\0';
    return w;
}

// High-resolution wall-clock timestamp in milliseconds using Windows
// QueryPerformanceCounter (sub-microsecond precision for DS benchmarking).
inline double qpcNowMs() {
    static LARGE_INTEGER freq = []() {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        return f;
    }();
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return (1000.0 * static_cast<double>(now.QuadPart)) / static_cast<double>(freq.QuadPart);
}

} // namespace SysUtil

#endif // SYSTEM_UTILS_H
