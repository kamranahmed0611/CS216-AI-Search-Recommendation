// DocumentParser.cpp - Reads stopwords, preset queries, and data/docs/*.txt via Win32 API.
// Populates DoublyLinkedList (single owner of sentences), InvertedIndex,
// CategoryIndexTable, Trie, AVLTree, and WeightedGraph edges on startup or reload.

#include "DocumentParser.h"
#include "SystemUtils.h"
#include "../modules/BM25Ranker.h"
#include "../modules/Heap.h"
#include <fstream>

namespace {

MyString defaultTitleFromFilename(const MyString& filename) {
    MyString base = filename.trim();
    int dot = base.find(".txt", true);
    if (dot > 0) base = base.substr(0, dot);
    MyString out;
    bool capNext = true;
    for (int i = 0; i < base.length(); ++i) {
        char c = base[i];
        if (c == '_' || c == '-') {
            out.pushBack(' ');
            capNext = true;
        } else {
            out.pushBack(capNext ? myToUpperChar(c) : c);
            capNext = false;
        }
    }
    return out.trim();
}

bool matchHeader(const MyString& line, const char* key, MyString& outVal) {
    if (!line.startsWithIgnoreCase(key)) return false;
    int kLen = myStrLen(key);
    outVal = line.substr(kLen, line.length() - kLen).trim();
    return true;
}

void splitIntoSentences(const MyString& paragraph, DynamicArray<MyString>& outRaw) {
    int n = paragraph.length();
    int start = 0;
    for (int i = 0; i < n; ++i) {
        char c = paragraph[i];
        bool isEndPunct = (c == '.' || c == '?' || c == '!');
        if (!isEndPunct) continue;
        bool atBoundary = (i + 1 >= n) || myIsSpace(paragraph[i + 1]);
        if (!atBoundary) continue;
        // Avoid splitting on decimals like "3.14"
        if (c == '.' && i > 0 && i + 1 < n && myIsDigit(paragraph[i - 1]) && myIsDigit(paragraph[i + 1])) {
            continue;
        }
        MyString piece = paragraph.substr(start, i - start + 1).trim();
        if (!piece.isEmpty()) outRaw.pushBack(piece);
        start = i + 1;
        while (start < n && myIsSpace(paragraph[start])) ++start;
        i = start - 1;
    }
    if (start < n) {
        MyString tail = paragraph.substr(start, n - start).trim();
        if (!tail.isEmpty()) outRaw.pushBack(tail);
    }
}

void mergeTinyFragments(const DynamicArray<MyString>& raw, DynamicArray<MyString>& outClean) {
    outClean.clear();
    MyString pending;
    for (int i = 0; i < raw.size(); ++i) {
        MyString cur = raw[i];
        if (!pending.isEmpty()) {
            pending.pushBack(' ');
            pending.append(cur);
            cur = pending;
            pending.clear();
        }
        if (cur.length() < 20) {
            if (!outClean.isEmpty()) {
                outClean[outClean.size() - 1].pushBack(' ');
                outClean[outClean.size() - 1].append(cur);
            } else {
                pending = cur;
            }
        } else {
            outClean.pushBack(cur);
        }
    }
    if (!pending.isEmpty()) {
        if (!outClean.isEmpty()) {
            outClean[outClean.size() - 1].pushBack(' ');
            outClean[outClean.size() - 1].append(pending);
        } else {
            outClean.pushBack(pending);
        }
    }
}

bool containsCategoryIgnoreCase(const DynamicArray<MyString>& cats, const MyString& target) {
    for (int i = 0; i < cats.size(); ++i) {
        if (cats[i].equalsIgnoreCase(target)) return true;
    }
    return false;
}

} // namespace

bool DocumentParser::loadStopwords(const MyString& path, StopwordSet& outStopwords) {
    outStopwords.clear();
    std::ifstream in(path.c_str());
    if (!in.is_open()) return false;
    MyString line;
    while (SysUtil::readStreamLine(in, line)) {
        MyString w = line.trim().toLower();
        if (!w.isEmpty() && w[0] != '#') outStopwords.insert(w);
    }
    return true;
}

