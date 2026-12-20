# AI-Powered Intelligent Search and Recommendation System

<p align="center">
  <img src="https://img.shields.io/badge/Language-C%2B%2B17%20(Zero--STL)-00599C?style=for-the-badge&logo=cplusplus&logoColor=white" alt="C++17 Zero-STL"/>
  <img src="https://img.shields.io/badge/GUI-SFML%203.0.2%20(Perplexity%20UI)-E04F33?style=for-the-badge&logo=sfml&logoColor=white" alt="SFML 3.0.2 GUI"/>
  <img src="https://img.shields.io/badge/Data%20Structures-7%20Registered%20DSs%20(incl.%20AVL)-8AB4F8?style=for-the-badge" alt="7 Registered Data Structures"/>
  <img src="https://img.shields.io/badge/Tests-61%20Passed%20%7C%200%20Failed-2EA043?style=for-the-badge" alt="61 Passed 0 Failed"/>
  <img src="https://img.shields.io/badge/Codebase-5%2C938%20C%2B%2B%20Lines-6C63FF?style=for-the-badge" alt="5,938 C++ Lines"/>
</p>

**CS-216 Data Structures | Semester Project #2 | Fall 2026**  
**Domain:** NLP, Information Retrieval & Knowledge Graph Exploration  
**Faculty of Computing and AI, Air University**

## Application Screenshots (Perplexity-Style Warm Light Editorial SFML 3.0.2 GUI)

<div align="center">
  <img src="docs/gui_hero.png" alt="Hero Search Landing with Trie Autocomplete and Category Filters" width="98%"/>
  <p><em><strong>Perplexity Hero Search Landing</strong> — Centered search bar, <code>Trie</code> live suggestions, category filter pills, 2x2 starter questions, and <code>Library (AVL)</code> / <code>History</code> / <code>Reload Docs</code> controls</em></p>
</div>

<div align="center">
  <img src="docs/gui_search.png" alt="Synthesized Answer with Inline Citations and Live Document Reader" width="49%"/>
  <img src="docs/gui_graph.png" alt="Connected Concept Knowledge Graph with BFS and Dijkstra" width="49%"/>
  <p><em><strong>Synthesized Answer with Citations &amp; Live Document Reader</strong> (left) and <strong>Connected Concept Knowledge Graph (BFS &amp; Dijkstra)</strong> (right)</em></p>
</div>

---

## Group Members

| Member | Name | Roll No. | Primary Modules |
| :--- | :--- | :--- | :--- |
| **Member 1** | **Kamran Ahmed** | `2503607` | Linear Data Structures (`MyString`, `DynamicArray`, `DoublyLinkedList`, `HistoryList`, `Stack`, `Queue`), `DocumentParser`, Win32 Dynamic Ingestion & Memory Management |
| **Member 2** | **Abdullah Saqib** | `2503613` | Non-Linear Data Structures & IR (`HashTable` / `CategoryIndexTable`, `Trie`, `AVLTree`, `MaxHeap` / `MinHeap`, `BM25Ranker`, `WeightedGraph` BFS & Dijkstra) |
| **Member 3** | **Muhammad Ashmaad Rashid** | `2503617` | Perplexity-Style SFML 3.0.2 GUI (`GUIManager`), `AppController`, SAPI `VoiceEngine`, `test_runner.cpp` & Documentation |

---

## Overview

This project is an **offline AI-Powered Search and Recommendation System** built in **pure C++17 with zero STL containers or algorithms** and a **Warm Light Editorial SFML 3.0.2** desktop interface with **Windows SAPI 5 async voice readout**.

At startup — and on demand via the **`Reload Docs`** button — the engine dynamically scans `data/docs/*.txt` using the Win32 `FindFirstFileA` / `FindNextFileA` API, ingesting **32 real cited CS & AI articles** across **4 categories** (`AI & NLP`, `DSA`, `Databases & IR`, `Systems`) containing **226 factual sentences**, **1,885 unique stemmed/exact vocabulary terms**, an **AVL catalog tree of height 6 (16 rotations)**, and **96 weighted semantic concept graph edges**.

