# AI-Powered Intelligent Search and Recommendation System

<p align="center">
  <img src="https://img.shields.io/badge/Language-C%2B%2B17%20(No%20STL)-00599C?style=for-the-badge&logo=cplusplus&logoColor=white" alt="C++17 No STL"/>
  <img src="https://img.shields.io/badge/GUI-SFML%203.0.2%20(2--Tab)-8CC445?style=for-the-badge&logo=sfml&logoColor=white" alt="SFML 3.0.2 2-Tab GUI"/>
  <img src="https://img.shields.io/badge/Course-CS--216%20Project%20%232-FF6B4A?style=for-the-badge&logoColor=white" alt="CS-216 Project #2"/>
  <img src="https://img.shields.io/badge/Data%20Structures-9%20Manual%20DSs-8AB4F8?style=for-the-badge" alt="9 Manual Data Structures"/>
  <img src="https://img.shields.io/badge/Tests-90%20Passed%20%7C%200%20Failed-2EA043?style=for-the-badge" alt="90 Passed 0 Failed"/>
</p>

**CS-216 Data Structures | Semester Project #2 | Clean Textbook Edition**  
**Domain:** NLP and Information Retrieval  
**Faculty of Computing and AI, Air University**

## Application Screenshots (2-Tab SFML 3.0.2 GUI)

<div align="center">
  <img src="docs/gui_search.png" alt="Tab 1: Search Workspace with Trie Autocomplete, Starter Queries, Synthesis, Top-10 BM25 Hits, and [t-1, t, t+1] Context" width="49%"/>
  <img src="docs/gui_graph.png" alt="Tab 2: Graph Explorer with 2-Ring BFS Recommendations and Dijkstra Shortest Path" width="49%"/>
  <p><em>Compact 2-Tab Light Editorial interface: <strong>Search Workspace</strong> (left) and <strong>WeightedGraph Explorer</strong> (right)</em></p>
</div>

---

## Group Members

| Member | Name | Roll No. | Primary Modules |
| :--- | :--- | :--- | :--- |
| **Member 1** | **Kamran Ahmed** | `2503607` | Linear Data Structures (`MyString`, `DynamicArray`, `DoublyLinkedList`, `Stack`, `Queue`), `TranscriptParser`, Memory Management |
| **Member 2** | **Abdullah Saqib** | `2503613` | Non-Linear Data Structures & Ranking (`Trie`, `HashTable` / `TeamIndexTable`, `MaxHeap` / `MinHeap`, `BM25Ranker`, `WeightedGraph` BFS & Dijkstra) |
| **Member 3** | **M Ashmaad Rashid** | `2503617` | 2-Tab SFML 3.0.2 GUI (`GUIManager`), `VoiceEngine` (`<sapi.h>` TTS), Optional `GeminiClient` (`<winhttp.h>`), `test_runner.cpp` & Documentation |

---

## Overview

This project is an **AI-Powered Intelligent Search and Recommendation System** refactored into the streamlined **Clean Textbook Edition** using **C++17 with zero STL containers or algorithms** and a compact **2-Tab SFML 3.0.2** desktop interface. It indexes a **reduced and denoised corpus of 27 real design-team transcripts** from the AMI Meeting Corpus across **7 teams** (`ES2003`, `ES2012`, `ES2015`, `IS1002`, `TS3006`, `TS3008`, `TS3009`), containing **8,739 denoised dialogue turns** (down from 11,163 raw turns in those meetings / 138 raw meetings), **146,567 words**, **4,777 unique non-stopword terms**, and **81 weighted semantic graph edges**.

The architecture removes heavy non-essential UI and mode bloat (Pre-Brief mode, Quarantine logic, `HistoryLog` / History tab, Dark theme toggle, whole-screen zoom, and the slide-out Evidence drawer) so every data structure maps cleanly to a core textbook concept: live `Trie` autocomplete, `Stack` Back navigation, $O(1)$ `TeamIndexTable` + `InvertedIndex` retrieval, `MaxHeap` Top-10 Okapi BM25 ranking with temporal stage precedence (`d > c > b > a`), `DoublyLinkedList` `[t-1, t, t+1]` context bridging, `WeightedGraph` 1-hop/2-hop BFS (`Queue`) and Dijkstra shortest paths (`MinHeap`), optional `GeminiClient` synthesis, and minimal Windows SAPI voice playback (`VoiceEngine`).

