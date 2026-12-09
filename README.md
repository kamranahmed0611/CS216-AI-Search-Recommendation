# AI-Powered Intelligent Search and Recommendation System

<p align="center">
  <img src="https://img.shields.io/badge/Language-C%2B%2B17%20(No%20STL)-00599C?style=for-the-badge&logo=cplusplus&logoColor=white" alt="C++17 No STL"/>
  <img src="https://img.shields.io/badge/RAG-100%25%20Local%20C%2B%2B-168A56?style=for-the-badge" alt="100% Local C++ RAG"/>
  <img src="https://img.shields.io/badge/GUI-SFML%203.0.2%20(2--Tab)-8CC445?style=for-the-badge&logo=sfml&logoColor=white" alt="SFML 3.0.2 2-Tab GUI"/>
  <img src="https://img.shields.io/badge/Data%20Structures-9%20Manual%20DSs-8AB4F8?style=for-the-badge" alt="9 Manual Data Structures"/>
  <img src="https://img.shields.io/badge/Tests-133%20Passed%20%7C%200%20Failed-2EA043?style=for-the-badge" alt="133 Passed 0 Failed"/>
</p>

**CS-216 Data Structures | Semester Project #2 | Fall 2026**  
**Domain:** NLP and Information Retrieval  
**Faculty of Computing and AI, Air University**

## Application Screenshots (2-Tab SFML 3.0.2 Light Editorial GUI)

<div align="center">
  <img src="docs/gui_search.png" alt="Tab 1: Conversational Search UI with Collapsible Thinking Trace and Grounded Pure-C++ Answer" width="49%"/>
  <img src="docs/gui_graph.png" alt="Tab 2: Interactive 27-Meeting Clustered Graph Explorer with Pan/Zoom, Filters, BFS, and Dijkstra" width="49%"/>
  <p><em>Light Editorial 2-Tab interface: <strong>Conversational Search &amp; Thinking Trace</strong> (left) and <strong>Interactive WeightedGraph Explorer</strong> (right)</em></p>
</div>

---

## Group Members

| Member | Name | Roll No. | Primary Modules |
| :--- | :--- | :--- | :--- |
| **Member 1** | **Kamran Ahmed** | `2503607` | Linear Data Structures (`MyString`, `DynamicArray`, `DoublyLinkedList`, `Stack`, `Queue`), `TranscriptParser`, Memory Management |
| **Member 2** | **Abdullah Saqib** | `2503613` | Non-Linear Data Structures & IR (`Trie`, `HashTable` / `TeamIndexTable`, `MaxHeap` / `MinHeap`, `BM25Ranker`, `WeightedGraph` BFS & Dijkstra) |
| **Member 3** | **M Ashmaad Rashid** | `2503617` | 2-Tab SFML 3.0.2 GUI (`GUIManager`), `GroundedSynthesizer`, `VoiceEngine` (`<sapi.h>` TTS), `test_runner.cpp` & Documentation |

---

## Overview

This project is an **AI-Powered Intelligent Search and Recommendation System** built in **pure C++17 with zero STL containers or algorithms** and a clean **2-Tab SFML 3.0.2** Light Editorial desktop interface. It runs **100% offline in local C++** (with no external LLM APIs or keys required) over a **denoised corpus of 27 real design-team transcripts** from the AMI Meeting Corpus across **7 teams** (`ES2003`, `ES2012`, `ES2015`, `IS1002`, `TS3006`, `TS3008`, `TS3009`), containing **8,739 dialogue turns**, **140,063 words**, **4,858 unique non-stopword terms**, and **81 weighted semantic graph edges**.

Every storage structure, tokenizer, stemmer, ranker, synthesizer, and graph traversal is written manually using raw pointers, dynamic allocation, and explicit destructors. None of `<vector>`, `<list>`, `<forward_list>`, `<deque>`, `<array>`, `<stack>`, `<queue>`, `<set>`, `<unordered_set>`, `<map>`, `<unordered_map>`, `<algorithm>`, `<numeric>`, `<regex>`, `<filesystem>`, `<sstream>`, `<string>`, `<cstring>`, or `<cctype>` are used in `modules/` or `src/`.

---

## Tech Stack

