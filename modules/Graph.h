#ifndef GRAPH_H
#define GRAPH_H

#include <cmath>
#include "MyString.h"
#include "DynamicArray.h"
#include "Queue.h"
#include "Heap.h"
#include "HashTable.h"

// ============================================================================
// Graph.h — Weighted Semantic Meeting Graph (Non-Linear DS)
// ----------------------------------------------------------------------------
// Role in Project: Models all 138 AMI meetings as graph vertices linked by
//   top-K normalized TF-IDF cosine similarity edges + intra-team session edges.
// Algorithms:
//   - buildSemanticEdges(): Computes document-weighted IDF dot products ->
//       normalizes cosine similarity -> extracts Top-K neighbors via MaxHeap.
//   - bfsRecommend(): Level-order Queue<int> exploration across 1 & 2 hops.
//   - dijkstraPath(): Shortest semantic cost trail (`100 / (sim + 1)`) via
//       MinHeap<DijkstraNode>, respecting meeting-level quarantine rules.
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
          distance(1.0 / (w + 0.05)),
          sharedTopics(topics) {}

    bool operator<(const GraphEdge& other) const {
        return weight < other.weight;
    }
};

struct MeetingNode {
    int idx;
    MyString meetingId;
    MyString teamId;
    char stage;
    int turnCount;
    DynamicArray<GraphEdge> adj;

    MeetingNode()
        : idx(-1), meetingId(""), teamId(""), stage('a'), turnCount(0), adj(6) {}
};

struct GraphRec {
    int meetingIdx;
    MyString meetingId;
    MyString teamId;
    char stage;
    int hops;
    double score;
    MyString viaTopics;

    GraphRec()
        : meetingIdx(-1),
          meetingId(""),
          teamId(""),
          stage('a'),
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
    DynamicArray<MeetingNode> nodes;
    int totalEdges;

    static bool isQuarantined(const MyString& meetingId, bool quarantineTS3012d) {
        return quarantineTS3012d && meetingId.equalsIgnoreCase("TS3012d");
    }

public:
    WeightedGraph() : nodes(150), totalEdges(0) {}

    void clear() {
        nodes.clear();
        totalEdges = 0;
    }

    int addMeeting(const MyString& meetingId, const MyString& teamId, char stage) {
        for (int i = 0; i < nodes.size(); ++i) {
            if (nodes[i].meetingId.equalsIgnoreCase(meetingId)) return i;
        }
        MeetingNode m;
        m.idx = nodes.size();
        m.meetingId = meetingId;
        m.teamId = teamId;
        m.stage = stage;
        m.turnCount = 0;
        nodes.pushBack(m);
        return m.idx;
    }

    void incrementMeetingTurns(int meetingIdx) {
        if (meetingIdx >= 0 && meetingIdx < nodes.size()) {
            nodes[meetingIdx].turnCount += 1;
        }
    }

    int findMeetingIndex(const MyString& meetingId) const {
        for (int i = 0; i < nodes.size(); ++i) {
            if (nodes[i].meetingId.equalsIgnoreCase(meetingId)) return i;
        }
        return -1;
    }