Every storage structure, tokenizer, stemmer, ranker, tree rotation, and graph traversal is implemented manually using raw pointers, dynamic allocation, and explicit destructors. **Zero** STL container/algorithm/string headers (`<vector>`, `<list>`, `<forward_list>`, `<deque>`, `<array>`, `<stack>`, `<queue>`, `<set>`, `<unordered_set>`, `<map>`, `<unordered_map>`, `<algorithm>`, `<numeric>`, `<regex>`, `<filesystem>`, `<sstream>`, `<string>`, `<cstring>`, `<cctype>`) appear anywhere in `modules/` or `src/`.

---

## The 7 Officially Registered Custom Data Structures

| # | Data Structure | Category | Header(s) | Role in Project |
| :---: | :--- | :--- | :--- | :--- |
| **1** | **`DoublyLinkedList`** *(+ `DynamicArray`, `MyString`, `HistoryList`)* | Linear | `modules/DoublyLinkedList.h`, `DynamicArray.h`, `MyString.h` | Single-owner store for all `226` `SentenceNode`s enabling $O(1)$ `[s-1, s, s+1]` context windows and full Document Reader rendering; `HistoryList` stores searchable query history newest-first. |
| **2** | **`Stack<T>`** | Linear | `modules/Stack.h` | LIFO `backHistory` stack powering `< Back (N)` navigation restoring previous queries, category filters, and reader highlights in $O(1)$. |
| **3** | **`HashTable` w/ Chaining** *(`StopwordSet`, `InvertedIndex`, `CategoryIndexTable`)* | Non-Linear | `modules/HashTable.h` | djb2 separate-chaining tables (`16,381` prime buckets + per-category partitions) providing $O(1)$ average stopword filtering, exact+stemmed posting lookups, and category-scoped indexing. |
| **4** | **`Trie`** *(+ 1-Edit Backspace Fallback)* | Non-Linear | `modules/Trie.h` | 36-way alphanumeric prefix tree (`a-z`, `0-9`) delivering instant $O(L)$ frequency-ranked autocomplete chips with a 1-character typo fallback. |
| **5** | **`AVLTree`** | Non-Linear | `modules/AVLTree.h` | Self-balancing BST keyed by lowercase article title with explicit **LL, RR, LR, RL** rotations (`height = 6`, `16 rotations`, `verifyBalanced() == true`), $O(\log D)$ `findByTitle()`, $O(D)$ alphabetical `Library (AVL)` drawer (`collectInOrder`), and `collectByYearRange()`. |
| **6** | **`MaxHeap` & `MinHeap`** *(+ `HeapSort`)* | Non-Linear | `modules/Heap.h` | Unified `BinaryHeap<T, IsMax>`: `MaxHeap` extracts Top-8 BM25 + title + bigram hits in $O(C \log K)$; `MinHeap` drives Dijkstra's priority queue; `manualHeapSortDesc`/`Asc` sorts graph neighbors. |
| **7** | **`WeightedGraph`** *(+ BFS `Queue` & Dijkstra `MinHeap`)* | Non-Linear | `modules/Graph.h`, `modules/Queue.h` | 32-vertex adjacency-list semantic knowledge graph (`96` TF-IDF cosine + category-affinity edges) supporting level-order 1- & 2-hop **BFS** recommendations (`Queue<int>`) and **Dijkstra** shortest concept paths (`MinHeap<DijkstraNode>`). |

### End-to-End Query & Exploration Pipeline

