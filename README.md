# AI-Powered Intelligent Search and Recommendation System

<p align="center">
  <img src="https://img.shields.io/badge/Language-C%2B%2B17%20(No%20STL)-00599C?style=for-the-badge&logo=cplusplus&logoColor=white" alt="C++17 No STL"/>
  <img src="https://img.shields.io/badge/GUI-SFML%203.0.2-8CC445?style=for-the-badge&logo=sfml&logoColor=white" alt="SFML 3.0.2"/>
  <img src="https://img.shields.io/badge/Course-CS--216%20Project%20%232-FF6B4A?style=for-the-badge&logoColor=white" alt="CS-216 Project #2"/>
  <img src="https://img.shields.io/badge/Data%20Structures-10%20Manual%20DSs-8AB4F8?style=for-the-badge" alt="10 Manual Data Structures"/>
  <img src="https://img.shields.io/badge/Tests-81%20Offline%20%2F%2082%20Live%20Pass-2EA043?style=for-the-badge" alt="Tests Passing"/>
</p>

**CS-216 Data Structures | Semester Project #2 | Fall 2026**  
**Domain:** NLP and Information Retrieval  
**Faculty of Computing and AI, Air University**

## Application Screenshots (SFML 3.0.2)

<div align="center">
  <img src="docs/gui_bento_hero.png" alt="Home View with Sample Queries" width="49%"/>
  <img src="docs/gui_screenshot.png" alt="Retrieval Trace, Ranked Hits, and Full Raw Transcript Canvas" width="49%"/>
  <br/>
  <img src="docs/gui_brief_mode.png" alt="Pre-Meeting Brief Panel with Final Stage Isolation" width="49%"/>
  <img src="docs/gui_light_graph.png" alt="Light Theme and 2-Ring WeightedGraph Explorer" width="49%"/>
  <br/>
  <img src="docs/gui_history_mode.png" alt="Session History Panel backed by DoublyLinkedList and Dual Stacks" width="60%"/>
  <p><em>Four interactive views: Search &amp; Evidence Canvas, Pre-Meeting Brief, 2-Ring Graph Explorer, and Session History</em></p>
</div>

---

## Group Members

| Member | Name | Roll No. | Primary Modules |
| :--- | :--- | :--- | :--- |
| **Member 1** | **Kamran Ahmed** | `2503607` | Linear DS (`MyString`, `DynamicArray`, `DoublyLinkedList`, `HistoryLog`, `Stack`, `Queue`), `TranscriptParser`, Memory Management |
| **Member 2** | **Abdullah Saqib** | `2503613` | Non-Linear DS & Ranking (`Trie`, `HashTable` / `TeamIndexTable`, `MaxHeap` / `MinHeap`, `BM25Ranker`, `WeightedGraph` BFS & Dijkstra) |
| **Member 3** | **M Ashmaad Rashid** | `2503617` | SFML 3.0.2 GUI (`GUIManager`), `VoiceEngine` (`<sapi.h>` TTS), Optional `GeminiClient` (`<winhttp.h>`), `test_runner.cpp` & Documentation |

---

## Overview

This project is an **AI-Powered Intelligent Search and Recommendation System** built in **C++17 with no STL containers or algorithms** and an interactive **SFML 3.0.2** desktop interface. It indexes **138 real design-team transcripts** from the AMI Meeting Corpus (**48,148 dialogue turns**, **708,925 words**, **9,579 unique non-stopword terms** across **35 teams**) and supports live prefix autocomplete, team- and meeting-scoped Okapi BM25 search with temporal stage ranking (`d > c > b > a`), dialogue context bridging (`t-1 <-> t <-> t+1`), pre-meeting isolation briefs, semantic graph recommendations, and text-to-speech playback.

All storage structures, string routines, sorting algorithms, and graph traversals are written manually using raw pointers, dynamic allocation, and explicit destructors. None of `<vector>`, `<list>`, `<forward_list>`, `<deque>`, `<array>`, `<stack>`, `<queue>`, `<set>`, `<unordered_set>`, `<map>`, `<unordered_map>`, `<algorithm>`, `<numeric>`, `<regex>`, `<filesystem>`, `<sstream>`, `<string>`, `<cstring>`, or `<cctype>` are used.