- **Language:** C++17 (no STL containers, algorithms, or `std::string`)
- **GUI:** SFML 3.0.2 (`mingw-w64-ucrt-x86_64-sfml`) — 2-Tab Light Editorial interface
- **9 Core Manual Data Structures (5 Linear + 4 Non-Linear) + Grounded IR Engine:**
  - **Linear:** `MyString`, `DynamicArray<T>`, `DoublyLinkedList`, `Stack<T>`, `Queue<T>`
  - **Non-Linear:** `Trie`, `HashTable` (`StopwordSet`, `InvertedIndex`, `TeamIndexTable`), `BinaryHeap` (`MaxHeap<T>`, `MinHeap<T>`, `manualHeapSortDesc`/`Asc`), `WeightedGraph`
  - **Retrieval & Grounded Synthesis:** `BM25Ranker` (contraction & decimal tokenization, Porter-lite stemming, US/UK alignment, bidirectional spoken-number↔numeral matching, fail-closed unknown-ID guard, strict grounding gate) + `GroundedSynthesizer` (cited extractive answers, decision progression, `[t-1, t, t+1]` dialogue cues, ASR cleanup)
- **Windows Platform API:**
  - `<sapi.h>` for asynchronous Windows SAPI text-to-speech playback (`VoiceEngine`) backed by `Queue<MyString>`

---

## Key Features

- **Denoised 27-Meeting Corpus (`data/`):**
  - Covers **7 AMI teams** (`ES2003`, `ES2012`, `ES2015`, `IS1002`, `TS3006`, `TS3008`, `TS3009`) with **28 verified speaker role entries** (`data/team_roles.txt`) and **8 starter queries** (`data/test_queries.txt`).
  - Cleaned to remove hesitation fillers (`um`, `uh`, `erm`, `hmm`), collapse duplicate stutters, drop pure backchannel micro-turns while preserving decisive short replies (`"Yes."`, `"No."`), and merge consecutive same-speaker fragments within `<= 3s` (`11,163` -> `8,739` turns).
- **Strictly Grounded Pure-C++ RAG Pipeline:**
  - Handles contractions (`don't`, `Adam's`), decimals (`12.50`, `12.20`), US/UK spelling (`favorite`/`favourite`), and spoken numbers (`"89"` <-> `"eighty nine"`).
  - Routes team/meeting-scoped queries in $O(1)$ via `TeamIndexTable`, merges postings with linear two-pointer AND/OR, extracts Top-10 via `MaxHeap`, and bridges `[t-1, t, t+1]` context via `DoublyLinkedList`.
  - Enforces a strict grounding gate (`hasSufficientEvidence`) and fail-closed unknown-ID checks (`TS9999`, `ES2012z`): queries without corpus support explicitly return an **Insufficient Evidence** response instead of guessing.
- **2-Tab Light Editorial SFML 3.0.2 GUI:**
  - **Tab 1 — Conversational Search:** Uncrowded chat layout separating right-aligned **Question** bubbles from left-aligned **Grounded Pure-C++ Answer** cards (`Decision Progression`, `Dialogue Cues [t-1, t, t+1]`, `Listen`/`Stop`, `Inspect in Graph ->`), with an inline **Thinking & Retrieval Trace** above each answer (collapsed by default; click to inspect real QPC timings, retrieval diagnostics, clickable `#1..#10` verbatim hits, and inline `[t-1, t, t+1]` context) plus a sticky bottom composer with `AUTO`/team selector, `Tab` `Trie` autocomplete, `< Back` (`Stack`), `x Clear`, and `Starters`.
  - **Tab 2 — Interactive Graph Explorer:** Displays all **27 meetings** grouped into **7 team clusters** and **92 deduplicated edges** with drag-to-pan, scroll & `-`/`Reset`/`+` zoom (`0.55x..2.60x`), team filters, minimum edge-weight filters (`All >=0`, `>=15`, `>=25`, `>=35`), left-click node inspection, right-click / button **Dijkstra shortest path** (`MinHeap`), **BFS recommendations** (`Queue`), and **`Search Related Query ->`** jumping straight back to Search.

---

## Data Structures Used & Selection Justification

### End-to-End Pipeline

```text
User Query (2-Tab SFML GUI)
  -> Trie (modules/Trie.h)                        [O(L) prefix autocomplete + 1-edit fallback]
  -> Stack (modules/Stack.h)                      [O(1) < Back navigation history]
  -> HashTable (modules/HashTable.h)              [O(1) avg stopword filter, global & 7 team indexes]
  -> BM25Ranker (modules/BM25Ranker.h)            [O(sum P_i) sorted AND/OR merge + BM25 + stage d>c>b>a + grounding gate]
  -> MaxHeap (modules/Heap.h)                     [O(C log K) Top-10 ranked hit extraction]
  -> DoublyLinkedList (modules/DoublyLinkedList.h)[O(1) prev/next context window t-1 <-> t <-> t+1]
  -> GroundedSynthesizer (GroundedSynthesizer.cpp)[100% local C++ cited answer, decision progression & dialogue cues]
  -> Queue (modules/Queue.h)                      [FIFO queue for Graph BFS and Windows SAPI TTS playback]
  -> WeightedGraph (modules/Graph.h)              [BFS (Queue) + Dijkstra (MinHeap) meeting recommendations]
```