bool DocumentParser::loadPresetQueries(const MyString& path, DynamicArray<PresetQuery>& outPresets) {
    outPresets.clear();
    std::ifstream in(path.c_str());
    if (!in.is_open()) return false;
    MyString line;
    while (SysUtil::readStreamLine(in, line)) {
        MyString trimmed = line.trim();
        if (trimmed.isEmpty() || trimmed[0] == '#') continue;
        int p[4] = { -1, -1, -1, -1 };
        int cnt = 0;
        for (int i = 0; i < trimmed.length() && cnt < 4; ++i) {
            if (trimmed[i] == '|') p[cnt++] = i;
        }
        if (cnt >= 3) {
            MyString cat = trimmed.substr(0, p[0]).trim();
            MyString lbl = trimmed.substr(p[0] + 1, p[1] - p[0] - 1).trim();
            MyString flt = trimmed.substr(p[1] + 1, p[2] - p[1] - 1).trim();
            MyString q   = trimmed.substr(p[2] + 1, trimmed.length() - p[2] - 1).trim();
            if (!lbl.isEmpty() && !q.isEmpty()) outPresets.pushBack(PresetQuery(cat, lbl, flt, q));
        } else if (cnt == 2) {
            MyString lbl = trimmed.substr(0, p[0]).trim();
            MyString flt = trimmed.substr(p[0] + 1, p[1] - p[0] - 1).trim();
            MyString q   = trimmed.substr(p[1] + 1, trimmed.length() - p[1] - 1).trim();
            if (!lbl.isEmpty() && !q.isEmpty()) {
                outPresets.pushBack(PresetQuery(MyString("General"), lbl, flt, q));
            }
        }
    }
    return true;
}

