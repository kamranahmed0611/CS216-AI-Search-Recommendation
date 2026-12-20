#ifndef GRAPH_H
#define GRAPH_H

#include <cmath>
#include "MyString.h"
#include "DynamicArray.h"
#include "Queue.h"
#include "Heap.h"
#include "HashTable.h"

// ============================================================================
// Graph.h — Weighted Semantic Document Knowledge Graph (Non-Linear DS)
// ----------------------------------------------------------------------------
// Role in Project: Models knowledge-base documents as vertices linked by
//   top-K normalized TF-IDF cosine similarity edges + same-category affinity.
// Algorithms:
//   - buildSemanticEdges(): Computes document-weighted TF-IDF dot products ->
//       normalizes cosine * 100 + 10.0 same-category bonus -> extracts Top-K
//       neighbors via manualHeapSortDesc.
//   - bfsRecommend(): Level-order Queue<int> exploration across 1 & 2 hops.
//   - dijkstraPath(): Shortest semantic cost trail (`100 / (sim + 1)`) via
//       MinHeap<DijkstraNode>.
// ============================================================================

struct GraphEdge {
    int targetIdx;
    double weight;
    double distance;
    MyString sharedTopics;

    GraphEdge() : targetIdx(-1), weight(0.0), distance(1.0), sharedTopics("") {}
    GraphEdge(int t, double w, const MyString& topics)
        : targetIdx(t),
          weight(w),
          distance(100.0 / (w + 1.0)),
          sharedTopics(topics) {}

    bool operator<(const GraphEdge& other) const {
        return weight < other.weight;
    }
};

struct DocNode {
    int docIdx;
    MyString title;
    MyString author;
    MyString source;
    int year;
    MyString category;
    MyString url;
    int sentenceCount;
    DynamicArray<GraphEdge> adj;

    DocNode()
        : docIdx(-1),
          title(""),
          author(""),
          source(""),
          year(0),
          category(""),
          url(""),
          sentenceCount(0),
          adj(6) {}
};

struct GraphRec {
    int docIdx;
    MyString title;
    MyString category;
    int year;
    int hops;
    double score;
    MyString viaTopics;

    GraphRec()
        : docIdx(-1),
          title(""),
          category(""),
          year(0),
          hops(0),
          score(0.0),
          viaTopics("") {}

    bool operator<(const GraphRec& other) const {
        if (hops != other.hops) return hops > other.hops; // prefer fewer hops
        return score < other.score;
    }
};

struct DijkstraNode {
    int vertex;
    double dist;

    DijkstraNode() : vertex(-1), dist(0.0) {}
    DijkstraNode(int v, double d) : vertex(v), dist(d) {}

    bool operator<(const DijkstraNode& other) const {
        return dist < other.dist;
    }
};

class WeightedGraph {
private:
    DynamicArray<DocNode> nodes;
    int totalEdges;

    struct PairTopTopics {
        MyString terms[3];
        double scores[3];

        PairTopTopics() {
            for (int i = 0; i < 3; ++i) scores[i] = 0.0;
        }

        void consider(const MyString& term, double contrib) {
            for (int i = 0; i < 3; ++i) {
                if (terms[i].equals(term)) {
                    if (contrib > scores[i]) scores[i] = contrib;
                    return;
                }
            }
            int minIdx = 0;
            for (int i = 1; i < 3; ++i) {
                if (scores[i] < scores[minIdx]) minIdx = i;
            }
            if (contrib > scores[minIdx]) {
                terms[minIdx] = term;
                scores[minIdx] = contrib;
            }
        }

        MyString formatSorted() const {
            int order[3] = { 0, 1, 2 };
            for (int i = 0; i < 2; ++i) {
                for (int j = i + 1; j < 3; ++j) {
                    if (scores[order[j]] > scores[order[i]]) {
                        int tmp = order[i];
                        order[i] = order[j];
                        order[j] = tmp;
                    }
                }
            }
            MyString out;
            for (int i = 0; i < 3; ++i) {
                int idx = order[i];
                if (scores[idx] <= 0.0 || terms[idx].isEmpty()) continue;
                if (!out.isEmpty()) out.append(", ");
                out.append(terms[idx]);
            }
            return out;
        }
    };

public:
    WeightedGraph() : nodes(32), totalEdges(0) {}

    void clear() {
        nodes.clear();
        totalEdges = 0;
    }

    int addDocument(const MyString& title, const MyString& author,
                    const MyString& source, int year,
                    const MyString& category, const MyString& url) {
        for (int i = 0; i < nodes.size(); ++i) {
            if (nodes[i].title.equalsIgnoreCase(title)) return i;
        }
        DocNode d;
        d.docIdx = nodes.size();
        d.title = title;
        d.author = author;
        d.source = source;
        d.year = year;
        d.category = category;
        d.url = url;
        d.sentenceCount = 0;
        nodes.pushBack(d);
        return d.docIdx;
    }

