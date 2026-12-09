#ifndef MY_STRING_H
#define MY_STRING_H

// ============================================================================
// MyString.h — Manual Heap String, Character Utilities & English Stemmer
// ----------------------------------------------------------------------------
// Role in Project: Foundational linear text container providing deep-copy/move
//   ownership, manual numeric parsing/formatting, case-insensitive matching,
//   and a Porter-lite suffix stemmer for NLP normalization (zero STL).
// Complexity: O(N) copy/search, O(1) amortized pushBack via 2x growth.
// ============================================================================

inline int myStrLen(const char* s) {
    if (!s) return 0;
    int n = 0;
    while (s[n] != '\0') ++n;
    return n;
}

inline char myToLowerChar(char c) {
    if (c >= 'A' && c <= 'Z') return static_cast<char>(c + ('a' - 'A'));
    return c;
}

inline char myToUpperChar(char c) {
    if (c >= 'a' && c <= 'z') return static_cast<char>(c - ('a' - 'A'));
    return c;
}

inline bool myIsAlpha(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

inline bool myIsDigit(char c) {
    return (c >= '0' && c <= '9');
}

inline bool myIsAlphaNum(char c) {
    return myIsAlpha(c) || myIsDigit(c);
}

inline bool myIsSpace(char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f';
}

inline int myStrCmp(const char* a, const char* b) {
    if (!a && !b) return 0;
    if (!a) return -1;
    if (!b) return 1;
    int i = 0;
    while (a[i] != '\0' && b[i] != '\0') {
        if (a[i] != b[i]) {
            return static_cast<unsigned char>(a[i]) - static_cast<unsigned char>(b[i]);
        }
        ++i;
    }
    return static_cast<unsigned char>(a[i]) - static_cast<unsigned char>(b[i]);
}

inline int myStrCaseCmp(const char* a, const char* b) {
    if (!a && !b) return 0;
    if (!a) return -1;
    if (!b) return 1;
    int i = 0;
    while (a[i] != '\0' && b[i] != '\0') {
        char ca = myToLowerChar(a[i]);
        char cb = myToLowerChar(b[i]);
        if (ca != cb) {
            return static_cast<unsigned char>(ca) - static_cast<unsigned char>(cb);
        }
        ++i;
    }
    return static_cast<unsigned char>(myToLowerChar(a[i])) -
           static_cast<unsigned char>(myToLowerChar(b[i]));
}

inline int mySubstrFind(const char* haystack, const char* needle, bool caseInsensitive = true) {
    if (!haystack || !needle) return -1;
    int hLen = myStrLen(haystack);
    int nLen = myStrLen(needle);
    if (nLen == 0) return 0;
    if (nLen > hLen) return -1;

    for (int i = 0; i <= hLen - nLen; ++i) {
        bool match = true;
        for (int j = 0; j < nLen; ++j) {
            char hc = caseInsensitive ? myToLowerChar(haystack[i + j]) : haystack[i + j];
            char nc = caseInsensitive ? myToLowerChar(needle[j]) : needle[j];
            if (hc != nc) {
                match = false;
                break;
            }
        }
        if (match) return i;
    }
    return -1;
}

inline int myParseInt(const char* s, int defaultVal = 0) {
    if (!s) return defaultVal;
    int i = 0;
    while (s[i] != '\0' && myIsSpace(s[i])) ++i;
    if (s[i] == '\0') return defaultVal;

    int sign = 1;
    if (s[i] == '-') {
        sign = -1;
        ++i;
    } else if (s[i] == '+') {
        ++i;
    }
    if (!myIsDigit(s[i])) return defaultVal;

    long long val = 0;
    while (myIsDigit(s[i])) {
        val = val * 10 + (s[i] - '0');
        ++i;
    }
    return static_cast<int>(val * sign);
}

inline void myIntToStr(int val, char* buf, int bufSize) {
    if (!buf || bufSize <= 1) return;
    if (val == 0) {
        buf[0] = '0';
        buf[1] = '\0';
        return;
    }
    bool neg = (val < 0);
    unsigned int uval = neg ? static_cast<unsigned int>(-(val + 1)) + 1u
                            : static_cast<unsigned int>(val);
    char rev[32];
    int idx = 0;
    while (uval > 0 && idx < 30) {
        rev[idx++] = static_cast<char>('0' + (uval % 10));
        uval /= 10;
    }
    int out = 0;
    if (neg && out < bufSize - 1) buf[out++] = '-';
    for (int j = idx - 1; j >= 0 && out < bufSize - 1; --j) {
        buf[out++] = rev[j];
    }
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
    if (neg && (intPart > 0 || fracPart > 0) && pos < bufSize - 1) {
        buf[pos++] = '-';
    }

    char intBuf[32];
    myIntToStr(static_cast<int>(intPart), intBuf, 32);
    for (int i = 0; intBuf[i] != '\0' && pos < bufSize - 1; ++i) {
        buf[pos++] = intBuf[i];
    }

    if (decimals > 0 && pos < bufSize - 1) {
        buf[pos++] = '.';
        char fracRev[16];
        for (int i = decimals - 1; i >= 0; --i) {
            fracRev[i] = static_cast<char>('0' + (fracPart % 10));
            fracPart /= 10;
        }
        for (int i = 0; i < decimals && pos < bufSize - 1; ++i) {
            buf[pos++] = fracRev[i];
        }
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
            len = 0;
            cap = 16;
            data = new char[cap];
            data[0] = '\0';
            return;
        }
        len = length;
        cap = (len + 1 > 16) ? (len + 1) : 16;
        data = new char[cap];
        for (int i = 0; i < len; ++i) {
            data[i] = src[i];
        }
        data[len] = '\0';
    }

    void ensureCapacity(int minCap) {
        if (minCap <= cap) return;
        if (len < 0) len = 0;
        int newCap = (cap > 0) ? (cap * 2) : 16;
        if (newCap < minCap) newCap = minCap;
        if (newCap <= len) newCap = len + 1;
        char* next = new char[static_cast<unsigned long long>(newCap)];
        for (int i = 0; i < len; ++i) {
            next[i] = data[i];
        }
        next[len] = '\0';
        delete[] data;
        data = next;
        cap = newCap;
    }

public:
    MyString() {
        allocateAndCopy(nullptr, 0);
    }

    MyString(const char* s) {
        if (!s) {
            allocateAndCopy(nullptr, 0);
        } else {
            allocateAndCopy(s, myStrLen(s));
        }
    }

    MyString(const char* s, int count) {
        if (!s || count <= 0) {
            allocateAndCopy(nullptr, 0);
        } else {
            int maxLen = myStrLen(s);
            int actual = (count < maxLen) ? count : maxLen;
            allocateAndCopy(s, actual);
        }
    }

    MyString(const MyString& other) {
        allocateAndCopy(other.data, other.len);
    }

    MyString(MyString&& other) noexcept
        : data(other.data), len(other.len), cap(other.cap) {
        other.data = new char[16];
        other.data[0] = '\0';
        other.len = 0;
        other.cap = 16;
    }

    ~MyString() {
        delete[] data;
        data = nullptr;
        len = 0;
        cap = 0;
    }

    MyString& operator=(const MyString& other) {
        if (this == &other) return *this;
        delete[] data;
        allocateAndCopy(other.data, other.len);
        return *this;
    }

    MyString& operator=(MyString&& other) noexcept {
        if (this == &other) return *this;
        delete[] data;
        data = other.data;
        len = other.len;
        cap = other.cap;
        other.data = new char[16];
        other.data[0] = '\0';
        other.len = 0;
        other.cap = 16;
        return *this;
    }

    MyString& operator=(const char* s) {
        delete[] data;
        if (!s) {
            allocateAndCopy("", 0);
        } else {
            allocateAndCopy(s, myStrLen(s));
        }
        return *this;
    }

    const char* c_str() const { return data ? data : ""; }
    int length() const { return len; }
    bool isEmpty() const { return len == 0; }

    void clear() {
        len = 0;
        if (data) data[0] = '\0';
    }

    void pushBack(char c) {
        ensureCapacity(len + 2);
        data[len++] = c;
        data[len] = '\0';
    }

    void popBack() {
        if (len > 0) {
            --len;
            data[len] = '\0';
        }
    }

    void append(const char* s) {
        if (!s) return;
        int addLen = myStrLen(s);
        if (addLen == 0) return;
        ensureCapacity(len + addLen + 1);
        for (int i = 0; i < addLen; ++i) {
            data[len + i] = s[i];
        }
        len += addLen;
        data[len] = '\0';
    }

    void append(const MyString& other) {
        append(other.c_str());
    }

    void appendInt(int v) {
        char buf[32];
        myIntToStr(v, buf, 32);
        append(buf);
    }

    void appendDouble(double v, int decimals = 2) {
        char buf[48];
        myDoubleToStr(v, decimals, buf, 48);
        append(buf);
    }

    MyString substr(int start, int count) const {
        if (start < 0) start = 0;
        if (start >= len || count <= 0) return MyString("");
        int avail = len - start;
        int actual = (count < avail) ? count : avail;
        return MyString(data + start, actual);
    }

    MyString toLower() const {
        MyString out(*this);
        for (int i = 0; i < out.len; ++i) {
            out.data[i] = myToLowerChar(out.data[i]);
        }
        return out;
    }

    MyString trim() const {
        int start = 0;
        while (start < len && myIsSpace(data[start])) ++start;
        int end = len - 1;
        while (end >= start && myIsSpace(data[end])) --end;
        if (end < start) return MyString("");
        return substr(start, end - start + 1);
    }

    bool equals(const char* s) const {
        return myStrCmp(c_str(), s) == 0;
    }

    bool equals(const MyString& other) const {
        if (len != other.len) return false;
        return myStrCmp(c_str(), other.c_str()) == 0;
    }

    bool equalsIgnoreCase(const char* s) const {
        return myStrCaseCmp(c_str(), s) == 0;
    }

    bool equalsIgnoreCase(const MyString& other) const {
        if (len != other.len) return false;
        return myStrCaseCmp(c_str(), other.c_str()) == 0;
    }

    bool startsWith(const char* prefix) const {
        if (!prefix) return true;
        int pLen = myStrLen(prefix);
        if (pLen > len) return false;
        for (int i = 0; i < pLen; ++i) {
            if (data[i] != prefix[i]) return false;
        }
        return true;
    }

    bool startsWithIgnoreCase(const char* prefix) const {
        if (!prefix) return true;
        int pLen = myStrLen(prefix);
        if (pLen > len) return false;
        for (int i = 0; i < pLen; ++i) {
            if (myToLowerChar(data[i]) != myToLowerChar(prefix[i])) return false;
        }
        return true;
    }

    int find(const char* needle, bool caseInsensitive = false) const {
        if (!data || !needle || len == 0) return -1;
        return mySubstrFind(data, needle, caseInsensitive);
    }

    int findFrom(const char* needle, int startPos, bool caseInsensitive = false) const {
        if (!data || !needle || startPos < 0 || startPos >= len) return -1;
        int rel = mySubstrFind(data + startPos, needle, caseInsensitive);
        return (rel >= 0) ? (startPos + rel) : -1;
    }

    bool containsIgnoreCase(const char* needle) const {
        if (!data || !needle || len == 0) return false;
        return mySubstrFind(data, needle, true) >= 0;
    }

    char operator[](int index) const {
        if (index < 0 || index >= len) return '\0';
        return data[index];
    }

    char& operator[](int index) {
        return data[index];
    }

    bool operator==(const MyString& other) const { return equals(other); }
    bool operator!=(const MyString& other) const { return !equals(other); }
    bool operator==(const char* s) const { return equals(s); }
    bool operator!=(const char* s) const { return !equals(s); }
    bool operator<(const MyString& other) const { return myStrCmp(c_str(), other.c_str()) < 0; }

    bool endsWith(const char* suffix) const {
        if (!suffix) return true;
        int sLen = myStrLen(suffix);
        if (sLen > len) return false;
        for (int i = 0; i < sLen; ++i) {
            if (data[len - sLen + i] != suffix[i]) return false;
        }
        return true;
    }

    MyString operator+(const MyString& other) const {
        MyString res(*this);
        res.append(other);
        return res;
    }

    MyString operator+(const char* s) const {
        MyString res(*this);
        res.append(s);
        return res;
    }
};

