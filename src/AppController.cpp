// AppController.cpp - Main engine coordinator connecting all 7 custom data structures.
// Handles corpus loading, Trie autocomplete, BM25 search, Stack back-navigation,
// HistoryList replay, AVL library browsing, Graph BFS/Dijkstra, and VoiceEngine.

#include "AppController.h"
#include "SystemUtils.h"

HistoryEntry::HistoryEntry()
    : query(""), categoryFilter("All"), readerDocIdx(-1), highlightSentenceId(-1) {}

HistoryEntry::HistoryEntry(const MyString& q, const MyString& cat, int docIdx, int sentId)
    : query(q), categoryFilter(cat), readerDocIdx(docIdx), highlightSentenceId(sentId) {}

AppController::AppController()
    : dataDir("data"), stopwords(1031), sentenceLookup(128), index(8191),
      categoryTable(31), categories(8), presets(16), sortedDocs(64),
      cachedHistory(32), currentQuery(""), activeCategory("All"),
      currentResults(12), readerDocIdx(-1), readerHighlightId(-1),
      readerSentences(32), activeGraphDocIdx(-1), customGraphTargetIdx(-1),
      graphRecs(8), dijkstraTrail(8), lastDijkstraDist(-1.0),
      lastTrieMs(0.0), lastSearchMs(0.0), lastGraphMs(0.0), lastReloadMs(0.0),
      initialized(false) {}

AppController::~AppController() {
    voice.shutdown();
}

bool AppController::initialize(const MyString& baseDataDir) {
    dataDir = baseDataDir;
    double t0 = SysUtil::qpcNowMs();

    DocumentParser::loadStopwords(dataDir + MyString("/stopwords.txt"), stopwords);
    DocumentParser::loadPresetQueries(dataDir + MyString("/test_queries.txt"), presets);

    initialized = DocumentParser::ingestDirectory(
        dataDir + MyString("/docs"), stopwords, sentences, sentenceLookup,
        index, categoryTable, trie, avlTree, graph, categories, stats);

    sortedDocs.clear();
    avlTree.collectInOrder(sortedDocs);
    lastReloadMs = SysUtil::qpcNowMs() - t0;

    voice.init();

    if (initialized && graph.getNodeCount() > 0) {
        openDocument(0, -1);
    }
    return initialized;
}

bool AppController::reloadCorpus() {
    voice.stop();
    double t0 = SysUtil::qpcNowMs();

    // Clear any state holding SentenceNode* pointers or doc indices before re-ingesting
    currentResults.clear();
    currentAnswer = ExtractiveAnswer();
    lastDiag = SearchDiagnostics();
    backHistory.clear();
    readerDocIdx = -1;
    readerHighlightId = -1;
    readerSentences.clear();
    activeGraphDocIdx = -1;
    customGraphTargetIdx = -1;
    graphRecs.clear();
    dijkstraTrail.clear();
    lastDijkstraDist = -1.0;

    DocumentParser::loadStopwords(dataDir + MyString("/stopwords.txt"), stopwords);
    DocumentParser::loadPresetQueries(dataDir + MyString("/test_queries.txt"), presets);

    bool ok = DocumentParser::ingestDirectory(
        dataDir + MyString("/docs"), stopwords, sentences, sentenceLookup,
        index, categoryTable, trie, avlTree, graph, categories, stats);

    initialized = ok;
    sortedDocs.clear();
    avlTree.collectInOrder(sortedDocs);
    lastReloadMs = SysUtil::qpcNowMs() - t0;

    if (!ok) {
        return false;
    }

    if (!currentQuery.isEmpty()) {
        MyString savedQuery = currentQuery;
        MyString savedCat = activeCategory;
        executeSearch(savedQuery, savedCat, false);
    } else if (graph.getNodeCount() > 0) {
        openDocument(0, -1);
    }
    return true;
}

void AppController::update() {
    voice.update();
}

void AppController::getAutocomplete(const MyString& fullInput,
                                    DynamicArray<MyString>& outSuggestions,
                                    MyString& outLastWord) {
    outSuggestions.clear();
    outLastWord.clear();
    int end = fullInput.length() - 1;
    if (end < 0 || !myIsAlphaNum(fullInput[end])) return;

    int start = end;
    while (start > 0 && myIsAlphaNum(fullInput[start - 1])) --start;
    outLastWord = fullInput.substr(start, end - start + 1).toLower();
    if (outLastWord.isEmpty()) return;

    double t0 = SysUtil::qpcNowMs();
    trie.getSuggestions(outLastWord, outSuggestions, 6);
    lastTrieMs = SysUtil::qpcNowMs() - t0;
}

void AppController::updateGraphForDoc(int docIdx) {
    activeGraphDocIdx = docIdx;
    graphRecs.clear();
    dijkstraTrail.clear();
    lastDijkstraDist = -1.0;
    if (docIdx < 0 || docIdx >= graph.getNodeCount()) return;

    double g0 = SysUtil::qpcNowMs();
    graph.bfsRecommend(docIdx, 6, graphRecs);

    int pathTarget = customGraphTargetIdx;
    if (pathTarget < 0 || pathTarget >= graph.getNodeCount() || pathTarget == docIdx) {
        pathTarget = -1;
        const DocNode& srcNode = graph.getNode(docIdx);
        for (int i = 0; i < graphRecs.size(); ++i) {
            if (!graphRecs[i].category.equalsIgnoreCase(srcNode.category)) {
                pathTarget = graphRecs[i].docIdx;
                break;
            }
        }
        if (pathTarget < 0 && !graphRecs.isEmpty()) {
            pathTarget = graphRecs[0].docIdx;
        }
    }

    if (pathTarget >= 0) {
        lastDijkstraDist = graph.dijkstraPath(docIdx, pathTarget, dijkstraTrail);
    }
    lastGraphMs = SysUtil::qpcNowMs() - g0;
}