```text
User Query (Perplexity-Style SFML 3.0.2 GUI)
  -> Trie (modules/Trie.h)                         [O(L) prefix autocomplete + 1-edit fallback]
  -> Stack (modules/Stack.h)                       [O(1) < Back navigation history]
  -> HashTable (modules/HashTable.h)               [O(1) avg stopword filter + CategoryIndexTable partition]
  -> BM25Ranker (modules/BM25Ranker.h)             [Two-pointer AND/OR merge + Okapi BM25 + title/bigram boost]
  -> MaxHeap (modules/Heap.h)                      [O(C log K) Top-8 extraction + Extractive [1][2] Synthesis]
  -> DoublyLinkedList (modules/DoublyLinkedList.h) [O(1) [s-1, s, s+1] context + Live Document Reader]
  -> AVLTree (modules/AVLTree.h)                   [O(log D) title lookup + alphabetical Library drawer]
  -> WeightedGraph (modules/Graph.h)               [BFS (Queue) recommendations + Dijkstra (MinHeap) path]
  -> VoiceEngine (src/VoiceEngine.h/.cpp)          [Async Windows SAPI 5 readout via Queue<MyString>]
```

---

## Time & Space Complexity

Let $D = 32$ documents, $N = 226$ sentences, $V = 1{,}885$ unique terms, $L =$ query token length, $P_i =$ posting-list length, $C =$ candidate sentences, $K = 8$ top hits, and $E = 96$ graph edges.

| Operation | Structures Used | Time Complexity | Space Complexity |
| :--- | :--- | :--- | :--- |
| Dynamic Corpus Ingestion | `DoublyLinkedList`, `HashTable`, `Trie`, `AVLTree` | $O(W \cdot L + D \log D)$ | $O(N + W_{\text{postings}} + V \cdot L + D)$ |
| Prefix Autocomplete | `Trie` | $O(L + S \log S)$ ($S \le 120$) | $O(S)$ |
| Stopword / Term / Category Lookup | `HashTable` (`16,381` buckets) | $O(1)$ average, $O(V)$ worst | $O(B + V)$ |
| AVL Catalog Lookup / In-Order | `AVLTree` | $O(\log D)$ lookup / $O(D)$ sorted | $O(D)$ |
| Posting-List AND / OR Merge | Sorted `DynamicArray<SentenceNode*>` | $O(\sum P_i)$ two-pointer | $O(\sum P_i)$ |
| BM25 Scoring & Top-8 | `MaxHeap<SearchResult>` | $O(C \log K + C \cdot Q \log P)$ | $O(C)$ |
| Context Window (`s-1..s+1`) | `DoublyLinkedList` | $O(1)$ per step | $O(1)$ |
| Graph Construction | `InvertedIndex`, `WeightedGraph`, `manualHeapSortDesc` | $O(V \cdot d^2 + D^2 \log D)$ | $O(D^2)$ build, $O(D + E)$ stored |
| BFS Recommendations | `WeightedGraph` + `Queue<int>` | $O(D + E)$ | $O(D)$ |
| Dijkstra Shortest Path | `WeightedGraph` + `MinHeap<DijkstraNode>` | $O((D + E) \log D)$ | $O(D)$ |

---

## Folder Structure