---

## Tech Stack

- **Language:** C++17 (no STL containers, algorithms, or `std::string`)
- **GUI:** SFML 3.0.2 (`mingw-w64-ucrt-x86_64-sfml`)
- **Data Structures Built from Scratch (6 Linear + 4 Non-Linear):**
  - **Linear:** `MyString`, `DynamicArray<T>`, `DoublyLinkedList`, `HistoryLog`, `Stack<T>`, `Queue<T>`
  - **Non-Linear:** `Trie`, `HashTable` (`StopwordSet`, `InvertedIndex`, `TeamIndexTable`), `BinaryHeap` (`MaxHeap<T>`, `MinHeap<T>`, in-place Heap Sort), `WeightedGraph`
- **Windows Platform APIs:**
  - `<sapi.h>` for asynchronous text-to-speech driven by our manual FIFO `Queue<MyString>`
  - `<winhttp.h>` for optional Gemini API synthesis with automatic offline C++ fallback

---

## Key Features

- **Fast Team & Meeting-Scoped Retrieval:** Queries mentioning a team (e.g., `TS3006`) or specific meeting ID (e.g., `ES2012a`) route in $O(1)$ via `TeamIndexTable` to that team's dedicated `InvertedIndex`, with Porter-lite stemming (`myStemToken`), US/UK spelling alignment (`favorite`/`favourite`, `color`/`colour`), AND-with-OR posting-list merge, and raw substring fallback.
- **Four Connected Application Modes:**
  - **Search:** Sample starter cards, collapsible 4-step retrieval trace (token pruning, posting counts, AND/OR merge, BM25 timings), live/offline answer synthesis, ranked raw transcript cards, and a slide-out **Evidence Canvas** that loads the full chronological meeting centered on the selected match.
  - **Pre-Brief:** Team selector across all 35 teams that automatically blocks each team's final meeting stage (for example `IS1005c` or `TS3012d`) so the 4-section brief contains zero future leakage.
  - **Graph Explorer:** 2-ring concentric `WeightedGraph` layout (center meeting, 1-hop inner ring, 2-hop outer ring), stage color coding, edge weights and shared topic labels, amber Dijkstra shortest path, hover tooltips, left-click recenter, and right-click Dijkstra target selection.
  - **History Panel:** Persistent `HistoryLog` (`DoublyLinkedList` saved to `data/search_history.txt`) paired with `backHistory` and `forwardHistory` `Stack`s for Undo/Redo and one-click query replay.
- **UI Controls:** Global whole-screen and dot-grid zoom (`80%`–`135%` via `[-]`/`[+]` or `Ctrl+Scroll`), dark/light theme switcher, quarantine toggle (`Quarantine`/`Unblocked`), and Windows SAPI voice playback (`Listen`/`Stop`).

---

## Data Structures Used & Selection Justification

### End-to-End Pipeline

```text
User Query (SFML GUI)
  -> Trie (modules/Trie.h)                  [O(L) prefix autocomplete + 1-edit fallback]
  -> Stack (modules/Stack.h)                [O(1) Undo/Redo navigation state]
  -> HistoryLog (modules/HistoryLog.h)      [O(1) append to persistent session log]
  -> HashTable (modules/HashTable.h)        [O(1) avg stopword filter, global & per-team inverted indexes]
  -> BM25Ranker (modules/BM25Ranker.h)      [O(sum P_i) linear sorted AND/OR merge + BM25 + stage d>c>b>a]
  -> MaxHeap (modules/Heap.h)               [O(C log K) Top-K ranked hit extraction]
  -> DoublyLinkedList (DoublyLinkedList.h)  [O(1) prev/next context window t-1 <-> t <-> t+1]
  -> Queue (modules/Queue.h)                [FIFO queue for Graph BFS and Windows SAPI TTS playback]
  -> WeightedGraph (modules/Graph.h)        [BFS (Queue) + Dijkstra (MinHeap) meeting recommendations]
```

### Why Each Structure Was Chosen