// Porter-lite manual English stemmer with silent-'e' normalization
// (no STL, skips tokens containing digits)
inline MyString myStemToken(const MyString& raw) {
    MyString w = raw.toLower().trim();
    int n = w.length();
    if (n <= 3) return w;
    for (int i = 0; i < n; ++i) {
        if (myIsDigit(w[i])) return w; // Do not stem team/meeting codes or numbers
    }

    // Explicit "use"/"used"/"using" unification (length 3, indexed by TranscriptParser)
    if (w.equals("use") || w.equals("used") || w.equals("using")) {
        return MyString("use");
    }

    // Step 3: Suffix stripping BEFORE silent-'e' normalization
    MyString s = w;
    if (n > 4 && w.endsWith("ies")) {
        s = w.substr(0, n - 3) + "y";
    } else if (n > 4 && w.endsWith("ied")) {
        s = w.substr(0, n - 3) + "y";
    } else if (n > 5 && w.endsWith("ying")) {
        s = w.substr(0, n - 4) + "y";
    } else if (n > 5 && w.endsWith("ing")) {
        MyString base = w.substr(0, n - 3);
        int bn = base.length();
        if (bn >= 3 && base[bn - 1] == base[bn - 2] &&
            base[bn - 1] != 'l' && base[bn - 1] != 's') {
            base = base.substr(0, bn - 1);
        }
        s = base;
    } else if (n > 4 && w.endsWith("ed")) {
        MyString base = w.substr(0, n - 2);
        int bn = base.length();
        if (bn >= 3 && base[bn - 1] == base[bn - 2] &&
            base[bn - 1] != 'l' && base[bn - 1] != 's') {
            base = base.substr(0, bn - 1);
        }
        s = base;
    } else if (n > 4 && (w.endsWith("ches") || w.endsWith("shes") ||
                         w.endsWith("sses") || w.endsWith("xes"))) {
        s = w.substr(0, n - 2);
    } else if (n > 3 && w.endsWith("s") && !w.endsWith("ss") && !w.endsWith("us") && !w.endsWith("is")) {
        s = w.substr(0, n - 1);
    }

    // Step 4: Silent-'e' normalization on stem s (guarding vowel+e, -le, and wh/th words)
    int sn = s.length();
    if (sn >= 5 && s.endsWith("e")) {
        if (!s.equals("where") && !s.equals("there") &&
            !s.equals("these") && !s.equals("those")) {
            char prev = s[sn - 2];
            if (prev != 'a' && prev != 'e' && prev != 'i' &&
                prev != 'o' && prev != 'u' && prev != 'l') {
                s = s.substr(0, sn - 1);
            }
        }
    }
    return s;
}

#endif // MY_STRING_H