All storage structures, string routines, sorting algorithms, and graph traversals are written manually using raw pointers, dynamic allocation, and explicit destructors. None of `<vector>`, `<list>`, `<forward_list>`, `<deque>`, `<array>`, `<stack>`, `<queue>`, `<set>`, `<unordered_set>`, `<map>`, `<unordered_map>`, `<algorithm>`, `<numeric>`, `<regex>`, `<filesystem>`, `<sstream>`, `<string>`, `<cstring>`, or `<cctype>` are used in `modules/` or `src/`.

---

## Tech Stack

- **Language:** C++17 (Zero-STL containers, algorithms, or `std::string`)
- **GUI:** SFML 3.0.2 (`mingw-w64-ucrt-x86_64-sfml`) — Compact 2-Tab Light Editorial UI
- **9 Core Manual Data Structures (5 Linear + 4 Non-Linear) + `BM25Ranker`:**
  - **Linear:** `MyString`, `DynamicArray<T>`, `DoublyLinkedList`, `Stack<T>`, `Queue<T>`
  - **Non-Linear:** `Trie`, `HashTable` (`StopwordSet`, `InvertedIndex`, `TeamIndexTable`), `BinaryHeap` (`MaxHeap<T>`, `MinHeap<T>`, `manualHeapSortDesc`/`Asc`), `WeightedGraph`
  - **Ranking:** `BM25Ranker` (Porter-lite stemming, US/UK alignment, sorted AND/OR merge + substring fallback)
- **Windows Platform APIs:**
  - `<winhttp.h>` for the small optional `GeminiClient` (runs 100% offline via deterministic C++ fallback by default; uses `.env` `GEMINI_API_KEY` when provided) scoped strictly to:
    1. **Better sentence formation** (`Summary:`)
    2. **Cross-meeting decisions** (`Decisions:`)
    3. **Raw transcript tone cues** (`Tone Cues:`)
  - `<sapi.h>` for minimal asynchronous Windows SAPI text-to-speech playback (`VoiceEngine`) backed by `Queue<MyString>`

---

## Key Features

- **Reduced & Denoised 27-Meeting Corpus (`data/`):**
  - Covers **7 AMI teams** across all three recording sites (`ES2003`, `ES2012`, `ES2015`, `IS1002`, `TS3006`, `TS3008`, `TS3009`) with **28 verified speaker role entries** (`data/team_roles.txt`) and **8 starter test queries** (`data/test_queries.txt`).
  - Cleaned deterministically: stripped hesitation fillers (`um`, `uh`, `erm`, `hmm`, etc.), collapsed immediate word stutters (`the the` -> `the`), dropped pure backchannel micro-turns while preserving decisive short answers (`"No."`, `"Yes."`), and merged consecutive same-speaker micro-fragments within `<= 3` seconds (reducing raw turns from `11,163` to **`8,739`** denoised turns).
- **Fast Team & Meeting-Scoped BM25 Retrieval:** Queries mentioning a team (e.g., `TS3006`) or meeting ID (e.g., `ES2012a`) route in $O(1)$ via `TeamIndexTable` to that team's `InvertedIndex`, applying `myStemToken` stemming, US/UK spelling alignment (`favorite`/`favourite`), sorted posting-list AND-with-OR merge, raw substring fallback, and `MaxHeap` Top-10 extraction.
- **Compact 2-Tab SFML 3.0.2 GUI:**
  - **Tab 1 — Search Workspace:** Team scope selector (`AUTO`, `ALL`, or any of the 7 teams), search input with live `Trie` prefix autocomplete + 1-edit backspace fallback, `< Back` button (`Stack<HistoryEntry>`), 8 clickable starter query chips, structured synthesis card (`Summary:`, `Decisions:`, `Tone Cues:`) with `Listen`/`Stop`/`Inspect in Graph ->` controls, scrollable **Top-10 BM25 Hits**, and inline **`[t-1, t, t+1]` Context Window** with `Speak Context`/`Stop` SAPI controls.
  - **Tab 2 — Graph Explorer:** 2-ring concentric `WeightedGraph` canvas (`1-hop` inner ring, `2-hop` outer ring), stage color coding (`a`=blue, `b`=coral, `c`=green, `d`=amber), edge weights and shared topic labels, amber **Dijkstra shortest path** (`MinHeap`), team session chips, ranked **BFS recommendations** (`Queue`), left-click recenter, and right-click Dijkstra target selection.

---

## Data Structures Used & Selection Justification

### End-to-End Pipeline