| Data Structure | Category | Role in Project | Why Chosen Over Alternatives |
| :--- | :--- | :--- | :--- |
| **`MyString` & `DynamicArray<T>`** | Linear | Replaces `std::string` and `std::vector`; holds turn pointers and posting lists | Contiguous $O(1)$ random access by `turnId` and $2\times$ amortized growth without STL headers. |
| **`DoublyLinkedList` & `HistoryLog`** | Linear | Single-owner store for all `48,148` `TurnNode`s; persistent session history | $O(1)$ `prev`/`next` traversal for `[t-1, t, t+1]` dialogue bridging without duplicating strings across indexes; clean single-owner destructor cleanup. |
| **`Stack<T>`** | Linear | `backHistory` and `forwardHistory` navigation stacks | Natural LIFO model for $O(1)$ Undo/Redo across searches, pre-briefs, and graph jumps. |
| **`Queue<T>`** | Linear | Shared by `WeightedGraph::bfsRecommend` and `VoiceEngine` TTS playback | Natural FIFO ordering for level-order BFS rings and sequential utterance playback. |
| **`Trie`** | Non-Linear | 36-way prefix tree (`a-z`, `0-9`) for live search bar autocomplete | Lookup depends only on typed prefix length $O(L)$, independent of vocabulary size (`9,579` terms), faster than scanning arrays or hash buckets. |
| **`HashTable`** (`StopwordSet`, `InvertedIndex`, `TeamIndexTable`) | Non-Linear | Separate-chaining hash tables (`16,381` prime buckets + 35 team partitions) | Expected $O(1)$ stopword checks, term-to-posting lookups, and team-level routing (~1,300 turns scanned instead of 48,148). |
| **`MaxHeap` & `MinHeap`** | Non-Linear | Unified `BinaryHeap<T, IsMax>` plus in-place `manualHeapSortDesc` | Extracts Top-$K$ BM25 hits in $O(C \log K)$ without sorting all candidates, and gives $O(\log V)$ priority pops for Dijkstra. |
| **`WeightedGraph`** | Non-Linear | 138-vertex adjacency-list graph weighted by TF-IDF cosine + same-team links | Naturally models cross-meeting topical similarity and intra-team continuity for multi-hop BFS and Dijkstra shortest paths. |

---

## Time & Space Complexity

Let $M = 138$ meetings, $N = 48{,}148$ turns, $W = 708{,}925$ words, $V = 9{,}579$ unique terms, $L =$ query word length, $P_i =$ posting-list length, $C =$ candidate turns, $K = 24$ top hits, and $E = 414$ graph edges.

| Operation | Structures Used | Time Complexity | Space Complexity |
| :--- | :--- | :--- | :--- |
| Corpus Ingestion | `DoublyLinkedList`, `HashTable`, `TeamIndexTable`, `Trie` | $O(W \cdot L)$ | $O(N + W_{\text{postings}} + V \cdot L)$ |
| Prefix Autocomplete | `Trie` | $O(L + S \log S)$ ($S \le 120$) | $O(S)$ |
| Stopword / Term / Team Lookup | `HashTable` (`16,381` buckets) | $O(1)$ average, $O(V)$ worst | $O(B + V)$ |
| Posting-List AND / OR Merge | Sorted `DynamicArray<TurnNode*>` | $O(\sum P_i)$ two-pointer | $O(\sum P_i)$ |
| BM25 Scoring & Top-$K$ | `MaxHeap<SearchResult>` | $O(C \log K + C \cdot Q \log P)$ | $O(C)$ |
| Dialogue Context (`t-1..t+1`) | `DoublyLinkedList` | $O(1)$ per step | $O(1)$ |
| Graph Construction | `InvertedIndex`, `WeightedGraph`, `manualHeapSortDesc` | $O(V \cdot m^2 + M^2 \log M)$ | $O(M^2)$ build, $O(M + E)$ stored |
| BFS Recommendations | `WeightedGraph` + `Queue<int>` | $O(M + E)$ | $O(M)$ |
| Dijkstra Shortest Path | `WeightedGraph` + `MinHeap<DijkstraNode>` | $O((M + E) \log M)$ | $O(M)$ |