### Why Each Structure Was Chosen

| Data Structure | Category | Role in Project | Why Chosen Over Alternatives |
| :--- | :--- | :--- | :--- |
| **`MyString` & `DynamicArray<T>`** | Linear | Replaces `std::string` and `std::vector`; stores turn pointers and posting lists | Contiguous $O(1)$ random access by `turnId` and $2\times$ amortized growth without STL headers. |
| **`DoublyLinkedList`** | Linear | Single-owner store for all `8,739` `TurnNode`s | $O(1)$ `prev`/`next` traversal for `[t-1, t, t+1]` dialogue bridging without duplicating strings across indexes; clean single-owner destructor cleanup. |
| **`Stack<T>`** | Linear | `backHistory` stack for `< Back` navigation | Natural LIFO model for $O(1)$ restoration of previous queries, filters, and selections. |
| **`Queue<T>`** | Linear | Shared by `WeightedGraph::bfsRecommend` and `VoiceEngine` TTS playback | Natural FIFO ordering for level-order BFS rings and sequential SAPI utterance playback. |
| **`Trie`** | Non-Linear | 36-way prefix tree (`a-z`, `0-9`) for live search bar autocomplete | Lookup depends only on typed prefix length $O(L)$, independent of vocabulary size (`4,858` terms), faster than scanning arrays or hash buckets. |
| **`HashTable`** (`StopwordSet`, `InvertedIndex`, `TeamIndexTable`) | Non-Linear | Separate-chaining hash tables (`16,381` prime buckets + 7 team partitions) | Expected $O(1)$ stopword checks, term-to-posting lookups, and team-level routing (~1,250 turns scanned instead of 8,739). |
| **`MaxHeap` & `MinHeap`** | Non-Linear | Unified `BinaryHeap<T, IsMax>` plus in-place `manualHeapSortDesc` | Extracts Top-10 BM25 hits in $O(C \log K)$ without sorting all candidates, and gives $O(\log V)$ priority pops for Dijkstra. |
| **`WeightedGraph`** | Non-Linear | 27-vertex adjacency-list graph (`81` directed / `92` deduplicated visual edges) weighted by TF-IDF cosine + same-team links | Naturally models cross-meeting topical similarity and intra-team continuity for multi-hop BFS and Dijkstra shortest paths. |

---

## Time & Space Complexity

Let $M = 27$ meetings, $N = 8{,}739$ turns, $W = 140{,}063$ words, $V = 4{,}858$ unique terms, $L =$ query word length, $P_i =$ posting-list length, $C =$ candidate turns, $K = 10$ top hits, and $E = 81$ graph edges.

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
│   ├── MyString.h                # Custom char* string, stemming, US/UK alignment & helpers
│   ├── DynamicArray.h            # Custom 2x resizable array template
│   ├── DoublyLinkedList.h        # Single-owner TurnNode* list (prev <-> curr <-> next)
│   ├── Stack.h                   # Linked LIFO stack for < Back navigation
│   ├── Queue.h                   # Linked FIFO queue for Graph BFS & SAPI TTS
│   ├── Trie.h                    # 36-way prefix tree + 1-edit backspace fallback
│   ├── HashTable.h               # StopwordSet, InvertedIndex & TeamIndexTable
│   ├── Heap.h                    # Unified BinaryHeap (MaxHeap, MinHeap, Heap Sort)
│   ├── Graph.h                   # Weighted semantic graph (BFS + Dijkstra)
│   └── BM25Ranker.h              # Team/meeting-scoped AND/OR + Okapi BM25 + grounding gate
├── src/                          # Application controller, parser, synthesizer, GUI, voice & tests
│   ├── main.cpp                  # Entry point (2-tab GUI & --screenshot capture mode)
│   ├── SystemUtils.h             # Manual line reader, UTF-16 conversion & QPC timers
│   ├── AppController.h/.cpp      # Pipeline coordinator, real QPC trace steps & query jump
│   ├── TranscriptParser.h/.cpp   # Character-level parser for 27 denoised AMI transcripts
│   ├── GroundedSynthesizer.h/.cpp# Pure-C++ grounded synthesis, ASR cleanup & speech formatting
│   ├── GUIManager.h/.cpp         # 2-Tab Light Editorial SFML 3.0.2 GUI (Search + Graph)
│   ├── VoiceEngine.h/.cpp        # Windows <sapi.h> async TTS + FIFO Queue
│   └── test_runner.cpp           # 10-suite verification & benchmark runner (133 tests)
├── data/                         # Denoised corpus transcripts, configs & starter queries
│   ├── transcripts/              # 27 denoised AMI plain-text meeting transcripts
│   ├── manifest.txt              # Ordered list of all 27 retained transcript files
│   ├── stopwords.txt             # Conversational AMI & English stopwords (163 entries)
│   ├── team_roles.txt            # Verified speaker roles across all 7 teams (28 rows)
│   └── test_queries.txt          # 8 starter queries covering all 7 teams + global search
├── docs/                         # 2-Tab SFML GUI screenshots
│   ├── gui_search.png            # Tab 1: Conversational Search & Thinking Trace
│   └── gui_graph.png             # Tab 2: Interactive 27-Meeting Graph Explorer
├── .gitignore                    # Ignores *.exe binaries, IDE caches & runtime logs
├── build.bat                     # Build script for Windows MSYS2 UCRT64 (g++ -Wall -Wextra)
├── requirements.txt              # Compiler, SFML 3.0.2 & library requirements
└── README.md                     # Project overview, architecture, and build guide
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