```text
User Query (2-Tab SFML GUI)
  -> Trie (modules/Trie.h)                  [O(L) prefix autocomplete + 1-edit fallback]
  -> Stack (modules/Stack.h)                [O(1) < Back navigation state]
  -> HashTable (modules/HashTable.h)        [O(1) avg stopword filter, global & 7 team indexes]
  -> BM25Ranker (modules/BM25Ranker.h)      [O(sum P_i) linear sorted AND/OR merge + BM25 + stage d>c>b>a]
  -> MaxHeap (modules/Heap.h)               [O(C log K) Top-10 ranked hit extraction]
  -> DoublyLinkedList (DoublyLinkedList.h)  [O(1) prev/next context window t-1 <-> t <-> t+1]
  -> GeminiClient (src/GeminiClient.cpp)    [Offline C++ fallback or optional .env Gemini: Summary, Decisions, Tone Cues]
  -> Queue (modules/Queue.h)                [FIFO queue for Graph BFS and Windows SAPI TTS playback]
  -> WeightedGraph (modules/Graph.h)        [BFS (Queue) + Dijkstra (MinHeap) meeting recommendations]
```

### Why Each Structure Was Chosen

| Data Structure | Category | Role in Project | Why Chosen Over Alternatives |
| :--- | :--- | :--- | :--- |
| **`MyString` & `DynamicArray<T>`** | Linear | Replaces `std::string` and `std::vector`; holds turn pointers and posting lists | Contiguous $O(1)$ random access by `turnId` and $2\times$ amortized growth without STL headers. |
| **`DoublyLinkedList`** | Linear | Single-owner store for all `8,739` `TurnNode`s | $O(1)$ `prev`/`next` traversal for `[t-1, t, t+1]` dialogue bridging without duplicating strings across indexes; clean single-owner destructor cleanup. |
| **`Stack<T>`** | Linear | `backHistory` stack for `< Back` navigation | Natural LIFO model for $O(1)$ Back restoration of previous queries, filters, and selections. |
| **`Queue<T>`** | Linear | Shared by `WeightedGraph::bfsRecommend` and `VoiceEngine` TTS playback | Natural FIFO ordering for level-order BFS rings and sequential SAPI utterance playback. |
| **`Trie`** | Non-Linear | 36-way prefix tree (`a-z`, `0-9`) for live search bar autocomplete | Lookup depends only on typed prefix length $O(L)$, independent of vocabulary size (`4,777` terms), faster than scanning arrays or hash buckets. |
| **`HashTable`** (`StopwordSet`, `InvertedIndex`, `TeamIndexTable`) | Non-Linear | Separate-chaining hash tables (`16,381` prime buckets + 7 team partitions) | Expected $O(1)$ stopword checks, term-to-posting lookups, and team-level routing (~1,250 turns scanned instead of 8,739). |
| **`MaxHeap` & `MinHeap`** | Non-Linear | Unified `BinaryHeap<T, IsMax>` plus in-place `manualHeapSortDesc` | Extracts Top-10 BM25 hits in $O(C \log K)$ without sorting all candidates, and gives $O(\log V)$ priority pops for Dijkstra. |
| **`WeightedGraph`** | Non-Linear | 27-vertex adjacency-list graph (`81` edges) weighted by TF-IDF cosine + same-team links | Naturally models cross-meeting topical similarity and intra-team continuity for multi-hop BFS and Dijkstra shortest paths. |

---

## Time & Space Complexity

Let $M = 27$ meetings, $N = 8{,}739$ turns, $W = 146{,}567$ words, $V = 4{,}777$ unique terms, $L =$ query word length, $P_i =$ posting-list length, $C =$ candidate turns, $K = 10$ top hits, and $E = 81$ graph edges.

| Operation | Structures Used | Time Complexity | Space Complexity |
| :--- | :--- | :--- | :--- |
| Corpus Ingestion | `DoublyLinkedList`, `HashTable`, `TeamIndexTable`, `Trie` | $O(W \cdot L)$ | $O(N + W_{\text{postings}} + V \cdot L)$ |
| Prefix Autocomplete | `Trie` | $O(L + S \log S)$ ($S \le 120$) | $O(S)$ |
| Stopword / Term / Team Lookup | `HashTable` (`16,381` buckets) | $O(1)$ average, $O(V)$ worst | $O(B + V)$ |
| Posting-List AND / OR Merge | Sorted `DynamicArray<TurnNode*>` | $O(\sum P_i)$ two-pointer | $O(\sum P_i)$ |
| BM25 Scoring & Top-10 | `MaxHeap<SearchResult>` | $O(C \log K + C \cdot Q \log P)$ | $O(C)$ |
| Dialogue Context (`t-1..t+1`) | `DoublyLinkedList` | $O(1)$ per step | $O(1)$ |
| Graph Construction | `InvertedIndex`, `WeightedGraph`, `manualHeapSortDesc` | $O(V \cdot m^2 + M^2 \log M)$ | $O(M^2)$ build, $O(M + E)$ stored |
| BFS Recommendations | `WeightedGraph` + `Queue<int>` | $O(M + E)$ | $O(M)$ |
| Dijkstra Shortest Path | `WeightedGraph` + `MinHeap<DijkstraNode>` | $O((M + E) \log M)$ | $O(M)$ |