---

## Folder Structure

```text
/
├── modules/                      # Manual C++17 data structures and BM25 ranker
│   ├── MyString.h                # Custom char* string, stemming, and char helpers
│   ├── DynamicArray.h            # Custom 2x resizable array template
│   ├── DoublyLinkedList.h        # Single-owner TurnNode* list (prev <-> curr <-> next)
│   ├── HistoryLog.h              # Persistent DoublyLinkedList session history log
│   ├── Stack.h                   # Linked LIFO stack for Back/Forward history
│   ├── Queue.h                   # Linked FIFO queue for Graph BFS & SAPI TTS
│   ├── Trie.h                    # 36-way prefix tree for live autocomplete
│   ├── HashTable.h               # StopwordSet, InvertedIndex & TeamIndexTable
│   ├── Heap.h                    # Unified BinaryHeap (MaxHeap, MinHeap, Heap Sort)
│   ├── Graph.h                   # Weighted semantic graph (BFS + Dijkstra)
│   └── BM25Ranker.h              # Team/meeting-scoped AND/OR/SUBSTR + Okapi BM25
├── src/                          # Application controller, parser, GUI, voice & tests
│   ├── main.cpp                  # Entry point (interactive GUI & --screenshot mode)
│   ├── SystemUtils.h             # Manual line reader, UTF-16 conversion & QPC timers
│   ├── AppController.h/.cpp      # Coordinates all modules, async Gemini & history I/O
│   ├── TranscriptParser.h/.cpp   # Character-level parser for 138 AMI transcripts
│   ├── GUIManager.h/.cpp         # SFML 3.0.2 4-mode GUI, zoom & graph renderer
│   ├── VoiceEngine.h/.cpp        # Windows <sapi.h> asynchronous TTS + FIFO Queue
│   ├── GeminiClient.h/.cpp       # Optional <winhttp.h> Gemini client + offline fallback
│   └── test_runner.cpp           # 81 offline / 82 live unit, stress & corpus tests
├── data/                         # Corpus transcripts, configs & starter queries
│   ├── transcripts/              # 138 AMI plain-text meeting transcripts
│   ├── manifest.txt              # Ordered list of all 138 transcript files
│   ├── stopwords.txt             # Conversational AMI & English stopwords
│   ├── team_roles.txt            # Verified speaker roles across all 35 teams (140 rows)
│   └── test_queries.txt          # Starter queries and benchmark cases
├── docs/                         # Application UI screenshots
│   ├── gui_bento_hero.png
│   ├── gui_screenshot.png
│   ├── gui_brief_mode.png
│   ├── gui_light_graph.png
│   └── gui_history_mode.png
├── .env.example                  # Optional Gemini API template (copy to .env)
├── .gitignore                    # Ignores .env secrets, *.exe binaries & runtime logs
├── build.bat                     # Build script for Windows MSYS2 UCRT64 (g++ -Wall -Wextra)
├── requirements.txt              # Compiler, SFML 3.0.2 & library requirements
└── README.md                     # Project overview, architecture, and build guide
```

---

## Installation / How to Run

### Prerequisites (Windows + MSYS2 UCRT64)
1. Install MSYS2 (`C:\msys64`) and install GCC + **SFML 3.0.2** from the MSYS2 UCRT64 terminal:
   ```bash
   pacman -S --noconfirm mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-sfml
   ```
2. *(Optional)* Copy `.env.example` to `.env` and add your Gemini API key. If omitted, the engine runs fully offline with C++ BM25 synthesis.

### Compile & Run
```powershell
# 1. Optional: configure live Gemini synthesis
copy .env.example .env

# 2. Build both test_runner.exe and app.exe
.\build.bat

# 3. Run unit, memory-stress, and 138-transcript corpus benchmarks
.\test_runner.exe

# 4. Launch the SFML 3.0.2 GUI
.\app.exe
```

---

## Input Format & Sample Output