# 2. Run unit, memory-stress, RAG grounding, and corpus benchmark suites (133/0 passing)
.\test_runner.exe

# 3. Regenerate the 2-Tab GUI screenshots (docs/gui_search.png & docs/gui_graph.png)
.\app.exe --screenshot

# 4. Launch the 2-Tab SFML 3.0.2 GUI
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
[Suite 1] All 9 Manual Data Structures, Tokenization & Stemming...
[Suite 2] Memory-Stress Allocation/Destruction (20 cycles)...
[Suite 3] Denoised 27-Meeting / 7-Team Corpus Ingestion...
  Corpus: 27 meetings, 7 teams, 8739 turns, 140063 words, 4858 vocab, 81 graph edges
[Suite 4] Trie Autocomplete + 1-Edit Fallback...
[Suite 5] BM25Ranker Top-10, TeamIndexTable & Spoken-Number Alignment...
[Suite 6] [t-1, t, t+1] Context Lookup...
[Suite 7] ConversationTurn, PipelineTrace & Stack goBack...
[Suite 8] WeightedGraph BFS, Dijkstra & 27-Meeting Query Jump...
[Suite 9] Pure-C++ Grounded RAG, ASR Cleanup & Adversarial Gate...
[Suite 10] VoiceEngine Headless Safety & Benchmark Log...

=== CS-216 Project #2 Benchmark Report ===
Corpus: 27 meetings | 8739 turns | 140063 words | 4858 unique terms
Ingestion (DoublyLinkedList + TeamHashTable + Trie): 79.00 ms (Hash collisions: 879)
Graph Construction (81 weighted edges): 3.00 ms
Trie Autocomplete (500 prefix queries): 3.43 ms
HashTable Inverted Index (50000 O(1) lookups): 3.58 ms (postings refs: 3390k)
Team-Partitioned BM25 + MaxHeap (160 searches): 34.73 ms (0.217 ms/query)
WeightedGraph BFS (Queue) + Dijkstra (MinHeap) x100: 3.43 ms

========================================
Tests Passed: 133 | Failed: 0
========================================
```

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

### Strict Grounding Gate & Top-10 `MaxHeap` Extraction (`modules/BM25Ranker.h`)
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

- **Measured Runtime:** Full ingestion of the 27 denoised transcripts (`8,739` turns, `140,063` words) and construction of the `81`-edge TF-IDF cosine graph completes in **`82 ms`**, while team-partitioned BM25 + `MaxHeap` queries average **`0.217 ms/query`** and `Trie` autocomplete averages **`0.007 ms/query`**.
- **Memory Ownership:** Dialogue text is allocated once inside `DoublyLinkedList`; the inverted indexes, `TeamIndexTable`, `MaxHeap`, and lookup tables store only `TurnNode*` pointers, avoiding redundant string copies and ensuring clean teardown in `~DoublyLinkedList()`.
- **Future Improvements:**
  - Add a `CircularQueue` audio input buffer (`sfml-audio`) for offline voice queries.
  - Export conversation threads, retrieval traces, and Dijkstra trails to structured `.txt` or `.csv` study reports.
  - Support multi-meeting comparative timeline views across team design stages (`a -> b -> c -> d`).
