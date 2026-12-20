#ifndef MY_STRING_H
#define MY_STRING_H

// ============================================================================
// MyString.h — Manual Heap String & Character/Numeric Utilities (Zero STL)
// ----------------------------------------------------------------------------
// Foundational linear text container providing Rule-of-5 deep-copy/move
// ownership, manual int/double parsing & formatting, and case-insensitive
// matching without <string>, <cstring>, or <cctype>.
// ============================================================================

inline int myStrLen(const char* s) {
    if (!s) return 0;
    int n = 0;
    while (s[n] != '\0') ++n;
    return n;
}

inline char myToLowerChar(char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c + ('a' - 'A')) : c; }
inline char myToUpperChar(char c) { return (c >= 'a' && c <= 'z') ? static_cast<char>(c - ('a' - 'A')) : c; }
inline bool myIsAlpha(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
inline bool myIsDigit(char c) { return c >= '0' && c <= '9'; }
inline bool myIsAlphaNum(char c) { return myIsAlpha(c) || myIsDigit(c); }
inline bool myIsSpace(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f'; }

inline int myStrCmp(const char* a, const char* b) {
    if (!a || !b) return (!a && !b) ? 0 : (!a ? -1 : 1);
    int i = 0;
    while (a[i] != '\0' && b[i] != '\0' && a[i] == b[i]) ++i;
    return static_cast<unsigned char>(a[i]) - static_cast<unsigned char>(b[i]);
}

inline int myStrCaseCmp(const char* a, const char* b) {
    if (!a || !b) return (!a && !b) ? 0 : (!a ? -1 : 1);
    int i = 0;
    while (a[i] != '\0' && b[i] != '\0' && myToLowerChar(a[i]) == myToLowerChar(b[i])) ++i;
    return static_cast<unsigned char>(myToLowerChar(a[i])) - static_cast<unsigned char>(myToLowerChar(b[i]));
}

inline int mySubstrFind(const char* haystack, const char* needle, bool caseInsensitive = true) {
    if (!haystack || !needle) return -1;
    int hLen = myStrLen(haystack), nLen = myStrLen(needle);
    if (nLen == 0) return 0;
    if (nLen > hLen) return -1;
    for (int i = 0; i <= hLen - nLen; ++i) {
        int j = 0;
        while (j < nLen) {
            char hc = caseInsensitive ? myToLowerChar(haystack[i + j]) : haystack[i + j];
            char nc = caseInsensitive ? myToLowerChar(needle[j]) : needle[j];
            if (hc != nc) break;
            ++j;
        }
        if (j == nLen) return i;
    }
    return -1;
}

inline int myParseInt(const char* s, int defaultVal = 0) {
    if (!s) return defaultVal;
    int i = 0;
    while (s[i] != '\0' && myIsSpace(s[i])) ++i;
    if (s[i] == '\0') return defaultVal;
    int sign = 1;
    if (s[i] == '-') { sign = -1; ++i; }
    else if (s[i] == '+') { ++i; }
    if (!myIsDigit(s[i])) return defaultVal;
    long long val = 0;
    while (myIsDigit(s[i])) { val = val * 10 + (s[i] - '0'); ++i; }
    return static_cast<int>(val * sign);
}

inline void myIntToStr(int val, char* buf, int bufSize) {
    if (!buf || bufSize <= 1) return;
    if (val == 0) { buf[0] = '0'; buf[1] = '\0'; return; }
    bool neg = (val < 0);
    unsigned int uval = neg ? static_cast<unsigned int>(-(val + 1)) + 1u
                            : static_cast<unsigned int>(val);
    char rev[32];
    int idx = 0, out = 0;
    while (uval > 0 && idx < 30) { rev[idx++] = static_cast<char>('0' + (uval % 10)); uval /= 10; }
    if (neg && out < bufSize - 1) buf[out++] = '-';
    for (int j = idx - 1; j >= 0 && out < bufSize - 1; --j) buf[out++] = rev[j];
    buf[out] = '\0';
}

inline void myDoubleToStr(double val, int decimals, char* buf, int bufSize) {
    if (!buf || bufSize <= 1) return;
    if (decimals < 0) decimals = 0;
    if (decimals > 6) decimals = 6;
    bool neg = (val < 0.0);
    if (neg) val = -val;
    double mult = 1.0;
    for (int i = 0; i < decimals; ++i) mult *= 10.0;
    long long scaled = static_cast<long long>(val * mult + 0.5);
    long long intPart = scaled / static_cast<long long>(mult);
    long long fracPart = scaled % static_cast<long long>(mult);
    int pos = 0;
    if (neg && (intPart > 0 || fracPart > 0) && pos < bufSize - 1) buf[pos++] = '-';
    char intBuf[32];
    myIntToStr(static_cast<int>(intPart), intBuf, 32);
    for (int i = 0; intBuf[i] != '\0' && pos < bufSize - 1; ++i) buf[pos++] = intBuf[i];
    if (decimals > 0 && pos < bufSize - 1) {
        buf[pos++] = '.';
        char fracRev[16];
        for (int i = decimals - 1; i >= 0; --i) { fracRev[i] = static_cast<char>('0' + (fracPart % 10)); fracPart /= 10; }
        for (int i = 0; i < decimals && pos < bufSize - 1; ++i) buf[pos++] = fracRev[i];
    }
    buf[pos] = '\0';
}

class MyString {
private:
    char* data;
    int len;
    int cap;

    void allocateAndCopy(const char* src, int length) {
        if (!src || length <= 0) {
            len = 0; cap = 16; data = new char[cap]; data[0] = '\0';
            return;
        }
        len = length;
        cap = (len + 1 > 16) ? (len + 1) : 16;
        data = new char[cap];
        for (int i = 0; i < len; ++i) data[i] = src[i];
        data[len] = '\0';
    }

    void ensureCapacity(int minCap) {
        if (minCap <= cap) return;
        int copyLen = (len > 0) ? len : 0;
        int newCap = (cap > 0) ? (cap * 2) : 16;
        if (newCap < minCap) newCap = minCap;
        if (newCap <= copyLen) newCap = copyLen + 1;
        char* next = new char[static_cast<unsigned long long>(newCap)];
        for (int i = 0; i < copyLen; ++i) next[i] = data[i];
        next[copyLen] = '\0';
        delete[] data;
        data = next;
        len = copyLen;
        cap = newCap;
    }

    void resetEmpty() { data = new char[16]; data[0] = '\0'; len = 0; cap = 16; }

public:
    MyString() { allocateAndCopy(nullptr, 0); }
    MyString(const char* s) { allocateAndCopy(s, s ? myStrLen(s) : 0); }
    MyString(const char* s, int count) {
        if (!s || count <= 0) { allocateAndCopy(nullptr, 0); return; }
        int maxLen = myStrLen(s);
        allocateAndCopy(s, (count < maxLen) ? count : maxLen);
    }
    MyString(const MyString& other) { allocateAndCopy(other.data, other.len); }
    MyString(MyString&& other) noexcept : data(other.data), len(other.len), cap(other.cap) { other.resetEmpty(); }
    ~MyString() { delete[] data; data = nullptr; len = 0; cap = 0; }

    MyString& operator=(const MyString& other) {
        if (this == &other) return *this;
        delete[] data;
        allocateAndCopy(other.data, other.len);
        return *this;
    }
    MyString& operator=(MyString&& other) noexcept {
        if (this == &other) return *this;
        delete[] data;
        data = other.data; len = other.len; cap = other.cap;
        other.resetEmpty();
        return *this;
    }
    MyString& operator=(const char* s) {
        if (s == data) return *this;
        char* oldData = data;
        allocateAndCopy(s, s ? myStrLen(s) : 0);
        delete[] oldData;
        return *this;
    }

    const char* c_str() const { return data ? data : ""; }
    int length() const { return len; }
    bool isEmpty() const { return len == 0; }
    void clear() { len = 0; if (data) data[0] = '\0'; }
    void pushBack(char c) { ensureCapacity(len + 2); data[len++] = c; data[len] = '\0'; }
    void popBack() { if (len > 0) data[--len] = '\0'; }

    void append(const char* s) {
        if (!s) return;
        int addLen = myStrLen(s);
        if (addLen == 0) return;
        ensureCapacity(len + addLen + 1);
        for (int i = 0; i < addLen; ++i) data[len + i] = s[i];
        len += addLen;
        data[len] = '\0';
    }
    void append(const MyString& other) { append(other.c_str()); }
    void appendInt(int v) { char buf[32]; myIntToStr(v, buf, 32); append(buf); }
    void appendDouble(double v, int decimals = 2) { char buf[48]; myDoubleToStr(v, decimals, buf, 48); append(buf); }

    MyString substr(int start, int count) const {
        if (start < 0) start = 0;
        if (start >= len || count <= 0) return MyString("");
        int avail = len - start;
        return MyString(data + start, (count < avail) ? count : avail);
    }

    MyString toLower() const {
        MyString out(*this);
        for (int i = 0; i < out.len; ++i) out.data[i] = myToLowerChar(out.data[i]);
        return out;
    }

    MyString trim() const {
        int start = 0, end = len - 1;
        while (start < len && myIsSpace(data[start])) ++start;
        while (end >= start && myIsSpace(data[end])) --end;
        return (end < start) ? MyString("") : substr(start, end - start + 1);
    }

    bool equals(const char* s) const { return myStrCmp(c_str(), s) == 0; }
    bool equals(const MyString& other) const { return len == other.len && myStrCmp(c_str(), other.c_str()) == 0; }
    bool equalsIgnoreCase(const char* s) const { return myStrCaseCmp(c_str(), s) == 0; }
    bool equalsIgnoreCase(const MyString& other) const { return len == other.len && myStrCaseCmp(c_str(), other.c_str()) == 0; }

    bool startsWith(const char* prefix) const {
        if (!prefix) return true;
        int pLen = myStrLen(prefix);
        if (pLen > len) return false;
        for (int i = 0; i < pLen; ++i) if (data[i] != prefix[i]) return false;
        return true;
    }
    bool startsWithIgnoreCase(const char* prefix) const {
        if (!prefix) return true;
        int pLen = myStrLen(prefix);
        if (pLen > len) return false;
        for (int i = 0; i < pLen; ++i) if (myToLowerChar(data[i]) != myToLowerChar(prefix[i])) return false;
        return true;
    }
    bool endsWith(const char* suffix) const {
        if (!suffix) return true;
        int sLen = myStrLen(suffix);
        if (sLen > len) return false;
        for (int i = 0; i < sLen; ++i) if (data[len - sLen + i] != suffix[i]) return false;
        return true;
    }
    int find(const char* needle, bool caseInsensitive = false) const {
        if (!needle) return -1;
        if (needle[0] == '\0') return 0;
        return (!data || len == 0) ? -1 : mySubstrFind(data, needle, caseInsensitive);
    }
    bool containsIgnoreCase(const char* needle) const { return find(needle, true) >= 0; }

    char operator[](int index) const { return (index < 0 || index >= len) ? '\0' : data[index]; }
    char& operator[](int index) { return data[index]; }
    bool operator==(const MyString& other) const { return equals(other); }
    bool operator!=(const MyString& other) const { return !equals(other); }
    bool operator==(const char* s) const { return equals(s); }
    bool operator!=(const char* s) const { return !equals(s); }
    bool operator<(const MyString& other) const { return myStrCmp(c_str(), other.c_str()) < 0; }
    MyString operator+(const MyString& other) const { MyString res(*this); res.append(other); return res; }
    MyString operator+(const char* s) const { MyString res(*this); res.append(s); return res; }
};

// Lightweight English suffix stemmer for words with len >= 4 and no digits.
// Handles -ies -> -y, -ing, -ed, -es (sibilants), and -s.
inline MyString myStemWord(const MyString& raw) {
    MyString w = raw.toLower();
    int n = w.length();
    if (n < 4) return w;
    for (int i = 0; i < n; ++i) {
        if (myIsDigit(w[i])) return w;
    }
    if (n >= 5 && w.endsWith("ies")) {
        return w.substr(0, n - 3) + "y";
    }
    if (n >= 6 && w.endsWith("ing")) {
        MyString stem = w.substr(0, n - 3);
        int sl = stem.length();
        if (sl >= 4 && stem[sl - 1] == stem[sl - 2] &&
            stem[sl - 1] != 'l' && stem[sl - 1] != 's' && stem[sl - 1] != 'z') {
            stem.popBack();
        }
        return stem;
    }
    if (n >= 5 && w.endsWith("ed")) {
        MyString stem = w.substr(0, n - 2);
        int sl = stem.length();
        if (sl >= 4 && stem[sl - 1] == stem[sl - 2] &&
            stem[sl - 1] != 'l' && stem[sl - 1] != 's' && stem[sl - 1] != 'z') {
            stem.popBack();
        }
        return stem;
    }
    if (n >= 5 && (w.endsWith("sses") || w.endsWith("shes") || w.endsWith("ches") ||
                   w.endsWith("xes") || w.endsWith("zes"))) {
        return w.substr(0, n - 2);
    }
    if (n >= 4 && w.endsWith("s") && !w.endsWith("ss") && !w.endsWith("us") && !w.endsWith("is")) {
        return w.substr(0, n - 1);
    }
    return w;
}

#endif // MY_STRING_H