```text
/
├── modules/                      # 7 Registered Data Structures + BM25 Ranker
│   ├── MyString.h                # Rule-of-5 char* string, helpers & myStemWord()
│   ├── DynamicArray.h            # Custom 2x resizable array template
│   ├── DoublyLinkedList.h        # Single-owner SentenceNode* list & HistoryList
│   ├── Stack.h                   # Linked LIFO stack for < Back navigation
│   ├── Queue.h                   # Linked FIFO queue for Graph BFS & VoiceEngine
│   ├── Trie.h                    # 36-way prefix tree + 1-edit backspace fallback
│   ├── AVLTree.h                 # Self-balancing BST (LL/RR/LR/RL rotations)
│   ├── HashTable.h               # StopwordSet, InvertedIndex & CategoryIndexTable
│   ├── Heap.h                    # Unified BinaryHeap (MaxHeap, MinHeap, HeapSort)
│   ├── Graph.h                   # Weighted semantic knowledge graph (BFS + Dijkstra)
│   └── BM25Ranker.h              # Category-partitioned BM25 + [1][2] citation synthesis
├── src/                          # Controller, Win32 parser, SAPI voice, GUI & tests
│   ├── main.cpp                  # Entry point (GUI & 3-view --screenshot mode)
│   ├── SystemUtils.h             # Manual line reader, UTF-16 helper & QPC timer
│   ├── DocumentParser.h/.cpp     # Win32 dynamic .txt folder ingestion & header parser
│   ├── VoiceEngine.h/.cpp        # Headless-safe Windows SAPI 5 async TTS
│   ├── AppController.h/.cpp      # Full pipeline coordinator & live reloadCorpus()
│   ├── GUIManager.h/.cpp         # Warm Light Editorial SFML 3.0.2 GUI
│   └── test_runner.cpp           # 7-suite automated verification suite (84 assertions)
├── data/                         # Dynamic plain-ASCII knowledge base & configs
│   ├── docs/                     # 32 cited CS & AI articles across 4 categories (226 sentences)
│   ├── stopwords.txt             # English stopwords list
│   └── test_queries.txt          # Starter questions covering all 4 categories
├── docs/                         # Verified SFML GUI screenshots
│   ├── gui_hero.png              # Hero Search Landing
│   ├── gui_search.png            # Synthesized Answer with Citations & Live Document Reader
│   └── gui_graph.png             # Connected Concept Knowledge Graph (BFS & Dijkstra)
├── build.bat                     # MSYS2 UCRT64 build script (-std=c++17 -O2 -Wall -Wextra)
├── requirements.txt              # Compiler, SFML 3.0.2, SAPI 5 & Zero-STL requirements
└── README.md                     # Project overview, architecture, and verification guide
```

---

## Installation / How to Run & Verify

### Prerequisites (Windows + MSYS2 UCRT64)
Install MSYS2 (`C:\msys64`) and install GCC + **SFML 3.0.2** from the MSYS2 UCRT64 terminal:
```bash
pacman -S --noconfirm mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-sfml
```

### Compile, Test & Run
```powershell
# 1. Build both test_runner.exe and app.exe (0 errors, 0 warnings)
.\build.bat

# 2. Run all 7 automated DS, memory-stress, full-corpus, and regression suites (84 passed, 0 failed)
.\test_runner.exe

# 3. Regenerate all 3 GUI screenshots (docs/gui_hero.png, gui_search.png, gui_graph.png)
.\app.exe --screenshot

# 4. Launch the SFML 3.0.2 GUI
.\app.exe
```

### Zero-STL Header Compliance Check
```powershell
Select-String -Path "modules\*.h","src\*.h","src\*.cpp" -Pattern '#include\s*<(vector|list|forward_list|deque|array|stack|queue|set|unordered_set|map|unordered_map|algorithm|numeric|regex|filesystem|sstream|string|cstring|cctype)>'
```
Expected output: **zero matches**.

---

## Sample Test Output (`.\test_runner.exe`)

```text
============================================================
CS-216 Project #2 — Zero-STL Automated Verification Suite
============================================================
[Suite 1] DS #1 & #2: MyString, DynamicArray, DoublyLinkedList, HistoryList, Stack
[Suite 2] DS #3 & #4: HashTable (StopwordSet, InvertedIndex, CategoryIndexTable) & Trie
[Suite 3] DS #5: AVLTree (LL/RR/LR/RL rotations, verifyBalanced, lookup, range)
[Suite 4] DS #6 & #7: MaxHeap, MinHeap, HeapSort, Queue, WeightedGraph (BFS + Dijkstra)
[Suite 5] Memory-Stress Allocate/Destroy Loop (10 cycles)
[Suite 6] End-to-End Corpus Ingestion, Reload, BM25+Citations, Reader, Graph & Voice
[Suite 7] Regression Suite (Citation Purity, Acronyms, History, Empty Query, Reload)
------------------------------------------------------------
Summary: 84 passed, 0 failed (84 total assertions)
============================================================
```
