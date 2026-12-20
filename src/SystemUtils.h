#ifndef SYSTEM_UTILS_H
#define SYSTEM_UTILS_H

#include "../modules/MyString.h"
#include <fstream>
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

// Zero-STL File I/O, UTF-16 Conversion (for Windows SAPI), and QPC Timer Utilities
namespace SysUtil {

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
            if (len > 0 && buf[len - 1] == '\r') buf[len - 1] = '\0';
            outLine.append(buf);
        }
        if (in.fail() && !in.eof()) {
            in.clear();
            continue;
        }
        break;
    }
    return readAny || !outLine.isEmpty();
}

// Allocates a null-terminated UTF-16 wide string for Win32/SAPI APIs.
// Caller is responsible for calling delete[] on the returned buffer.
inline wchar_t* toWideAlloc(const MyString& text) {
    if (text.isEmpty()) {
        wchar_t* empty = new wchar_t[1];
        empty[0] = L'\0';
        return empty;
    }
    int needed = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0);
    if (needed <= 0) {
        int len = text.length();
        wchar_t* fallback = new wchar_t[len + 1];
        for (int i = 0; i < len; ++i) {
            fallback[i] = static_cast<wchar_t>(static_cast<unsigned char>(text[i]));
        }
        fallback[len] = L'\0';
        return fallback;
    }
    wchar_t* wide = new wchar_t[needed];
    MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, wide, needed);
    return wide;
}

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