void AppController::executeSearch(const MyString& query,
                                  const MyString& categoryFilter,
                                  bool pushHistory) {
    voice.stop();
    MyString trimmed = query.trim();
    if (trimmed.isEmpty()) {
        currentQuery.clear();
        currentResults.clear();
        currentAnswer = ExtractiveAnswer();
        lastDiag = SearchDiagnostics();
        return;
    }

    MyString nextCat = categoryFilter.isEmpty() ? MyString("All") : categoryFilter;
    bool sameQueryAndCat = !currentQuery.isEmpty() &&
                           currentQuery.equalsIgnoreCase(trimmed) &&
                           activeCategory.equalsIgnoreCase(nextCat);

    if (pushHistory && !currentQuery.isEmpty() && !sameQueryAndCat) {
        backHistory.push(HistoryEntry(currentQuery, activeCategory, readerDocIdx, readerHighlightId));
    }

    currentQuery = trimmed;
    activeCategory = nextCat;

    double avgdl = (stats.totalSentences > 0)
        ? static_cast<double>(stats.totalWords) / static_cast<double>(stats.totalSentences)
        : 18.0;

    double t0 = SysUtil::qpcNowMs();
    BM25Ranker::search(currentQuery, activeCategory, 8, index, stopwords,
                       stats.totalSentences, avgdl, currentResults, lastDiag, &categoryTable);
    BM25Ranker::buildExtractiveAnswer(currentQuery, currentResults, sentences, currentAnswer);
    lastSearchMs = SysUtil::qpcNowMs() - t0;

    if (pushHistory && !sameQueryAndCat) {
        MyString topDocTitle = (!currentResults.isEmpty() && currentResults[0].sentence != nullptr)
            ? currentResults[0].sentence->docTitle
            : MyString("No matches");
        queryHistory.appendRecord(
            QueryHistoryItem(currentQuery, activeCategory, currentResults.size(), topDocTitle, lastSearchMs));
        queryHistory.collectNewestFirst(cachedHistory);
    }

    customGraphTargetIdx = -1;
    if (!currentAnswer.citations.isEmpty() && currentAnswer.citations[0].sentence != nullptr) {
        openDocument(currentAnswer.citations[0].docIdx,
                     currentAnswer.citations[0].sentence->sentenceId);
    } else if (!currentResults.isEmpty() && currentResults[0].sentence != nullptr) {
        openDocument(currentResults[0].sentence->docIdx,
                     currentResults[0].sentence->sentenceId);
    } else {
        readerDocIdx = -1;
        readerHighlightId = -1;
        readerSentences.clear();
        graphRecs.clear();
    }
}

void AppController::openDocument(int docIdx, int highlightSentenceId) {
    if (docIdx < 0 || docIdx >= graph.getNodeCount()) return;
    readerDocIdx = docIdx;
    readerHighlightId = highlightSentenceId;
    readerSentences.clear();
    sentences.getDocumentSentences(docIdx, readerSentences);
    customGraphTargetIdx = -1;
    updateGraphForDoc(docIdx);
}

void AppController::selectCitation(int citeIdx) {
    if (citeIdx < 0 || citeIdx >= currentAnswer.citations.size()) return;
    const Citation& c = currentAnswer.citations[citeIdx];
    int sentId = (c.sentence != nullptr) ? c.sentence->sentenceId : -1;
    openDocument(c.docIdx, sentId);
}

bool AppController::goBack() {
    HistoryEntry prev;
    if (!backHistory.pop(prev)) return false;
    executeSearch(prev.query, prev.categoryFilter, false);
    if (prev.readerDocIdx >= 0 && prev.readerDocIdx < graph.getNodeCount()) {
        openDocument(prev.readerDocIdx, prev.highlightSentenceId);
    }
    return true;
}

void AppController::replayHistory(const QueryHistoryItem& item) {
    if (item.query.isEmpty()) return;
    executeSearch(item.query, item.category, true);
}

void AppController::jumpToGraphNode(int docIdx) {
    if (docIdx < 0 || docIdx >= graph.getNodeCount()) return;
    customGraphTargetIdx = -1;
    updateGraphForDoc(docIdx);
}

void AppController::setCustomGraphTarget(int targetDocIdx) {
    customGraphTargetIdx = targetDocIdx;
    if (activeGraphDocIdx >= 0) {
        updateGraphForDoc(activeGraphDocIdx);
    }
}

void AppController::speakAnswer() {
    if (currentAnswer.hasAnswer && !currentAnswer.answerText.isEmpty()) {
        voice.speakText(currentAnswer.answerText);
    }
}

void AppController::stopSpeaking() {
    voice.stop();
}