    void incrementDocSentences(int docIdx) {
        if (docIdx >= 0 && docIdx < nodes.size()) {
            nodes[docIdx].sentenceCount += 1;
        }
    }

    int findDocIndex(const MyString& title) const {
        for (int i = 0; i < nodes.size(); ++i) {
            if (nodes[i].title.equalsIgnoreCase(title)) return i;
        }
        return -1;
    }

    // Builds semantic edges across all documents via TF-IDF Cosine Similarity + same-category bonus
    void buildSemanticEdges(const InvertedIndex& index, int totalSentences, int maxNeighbors = 6) {
        int n = nodes.size();
        if (n <= 1 || totalSentences <= 0) return;

        for (int i = 0; i < n; ++i) nodes[i].adj.clear();
        totalEdges = 0;

        int totalPairs = n * n;
        double* pairDot = new double[totalPairs];
        PairTopTopics* pairTop = new PairTopTopics[totalPairs];
        double* normSq = new double[n];
        for (int i = 0; i < totalPairs; ++i) pairDot[i] = 0.0;
        for (int i = 0; i < n; ++i) normSq[i] = 0.0;

        DynamicArray<const InvertedIndex::Entry*> entries(index.getUniqueTermCount() + 8);
        index.getAllEntries(entries);

        int* docTF = new int[n];
        for (int i = 0; i < n; ++i) docTF[i] = 0;
        DynamicArray<int> activeDocs(48);
        int maxAllowedDocs = (n * 65) / 100;
        if (maxAllowedDocs < 4) maxAllowedDocs = n;

        for (int eIdx = 0; eIdx < entries.size(); ++eIdx) {
            const InvertedIndex::Entry* entry = entries[eIdx];
            if (!entry || entry->term.length() < 3) continue;
            int postingCount = entry->postings.size();
            if (postingCount < 2) continue;

            activeDocs.clear();
            for (int p = 0; p < postingCount; ++p) {
                SentenceNode* s = entry->postings[p].sentence;
                if (!s) continue;
                int dIdx = s->docIdx;
                if (dIdx >= 0 && dIdx < n) {
                    if (docTF[dIdx] == 0) activeDocs.pushBack(dIdx);
                    docTF[dIdx] += entry->postings[p].termFreq;
                }
            }

            int dCount = activeDocs.size();
            if (dCount >= 2 && dCount <= maxAllowedDocs) {
                double idf = std::log((static_cast<double>(n) + 1.0) / (static_cast<double>(dCount) + 0.5)) + 0.5;
                if (idf > 0.20) {
                    for (int a = 0; a < dCount; ++a) {
                        int u = activeDocs[a];
                        double wu = (1.0 + std::log(static_cast<double>(docTF[u]))) * idf;
                        normSq[u] += wu * wu;
                    }
                    for (int a = 0; a < dCount; ++a) {
                        int u = activeDocs[a];
                        double wu = (1.0 + std::log(static_cast<double>(docTF[u]))) * idf;
                        for (int b = a + 1; b < dCount; ++b) {
                            int v = activeDocs[b];
                            double wv = (1.0 + std::log(static_cast<double>(docTF[v]))) * idf;
                            int lo = (u < v) ? u : v;
                            int hi = (u < v) ? v : u;
                            int cell = lo * n + hi;
                            double contrib = wu * wv;
                            pairDot[cell] += contrib;
                            pairTop[cell].consider(entry->term, contrib);
                        }
                    }
                }
            }

            for (int a = 0; a < activeDocs.size(); ++a) {
                docTF[activeDocs[a]] = 0;
            }
        }

        delete[] docTF;

        // Keep top-K strongest normalized cosine + same-category neighbors per document
        for (int i = 0; i < n; ++i) {
            DynamicArray<GraphEdge> candidates(n);
            for (int j = 0; j < n; ++j) {
                if (i == j) continue;
                int u = (i < j) ? i : j;
                int v = (i < j) ? j : i;
                int cell = u * n + v;

                double cosine = 0.0;
                if (normSq[i] > 0.0 && normSq[j] > 0.0 && pairDot[cell] > 0.0) {
                    cosine = pairDot[cell] / (std::sqrt(normSq[i]) * std::sqrt(normSq[j]));
                }
                double simScore = cosine * 100.0;

                MyString topics = pairTop[cell].formatSorted();
                if (!nodes[i].category.isEmpty() &&
                    nodes[i].category.equalsIgnoreCase(nodes[j].category)) {
                    simScore += 10.0;
                    if (topics.isEmpty()) topics = MyString("same category: ") + nodes[i].category;
                }

                if (simScore > 1.5) {
                    GraphEdge ge(j, simScore, topics);
                    ge.distance = 100.0 / (simScore + 1.0);
                    candidates.pushBack(ge);
                }
            }
            manualHeapSortDesc(candidates);
            int limit = (candidates.size() < maxNeighbors) ? candidates.size() : maxNeighbors;
            for (int k = 0; k < limit; ++k) {
                nodes[i].adj.pushBack(candidates[k]);
                ++totalEdges;
            }
        }
        totalEdges /= 2;

        delete[] normSq;
        delete[] pairDot;
        delete[] pairTop;
    }