### Input Transcript Format (`data/transcripts/ES2002a.txt`)
```text
Meeting: ES2002a
Team: ES2002
Meeting number: 1 (a) of the team's four meetings
Speakers: Speaker A, Speaker B, Speaker C, Speaker D
Times: turn start time from the start of the recording (HH:MM:SS)
Source: AMI Meeting Corpus, CC BY 4.0

00:00:50 Speaker B
Okay. Right. Um well this is the kick-off meeting for our our project...
```

### Sample Test & Benchmark Output (`.\test_runner.exe`)
```text
[Test 1] MyString & DynamicArray...
[Test 2] DoublyLinkedList, Stack & Queue...
[Test 3] Trie, HashTable, MaxHeap/MinHeap & WeightedGraph...
[Test 4] Destructor, HistoryLog DLL & TeamIndexTable Tests...
[Test 5] Full 138 AMI Corpus Integration & Benchmarks...
  Corpus: 138 meetings, 48148 turns, 708925 words, 9579 vocab

=== CS-216 Project #2 Benchmark Report ===
Corpus: 138 meetings | 48148 turns | 708925 words | 9579 unique terms
Ingestion (DoublyLinkedList + TeamHashTable + Trie): 994.00 ms (Hash collisions: 2659)
Graph Construction (414 weighted edges): 100.00 ms
Trie Autocomplete (500 prefix queries): 7.83 ms
HashTable Inverted Index (50000 O(1) lookups): 7.47 ms (postings refs: 18350k)
Team-Partitioned BM25 + MaxHeap (160 searches): 218.16 ms (1.364 ms/query)
WeightedGraph BFS (Queue) + Dijkstra (MinHeap) x100: 13.09 ms

========================================
Tests Passed: 81 | Failed: 0   (82 | Failed: 0 with .env Gemini key)
========================================
```

---

## Code Highlights

### Single-Owner `TurnNode*` Storage & Context Window (`modules/DoublyLinkedList.h`)
```cpp
void getContextWindow(TurnNode* target, int radius,
                      DynamicArray<TurnNode*>& outWindow) const {
    outWindow.clear();
    if (!target) return;
    DynamicArray<TurnNode*> before(radius + 1);
    TurnNode* cur = target->prev;
    int steps = 0;
    while (cur != nullptr && steps < radius && cur->meetingId.equals(target->meetingId)) {
        before.pushBack(cur);
        cur = cur->prev;
        ++steps;
    }
    for (int i = before.size() - 1; i >= 0; --i) outWindow.pushBack(before[i]);
    outWindow.pushBack(target);
    cur = target->next;
    steps = 0;
    while (cur != nullptr && steps < radius && cur->meetingId.equals(target->meetingId)) {
        outWindow.pushBack(cur);
        cur = cur->next;
        ++steps;
    }
}
```

### Sorted AND-with-OR Fallback & Stage Precedence (`modules/BM25Ranker.h`)
```cpp
if (andHits.size() >= topK || queryTerms.size() == 1) {
    candidates = andHits;
    outDiag.usedOrFallback = false;
} else {
    outDiag.usedOrFallback = true;
    // Linear two-pointer sorted union across filtered posting lists
    for (int i = 0; i < filteredPerTerm.size(); ++i) { ... }
}
```

---

## Performance Notes & Future Improvements

- **Measured Runtime:** Full ingestion of all 138 transcripts (`48,148` turns, `708,925` words) and construction of the 414-edge TF-IDF cosine graph completes in ~`1.1 s`, while team-partitioned BM25 queries average **`1.364 ms/query`** and Trie autocomplete averages **`0.016 ms/query`**.
- **Memory Ownership:** Dialogue text is allocated once inside `DoublyLinkedList`; the inverted indexes, `TeamIndexTable`, `MaxHeap`, and lookup tables store only `TurnNode*` pointers, avoiding redundant string copies and ensuring clean teardown in `~DoublyLinkedList()`.
- **Future Improvements:**
  - Add a `CircularQueue` audio input buffer (`sfml-audio`) for offline voice queries.
  - Export selected search hits, pre-briefs, and Dijkstra trails to `.txt` or `.csv` reports.
  - Add click-and-drag panning on the SFML `WeightedGraph` explorer canvas.