---

## Folder Structure

```text
/
├── modules/                      # 9 Manual C++17 data structures + BM25 ranker (Zero-STL)
│   ├── MyString.h                # Custom char* string, stemming, US/UK alignment & char helpers
│   ├── DynamicArray.h            # Custom 2x resizable array template
│   ├── DoublyLinkedList.h        # Single-owner TurnNode* list (prev <-> curr <-> next)
│   ├── Stack.h                   # Linked LIFO stack for < Back navigation
│   ├── Queue.h                   # Linked FIFO queue for Graph BFS & SAPI TTS
│   ├── Trie.h                    # 36-way prefix tree + 1-edit backspace fallback
│   ├── HashTable.h               # StopwordSet, InvertedIndex & TeamIndexTable
│   ├── Heap.h                    # Unified BinaryHeap (MaxHeap, MinHeap, Heap Sort)
│   ├── Graph.h                   # Weighted semantic graph (BFS + Dijkstra)
│   └── BM25Ranker.h              # Team/meeting-scoped AND/OR/SUBSTR + Okapi BM25
├── src/                          # Application controller, parser, 2-tab GUI, voice & tests
│   ├── main.cpp                  # Entry point (2-tab GUI & --screenshot mode)
│   ├── SystemUtils.h             # Manual line reader, UTF-16 conversion & QPC timers
│   ├── AppController.h/.cpp      # Coordinates all modules, async Gemini & thread lifecycle
│   ├── TranscriptParser.h/.cpp   # Character-level parser for 27 denoised AMI transcripts
│   ├── GUIManager.h/.cpp         # Compact 2-Tab SFML 3.0.2 GUI (Search + Graph Explorer)
│   ├── VoiceEngine.h/.cpp        # Minimal Windows <sapi.h> async TTS + FIFO Queue
│   ├── GeminiClient.h/.cpp       # Optional <winhttp.h> Gemini client + deterministic offline fallback
│   └── test_runner.cpp           # 10-suite verification & benchmark runner (90 offline tests)
├── data/                         # Denoised corpus transcripts, configs & starter queries
│   ├── transcripts/              # 27 denoised AMI plain-text meeting transcripts
│   ├── manifest.txt              # Ordered list of all 27 retained transcript files
│   ├── stopwords.txt             # Conversational AMI & English stopwords (163 entries)
│   ├── team_roles.txt            # Verified speaker roles across all 7 teams (28 rows)
│   └── test_queries.txt          # 8 starter queries covering all 7 teams + global search
├── docs/                         # 2-Tab SFML GUI screenshots
│   ├── gui_search.png            # Tab 1: Search Workspace screenshot
│   └── gui_graph.png             # Tab 2: Graph Explorer screenshot
├── .env.example                  # Optional Gemini API template (copy to .env)
├── .gitignore                    # Ignores .env secrets, *.exe binaries & runtime logs
├── build.bat                     # Build script for Windows MSYS2 UCRT64 (g++ -Wall -Wextra)
├── requirements.txt              # Compiler, SFML 3.0.2 & library requirements
└── README.md                     # Project overview, architecture, and build guide
```

---

## Installation / How to Run & Verify

### Prerequisites (Windows + MSYS2 UCRT64)
1. Install MSYS2 (`C:\msys64`) and install GCC + **SFML 3.0.2** from the MSYS2 UCRT64 terminal:
   ```bash
   pacman -S --noconfirm mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-sfml
   ```
2. *(Optional)* Copy `.env.example` to `.env` and add your `GEMINI_API_KEY`. If omitted, the engine runs 100% offline using the deterministic C++ synthesis fallback.