    // BFS Recommendation using manual Queue<int> (1-hop & 2-hop semantic cluster)
    void bfsRecommend(int startIdx, int maxRecs,
                      DynamicArray<GraphRec>& outRecs) const {
        outRecs.clear();
        int n = nodes.size();
        if (startIdx < 0 || startIdx >= n || maxRecs <= 0) return;

        bool* visited = new bool[n];
        int* hopDist = new int[n];
        double* pathScore = new double[n];
        MyString* via = new MyString[n];

        for (int i = 0; i < n; ++i) {
            visited[i] = false;
            hopDist[i] = -1;
            pathScore[i] = 0.0;
        }

        Queue<int> q;
        visited[startIdx] = true;
        hopDist[startIdx] = 0;
        q.enqueue(startIdx);

        DynamicArray<GraphRec> candidates(32);

        int curr = -1;
        while (q.dequeue(curr)) {
            if (hopDist[curr] >= 2) continue;

            const DynamicArray<GraphEdge>& edges = nodes[curr].adj;
            for (int i = 0; i < edges.size(); ++i) {
                int nxt = edges[i].targetIdx;
                if (nxt < 0 || nxt >= n) continue;

                if (!visited[nxt]) {
                    visited[nxt] = true;
                    hopDist[nxt] = hopDist[curr] + 1;
                    pathScore[nxt] = (hopDist[nxt] == 1)
                                         ? edges[i].weight
                                         : (pathScore[curr] * 0.45 + edges[i].weight * 0.35);
                    via[nxt] = edges[i].sharedTopics;
                    q.enqueue(nxt);

                    GraphRec rec;
                    rec.docIdx = nxt;
                    rec.title = nodes[nxt].title;
                    rec.category = nodes[nxt].category;
                    rec.year = nodes[nxt].year;
                    rec.hops = hopDist[nxt];
                    rec.score = pathScore[nxt];
                    rec.viaTopics = via[nxt];
                    candidates.pushBack(rec);
                }
            }
        }

        manualHeapSortDesc(candidates);
        int limit = (candidates.size() < maxRecs) ? candidates.size() : maxRecs;
        for (int i = 0; i < limit; ++i) {
            outRecs.pushBack(candidates[i]);
        }

        delete[] visited;
        delete[] hopDist;
        delete[] pathScore;
        delete[] via;
    }

    // Dijkstra shortest semantic path using manual MinHeap<DijkstraNode>
    double dijkstraPath(int startIdx, int targetIdx,
                        DynamicArray<int>& outPath) const {
        outPath.clear();
        int n = nodes.size();
        if (startIdx < 0 || startIdx >= n || targetIdx < 0 || targetIdx >= n) return -1.0;

        const double INF = 1e18;
        double* dist = new double[n];
        int* parent = new int[n];
        bool* settled = new bool[n];

        for (int i = 0; i < n; ++i) {
            dist[i] = INF;
            parent[i] = -1;
            settled[i] = false;
        }

        MinHeap<DijkstraNode> pq;
        dist[startIdx] = 0.0;
        pq.push(DijkstraNode(startIdx, 0.0));

        DijkstraNode top;
        while (pq.pop(top)) {
            int u = top.vertex;
            if (settled[u]) continue;
            settled[u] = true;
            if (u == targetIdx) break;

            const DynamicArray<GraphEdge>& edges = nodes[u].adj;
            for (int i = 0; i < edges.size(); ++i) {
                int v = edges[i].targetIdx;
                if (v < 0 || v >= n) continue;
                double nd = dist[u] + edges[i].distance;
                if (nd < dist[v]) {
                    dist[v] = nd;
                    parent[v] = u;
                    pq.push(DijkstraNode(v, nd));
                }
            }
        }

        double resultDist = -1.0;
        if (dist[targetIdx] < INF * 0.5) {
            resultDist = dist[targetIdx];
            DynamicArray<int> rev(16);
            int cur = targetIdx;
            while (cur != -1) {
                rev.pushBack(cur);
                cur = parent[cur];
            }
            for (int i = rev.size() - 1; i >= 0; --i) {
                outPath.pushBack(rev[i]);
            }
        }

        delete[] dist;
        delete[] parent;
        delete[] settled;
        return resultDist;
    }

    int getNodeCount() const { return nodes.size(); }
    int getEdgeCount() const { return totalEdges; }
    const DocNode& getNode(int idx) const { return nodes[idx]; }
};

#endif // GRAPH_H
