# Complexity Analysis & Empirical Benchmarks — CS-216 Project #2

## 1. Theoretical Time & Space Complexity

Let:
- $M = 138$ meetings, $N = 48,148$ turns, $W = 708,925$ tokens, $V = 9,579$ unique vocabulary terms
- $L =$ length of prefix/word, $P =$ posting list length, $K = 12$ displayed results, $E = 414$ graph edges

| Operation | Data Structures Used | Time Complexity | Space Complexity |
| :--- | :--- | :--- | :--- |
| **Corpus Ingestion** | `DoublyLinkedList`, `DynamicArray`, `HashTable`, `Trie` | $O(W \cdot L)$ | $O(N + W_{\text{postings}} + V \cdot L)$ |
| **Live Autocomplete** | `Trie` | $O(L + S \log S)$ ($S \le 120$ collected) | $O(S)$ |
| **Stopword Check / Term Lookup** | `HashTable` (`StopwordSet`, `InvertedIndex`) | $O(1)$ avg, $O(V)$ worst | $O(B + V)$ ($B = 16,381$) |
| **Multi-Term AND / OR Merge** | Sorted `DynamicArray<TurnNode*>` | $O(\sum P_i)$ linear two-pointer | $O(\sum P_i)$ |
| **BM25 + Stage Ranking** | `MaxHeap<SearchResult>` | $O(C \log K + C \cdot Q \log P)$ | $O(C)$ candidates |
| **Context Window (`t-1..t+1`)** | `DoublyLinkedList` | $O(\text{radius}) = O(1)$ | $O(1)$ |
| **Graph Construction** | `InvertedIndex` + `WeightedGraph` + `manualHeapSortDesc` | $O(V \cdot m^2 + M^2 \log M)$ | $O(M^2)$ temporary, $O(M + E)$ stored |
| **Graph BFS Recommendation** | `WeightedGraph` + `Queue<int>` | $O(M + E)$ | $O(M)$ |
| **Graph Dijkstra Path** | `WeightedGraph` + `MinHeap<DijkstraNode>` | $O((M + E) \log M)$ | $O(M)$ |

---

## 2. Measured Empirical Benchmarks (`test_runner.exe` / `data/benchmark_log.txt`)

Measured on Windows x64 compiled with MSYS2 UCRT64 `g++ 16.1.0` (`-std=c++17 -O2`):

| Benchmark Task | Measured Scale | Observed Time |
| :--- | :--- | :--- |
| **Full Corpus Ingestion** (`DoublyLinkedList` + `TeamIndexTable` + `Trie`) | 138 files, 48,148 turns, 708,925 words, 9,579 terms | **315.00 ms** (`2,659` hash collisions) |
| **Semantic Graph Construction** (`WeightedGraph` TF-IDF Cosine + `manualHeapSortDesc`) | 138 vertices, 414 weighted edges | **43.00 ms** |
| **Trie Prefix Autocomplete** | 500 prefix queries | **10.38 ms** (`0.021 ms/query`) |
| **HashTable Inverted Index Lookups** | 50,000 `O(1)` lookups (`18,350k` posting refs) | **3.51 ms** (`0.00007 ms/lookup`) |
| **Team-Partitioned BM25 + Stem + MaxHeap** | 160 multi-word NL searches | **101.72 ms** (**0.636 ms/query**) |
| **Graph BFS (`Queue`) + Dijkstra (`MinHeap`)** | 100 BFS + 100 Dijkstra traversals | **6.48 ms** (`0.065 ms/pair`) |

---

## 3. Memory Ownership & Destructor Verification

- **Single-Owner Turn Model:** All 48,148 `TurnNode` objects live exclusively inside `DoublyLinkedList`. Storing `TurnNode*` instead of duplicating `MyString text` across 4+ structures avoids ~30+ MB of redundant heap allocations per corpus load.
- **Explicit Destructors Verified:**
  - `~MyString()` frees `delete[] data`
  - `~DynamicArray()` frees `delete[] items`
  - `~DoublyLinkedList()` and `~HistoryLog()` walk `head -> next` freeing all nodes
  - `~Stack()` and `~Queue()` free all linked nodes
  - `~Trie()` recursively frees all 36-way `TrieNode` branches
  - `~StopwordSet()`, `~InvertedIndex()`, and `~TeamIndexTable()` walk every bucket chain freeing all `Node` / `Entry` / `TeamBucket` objects and `delete[] buckets`
- **Stress Verification:** `src/test_runner.cpp` creates and destroys `DoublyLinkedList`, `HistoryLog`, `Trie`, `TeamIndexTable`, and `InvertedIndex` across 20 cycles alongside corpus integration tests (**79/79 total suite assertions passed, 0 failed**).