### Compile, Test & Run
```powershell
# 1. Optional: configure live Gemini synthesis
copy .env.example .env

# 2. Build both test_runner.exe and app.exe
.\build.bat

# 3. Run unit, memory-stress, and 27-transcript corpus benchmarks (90/0 passing)
.\test_runner.exe

# 4. Regenerate the 2-Tab GUI screenshots (docs/gui_search.png & docs/gui_graph.png)
.\app.exe --screenshot

# 5. Launch the 2-Tab SFML 3.0.2 GUI
.\app.exe
```

### Zero-STL Header Compliance Check
```powershell
Select-String -Path "modules\*.h","src\*.h","src\*.cpp" -Pattern '#include\s*<(vector|list|forward_list|deque|array|stack|queue|set|unordered_set|map|unordered_map|algorithm|numeric|regex|filesystem|sstream|string|cstring|cctype)>'
```
Expected output: **zero matches**.

---

## Input Format & Sample Output

### Input Transcript Format (`data/transcripts/ES2003a.txt`)
```text
Meeting: ES2003a
Team: ES2003
Meeting number: 1 (a) of the team's four meetings
Speakers: Speaker A, Speaker B, Speaker C, Speaker D
Times: turn start time from the start of the recording (HH:MM:SS)
Source: AMI Meeting Corpus, CC BY 4.0

00:00:01 Speaker B
Okay, well I think we're ready to begin. Right, my name's Adam Duguid, we're here because of real reaction, we have in the group
```

### Sample Test & Benchmark Output (`.\test_runner.exe`)
```text
[Suite 1] All 9 Manual Data Structures...
[Suite 2] Memory-Stress Allocation/Destruction (20 cycles)...
[Suite 3] Denoised 27-Meeting / 7-Team Corpus Ingestion...
  Corpus: 27 meetings, 7 teams, 8739 turns, 146567 words, 4777 vocab, 81 graph edges
[Suite 4] Trie Autocomplete + 1-Edit Fallback...
[Suite 5] BM25Ranker Top-10, TeamIndexTable, ES2012a & TS3006...
[Suite 6] [t-1, t, t+1] Context Lookup...
[Suite 7] Stack goBack Restoration...
[Suite 8] WeightedGraph 1-hop/2-hop BFS & Dijkstra...
[Suite 9] GeminiClient Offline Fallback & Optional Live Check...
  [LLM] .env not configured -> verified deterministic offline C++ fallback.
[Suite 10] VoiceEngine Headless Safety & Benchmark Log...

=== CS-216 Project #2 Benchmark Report ===
Corpus: 27 meetings | 8739 turns | 146567 words | 4777 unique terms
Ingestion (DoublyLinkedList + TeamHashTable + Trie): 83.00 ms (Hash collisions: 764)
Graph Construction (81 weighted edges): 2.00 ms
Trie Autocomplete (500 prefix queries): 4.52 ms
HashTable Inverted Index (50000 O(1) lookups): 3.61 ms (postings refs: 3390k)
Team-Partitioned BM25 + MaxHeap (160 searches): 31.98 ms (0.200 ms/query)
WeightedGraph BFS (Queue) + Dijkstra (MinHeap) x100: 4.07 ms

========================================
Tests Passed: 90 | Failed: 0
========================================
```
*(When `.env` includes a valid `GEMINI_API_KEY`, Suite 9 executes 2 additional live WinHTTP assertions for `92 Passed | 0 Failed`.)*

---

## Code Highlights

### Single-Owner `TurnNode*` Storage & `[t-1, t, t+1]` Context Window (`modules/DoublyLinkedList.h`)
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

### Sorted AND-with-OR Fallback & Top-10 `MaxHeap` Extraction (`modules/BM25Ranker.h`)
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

- **Measured Runtime:** Full ingestion of the 27 denoised transcripts (`8,739` turns, `146,567` words) and construction of the `81`-edge TF-IDF cosine graph completes in **`85 ms`**, while team-partitioned BM25 + `MaxHeap` queries average **`0.200 ms/query`** and `Trie` autocomplete averages **`0.009 ms/query`**.
- **Memory Ownership:** Dialogue text is allocated once inside `DoublyLinkedList`; the inverted indexes, `TeamIndexTable`, `MaxHeap`, and lookup tables store only `TurnNode*` pointers, avoiding redundant string copies and ensuring clean teardown in `~DoublyLinkedList()`.
- **Future Improvements:**
  - Add a `CircularQueue` audio input buffer (`sfml-audio`) for offline voice queries.
  - Export Top-10 search hits, `[t-1, t, t+1]` context windows, and Dijkstra trails to `.txt` or `.csv` reports.
  - Add click-and-drag panning on the SFML `WeightedGraph` explorer canvas.