bool DocumentParser::ingestDirectory(
    const MyString& docsDir,
    const StopwordSet& stopwords,
    DoublyLinkedList& outSentences,
    DynamicArray<SentenceNode*>& outLookup,
    InvertedIndex& outIndex,
    CategoryIndexTable& outCatTable,
    Trie& outTrie,
    AVLTree& outAvl,
    WeightedGraph& outGraph,
    DynamicArray<MyString>& outCategories,
    CorpusStats& outStats) {

    double t0 = SysUtil::qpcNowMs();
    outSentences.clear();
    outLookup.clear();
    outIndex.clear();
    outCatTable.clear();
    outTrie.clear();
    outAvl.clear();
    outGraph.clear();
    outCategories.clear();
    outStats = CorpusStats();

    MyString pattern(docsDir);
    if (!pattern.isEmpty() && pattern[pattern.length() - 1] != '/' &&
        pattern[pattern.length() - 1] != '\\') {
        pattern.pushBack('/');
    }
    pattern.append("*.txt");

    DynamicArray<MyString> filenames(64);
    WIN32_FIND_DATAA fd;
    HANDLE hFind = FindFirstFileA(pattern.c_str(), &fd);
    if (hFind == INVALID_HANDLE_VALUE) return false;
    do {
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
            filenames.pushBack(MyString(fd.cFileName));
        }
    } while (FindNextFileA(hFind, &fd) != 0);
    FindClose(hFind);

    if (filenames.isEmpty()) return false;
    manualHeapSortAsc(filenames);

    outLookup.reserve(filenames.size() * 12);
    DynamicArray<MyString> rawSents(32);
    DynamicArray<MyString> cleanSents(32);
    DynamicArray<MyString> tokens(64);

    for (int fIdx = 0; fIdx < filenames.size(); ++fIdx) {
        MyString fullPath(docsDir);
        if (!fullPath.isEmpty() && fullPath[fullPath.length() - 1] != '/' &&
            fullPath[fullPath.length() - 1] != '\\') {
            fullPath.pushBack('/');
        }
        fullPath.append(filenames[fIdx]);

        std::ifstream fin(fullPath.c_str());
        if (!fin.is_open()) continue;

        MyString title = defaultTitleFromFilename(filenames[fIdx]);
        MyString author("Unknown Author");
        MyString source("Local Document");
        MyString category("General");
        MyString url("");
        int year = 2025;

        bool inHeader = true;
        MyString line;
        rawSents.clear();

        while (SysUtil::readStreamLine(fin, line)) {
            MyString trimmed = line.trim();
            if (inHeader) {
                if (trimmed.isEmpty()) {
                    inHeader = false;
                    continue;
                }
                MyString val;
                if (matchHeader(trimmed, "Title:", val)) {
                    if (!val.isEmpty()) title = val;
                    continue;
                } else if (matchHeader(trimmed, "Author:", val)) {
                    if (!val.isEmpty()) author = val;
                    continue;
                } else if (matchHeader(trimmed, "Source:", val)) {
                    if (!val.isEmpty()) source = val;
                    continue;
                } else if (matchHeader(trimmed, "Year:", val)) {
                    int parsedYear = myParseInt(val.c_str(), 0);
                    if (parsedYear > 0) year = parsedYear;
                    continue;
                } else if (matchHeader(trimmed, "Category:", val)) {
                    if (!val.isEmpty()) category = val;
                    continue;
                } else if (matchHeader(trimmed, "URL:", val)) {
                    url = val;
                    continue;
                } else {
                    inHeader = false;
                }
            }
            if (!trimmed.isEmpty()) {
                splitIntoSentences(trimmed, rawSents);
            }
        }
        fin.close();

        mergeTinyFragments(rawSents, cleanSents);
        if (cleanSents.isEmpty()) continue;

        if (!containsCategoryIgnoreCase(outCategories, category)) {
            outCategories.pushBack(category);
        }

        int docIdx = outGraph.addDocument(title, author, source, year, category, url);
        int docSentCount = 0;

        for (int s = 0; s < cleanSents.size(); ++s) {
            const MyString& sentText = cleanSents[s];
            tokenizeWords(sentText, tokens);
            outStats.totalWords += tokens.size();

            SentenceNode* node = outSentences.appendSentence(
                docIdx, title, author, source, year, category, url, sentText, tokens.size());
            outLookup.pushBack(node);
            outCatTable.addSentence(node);
            outGraph.incrementDocSentences(docIdx);
            ++docSentCount;

            for (int t = 0; t < tokens.size(); ++t) {
                const MyString& tok = tokens[t];
                if (tok.length() < 2 || stopwords.contains(tok)) continue;
                outIndex.addOccurrence(tok, node);
                outCatTable.addTermOccurrence(category, tok, node);
                outTrie.insert(tok, 1);

                MyString stem = myStemWord(tok);
                if (stem.length() >= 2 && !stem.equals(tok) && !stopwords.contains(stem)) {
                    outIndex.addOccurrence(stem, node);
                    outCatTable.addTermOccurrence(category, stem, node);
                }
            }
        }

        outAvl.insert(DocSummary(docIdx, title, author, source, year, category, url, docSentCount));
    }

    manualHeapSortAsc(outCategories);
    outStats.parseTimeMs = SysUtil::qpcNowMs() - t0;

    double g0 = SysUtil::qpcNowMs();
    outGraph.buildSemanticEdges(outIndex, outSentences.size(), 6);
    outStats.graphBuildMs   = SysUtil::qpcNowMs() - g0;
    outStats.totalDocs      = outGraph.getNodeCount();
    outStats.totalSentences = outSentences.size();
    outStats.uniqueVocab    = outTrie.getUniqueWordCount();
    outStats.hashCollisions = outIndex.getCollisionCount();
    outStats.graphEdges     = outGraph.getEdgeCount();
    outStats.avlHeight      = outAvl.getHeight();
    outStats.avlRotations   = outAvl.getRotationCount();
    return outSentences.size() > 0;
}
