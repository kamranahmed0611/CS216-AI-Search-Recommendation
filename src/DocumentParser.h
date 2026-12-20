#ifndef DOCUMENT_PARSER_H
#define DOCUMENT_PARSER_H

#include "../modules/MyString.h"
#include "../modules/DynamicArray.h"
#include "../modules/DoublyLinkedList.h"
#include "../modules/AVLTree.h"
#include "../modules/HashTable.h"
#include "../modules/Trie.h"
#include "../modules/Graph.h"

struct PresetQuery {
    MyString category;
    MyString label;
    MyString categoryFilter;
    MyString query;

    PresetQuery() = default;
    PresetQuery(const MyString& cat, const MyString& lbl,
                const MyString& filter, const MyString& q)
        : category(cat), label(lbl), categoryFilter(filter), query(q) {}
};

struct CorpusStats {
    int totalDocs;
    int totalSentences;
    int totalWords;
    int uniqueVocab;
    int hashCollisions;
    int graphEdges;
    int avlHeight;
    int avlRotations;
    double parseTimeMs;
    double graphBuildMs;

    CorpusStats()
        : totalDocs(0), totalSentences(0), totalWords(0), uniqueVocab(0),
          hashCollisions(0), graphEdges(0), avlHeight(0), avlRotations(0),
          parseTimeMs(0.0), graphBuildMs(0.0) {}
};

class DocumentParser {
public:
    static bool loadStopwords(const MyString& path, StopwordSet& outStopwords);
    static bool loadPresetQueries(const MyString& path, DynamicArray<PresetQuery>& outPresets);

    static bool ingestDirectory(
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
        CorpusStats& outStats);
};

#endif // DOCUMENT_PARSER_H