    void addUndirectedEdge(int u, int v, double weight, const MyString& topics) {
        if (u < 0 || v < 0 || u >= nodes.size() || v >= nodes.size() || u == v) return;
        nodes[u].adj.pushBack(GraphEdge(v, weight, topics));
        nodes[v].adj.pushBack(GraphEdge(u, weight, topics));
        ++totalEdges;
    }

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
            // Sort 3 items descending manually
            int order[3] = { 0, 1, 2 };
            for (int i = 0; i < 2; ++i) {
                for (int j = i + 1; j < 3; ++j) {
                    if (scores[order[j]] > scores[order[i]]) {
                        int tmp = order[i]; order[i] = order[j]; order[j] = tmp;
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

    // Builds semantic edges across all meetings via TF-IDF Cosine Similarity
    void buildSemanticEdges(const InvertedIndex& index, int totalTurns, int maxNeighbors = 6) {
        int n = nodes.size();
        if (n <= 1 || totalTurns <= 0) return;

        for (int i = 0; i < n; ++i) nodes[i].adj.clear();
        totalEdges = 0;

        int totalPairs = n * n;
        double* pairDot = new double[totalPairs];
        PairTopTopics* pairTop = new PairTopTopics[totalPairs];
        double* normSq = new double[n];
        for (int i = 0; i < totalPairs; ++i) pairDot[i] = 0.0;
        for (int i = 0; i < n; ++i) normSq[i] = 0.0;

        DynamicArray<const InvertedIndex::Entry*> entries(index.getTermCount() + 8);
        index.getAllEntries(entries);

        int* meetingTF = new int[n];
        for (int i = 0; i < n; ++i) meetingTF[i] = 0;
        DynamicArray<int> activeMeetings(48);
        int maxAllowedMeetings = (n * 45) / 100;
        if (maxAllowedMeetings < 4) maxAllowedMeetings = n;

        for (int eIdx = 0; eIdx < entries.size(); ++eIdx) {
            const InvertedIndex::Entry* entry = entries[eIdx];
            if (!entry || entry->term.length() < 3) continue;
            int df = entry->postings.size();
            if (df < 2) continue;

            activeMeetings.clear();
            for (int p = 0; p < df; ++p) {
                TurnNode* t = entry->postings[p].turn;
                if (!t) continue;
                int mIdx = t->meetingIdx;
                if (mIdx >= 0 && mIdx < n) {
                    if (meetingTF[mIdx] == 0) activeMeetings.pushBack(mIdx);
                    meetingTF[mIdx] += entry->postings[p].termFreq;
                }
            }

            // Filter to substantive meeting discussions (tf >= 2 in meeting, or rare exact domain terms)
            DynamicArray<int> discMeetings(activeMeetings.size());
            for (int a = 0; a < activeMeetings.size(); ++a) {
                int mIdx = activeMeetings[a];
                if (meetingTF[mIdx] >= 2) {
                    discMeetings.pushBack(mIdx);
                }
            }

            int mCount = discMeetings.size();
            if (mCount >= 2 && mCount <= maxAllowedMeetings) {
                double idf = std::log((static_cast<double>(n) + 1.0) / (static_cast<double>(mCount) + 0.5)) + 0.5;
                if (idf > 0.25) {
                    for (int a = 0; a < mCount; ++a) {
                        int u = discMeetings[a];
                        double wu = (1.0 + std::log(static_cast<double>(meetingTF[u]))) * idf;
                        normSq[u] += wu * wu;
                    }
                    for (int a = 0; a < mCount; ++a) {
                        int u = discMeetings[a];
                        double wu = (1.0 + std::log(static_cast<double>(meetingTF[u]))) * idf;
                        for (int b = a + 1; b < mCount; ++b) {
                            int v = discMeetings[b];
                            double wv = (1.0 + std::log(static_cast<double>(meetingTF[v]))) * idf;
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

            for (int a = 0; a < activeMeetings.size(); ++a) {
                meetingTF[activeMeetings[a]] = 0;
            }
        }

        delete[] meetingTF;

        // Keep top-K strongest normalized cosine + team-continuity neighbors per meeting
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
                if (nodes[i].teamId.equalsIgnoreCase(nodes[j].teamId)) {
                    int diff = nodes[j].stage - nodes[i].stage;
                    if (diff < 0) diff = -diff;
                    simScore += (diff == 1) ? 18.0 : 9.0;
                    if (topics.isEmpty()) topics = MyString("same-team session");
                    else topics = MyString("same-team: ") + topics;
                }

                if (simScore > 2.5) {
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

    // BFS Recommendation using manual Queue<int>
    void bfsRecommend(int startIdx, int maxRecs, bool quarantineTS3012d,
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
            if (hopDist[curr] >= 2) continue; // 1-hop & 2-hop semantic cluster

            const DynamicArray<GraphEdge>& edges = nodes[curr].adj;
            for (int i = 0; i < edges.size(); ++i) {
                int nxt = edges[i].targetIdx;
                if (nxt < 0 || nxt >= n) continue;
                if (isQuarantined(nodes[nxt].meetingId, quarantineTS3012d)) continue;

                if (!visited[nxt]) {
                    visited[nxt] = true;
                    hopDist[nxt] = hopDist[curr] + 1;
                    pathScore[nxt] = (hopDist[nxt] == 1)
                                         ? edges[i].weight
                                         : (pathScore[curr] * 0.45 + edges[i].weight * 0.35);
                    via[nxt] = edges[i].sharedTopics;
                    q.enqueue(nxt);

                    GraphRec rec;
                    rec.meetingIdx = nxt;
                    rec.meetingId = nodes[nxt].meetingId;
                    rec.teamId = nodes[nxt].teamId;
                    rec.stage = nodes[nxt].stage;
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
    double dijkstraPath(int startIdx, int targetIdx, bool quarantineTS3012d,
                        DynamicArray<int>& outPath) const {
        outPath.clear();
        int n = nodes.size();
        if (startIdx < 0 || startIdx >= n || targetIdx < 0 || targetIdx >= n) return -1.0;
        if (isQuarantined(nodes[startIdx].meetingId, quarantineTS3012d) ||
            isQuarantined(nodes[targetIdx].meetingId, quarantineTS3012d)) {
            return -1.0;
        }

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
                if (isQuarantined(nodes[v].meetingId, quarantineTS3012d)) continue;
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
    const MeetingNode& getNode(int idx) const { return nodes[idx]; }
};

#endif // GRAPH_H
