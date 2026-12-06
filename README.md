# AI-Powered Intelligent Search and Recommendation System

<p align="center">
  <img src="https://img.shields.io/badge/Language-C%2B%2B17%20(Zero--STL)-00599C?style=for-the-badge&logo=cplusplus&logoColor=white" alt="C++17 Zero-STL"/>
  <img src="https://img.shields.io/badge/GUI-SFML%203.0.2-8CC445?style=for-the-badge&logo=sfml&logoColor=white" alt="SFML 3.0.2"/>
  <img src="https://img.shields.io/badge/Course-CS--216%20Project%20%232-FF6B4A?style=for-the-badge" alt="CS-216 Project #2"/>
  <img src="https://img.shields.io/badge/Data%20Structures-10%20Manual%20DSs-8AB4F8?style=for-the-badge" alt="10 Manual Data Structures"/>
  <img src="https://img.shields.io/badge/Tests-78%20Offline%20%2F%2079%20Live%20Pass-2EA043?style=for-the-badge" alt="Tests Passing"/>
</p>

**CS-216 Data Structures • Semester Project #2 • Fall 2026**  
**Domain:** NLP and Information Retrieval  
**Faculty of Computing and AI | Air University**

## Interactive Bento & Evidence Canvas GUI (SFML 3.0.2)

<div align="center">
  <img src="docs/gui_bento_hero.png" alt="Hero Bento Dark Landing" width="49%"/>
  <img src="docs/gui_screenshot.png" alt="Thinking Trace & Slide-Out Full Transcript Evidence Canvas" width="49%"/>
  <br/>
  <img src="docs/gui_brief_mode.png" alt="Any-Team Pre-Meeting Briefing Panel (IS1005c Blocked)" width="49%"/>
  <img src="docs/gui_light_graph.png" alt="Warm Ivory Light Theme & 2-Ring WeightedGraph Explorer" width="49%"/>
  <br/>
  <img src="docs/gui_history_mode.png" alt="DoublyLinkedList & Dual-Stack History Panel" width="60%"/>
  <p><em>4-Mode Zero-STL Studio: Search (Hero + 4-Step Trace + Full-Meeting Raw Canvas), Any-Team Pre-Brief, 2-Ring Graph Explorer, &amp; History Log</em></p>
</div>

---

## Group Members (Max 3 Members — Handbook Compliant)

| Member | Name | Roll No. | Primary Ownership |
| :--- | :--- | :--- | :--- |
| **Member 1** | **Kamran Ahmed** | `2503607` | Core Linear DS (`MyString`, `DynamicArray`, `DoublyLinkedList`, `Stack`, `Queue`), File Ingestion & Memory Management |
| **Member 2** | **Abdullah Saqib** | `2503613` | Non-Linear DS & NLP (`Trie`, `HashTable` Inverted Index, `MaxHeap`/`MinHeap`, `BM25Ranker`, `WeightedGraph` BFS/Dijkstra) |
| **Member 3** | **M Ashmaad Rashid** | `2503617` | SFML 3.0.2 GUI (`GUIManager`), `VoiceEngine` (`<sapi.h>` TTS), Optional `GeminiClient` (`<winhttp.h>`), Testing & Docs |

---

## Overview & Short Description

This project is an **AI-Powered Intelligent Search and Recommendation System** written in **strict Zero-STL C++17** with an interactive **SFML 3.0.2 Dark Studio GUI**. Instead of indexing a small toy array, it ingests **138 real corporate meeting transcripts** from the AMI Meeting Corpus (**48,148 dialogue turns**, **708,925 words**, **9,579 unique non-stopword terms**) and lets users run real-time prefix autocomplete, multi-word BM25 + temporal search (`d > c > b > a`), dialogue gap-bridging (`t-1 <-> t <-> t+1`), Windows SAPI text-to-speech playback, and semantic graph recommendations.

Every storage container, string utility, sorting routine, and graph traversal is implemented **100% manually** without `<vector>`, `<list>`, `<stack>`, `<queue>`, `<map>`, `<unordered_map>`, `<set>`, `<algorithm>`, `<string>`, `<cstring>`, `<cctype>`, `<regex>`, `<filesystem>`, or `<sstream>`.

---

## Tech Stack

- **Language:** Pure C++17 (Zero STL containers, algorithms, or `std::string`)
- **GUI Framework:** SFML 3.0.2 (`mingw-w64-ucrt-x86_64-sfml`)
- **Custom Data Structures Implemented (Linear + Non-Linear):**
  1. `MyString` (+ Porter-lite `myStemToken`) & `DynamicArray<T>` (Linear Foundation)
  2. `DoublyLinkedList` (`TurnNode*` single-owner turn store) & `HistoryLog` (`HistoryNode` bidirectional session log) (Linear)
  3. `Stack<T>` (`backHistory` + `forwardHistory`) & `Queue<T>` (BFS & SAPI TTS FIFO Queue) (Linear)
  4. `Trie` (Non-Linear — Live Search Bar Prefix Autocomplete + 1-Edit Fuzzy Fallback)
  5. `HashTable` (`StopwordSet`, Separate-Chaining `InvertedIndex`, & $O(1)$ Team-Partitioned `TeamIndexTable`) (Non-Linear)
  6. `MaxHeap<T>`, `MinHeap<T>` & `manualHeapSortDesc` (Non-Linear — Top-K BM25 & Dijkstra)
  7. `WeightedGraph` (Non-Linear — Semantic Meeting Graph with 2-Ring BFS & Dijkstra)
- **Native Windows Integrations (Zero STL):**
  - Windows SAPI (`<sapi.h>`) asynchronous voice playback driven by `Queue<MyString>`
  - Optional WinHTTP (`<winhttp.h>`) Gemini synthesis toggle with automatic offline C++ fallback

---

## Key Features

- **O(1) Team-Partitioned Retrieval + Stemming + Substring Fallback:** Scoped queries route directly via `TeamIndexTable` to that team's dedicated `InvertedIndex` and chronological turns (~0.64 ms/query vs full-corpus scans), backed by dual exact + Porter-lite stemmed lookups and raw substring fallback when inverted-index intersection yields zero hits.
- **4 Dedicated Studio Modes (`Search`, `Pre-Brief`, `Graph`, `History`):**
  - **Search Mode:** Hero Bento starters, 4-step collapsible Thinking & Retrieval Trace (`TeamHash O(1)`, pruned stopwords, posting counts, AND/OR/SUBSTR merge, BM25, QPC timings), live Gemini synthesis + smooth animated ON/OFF toggle, full raw verbatim hit cards, and slide-out **Full Raw Transcript Canvas** auto-centered on matches.
  - **Pre-Brief Mode:** Interactive 35-team picker dynamically quarantining whichever meeting is that team's final stage (e.g., `IS1005c`, `TS3012d`) for 0% future leakage, backed by raw prior-meeting quotes.
  - **Graph Explorer:** Spacious 2-ring BFS concentric layout (center vertex, 1-hop inner ring, 2-hop outer ring), stage colors, edge weights + topic labels, amber Dijkstra shortest path, hover tooltips, left-click recenter, and right-click Dijkstra targeting.
  - **History Panel:** Persistent `HistoryLog` (`DoublyLinkedList`) paired with `backHistory` + `forwardHistory` `Stack`s for live inspection, Undo/Redo, click-to-replay, and log clearing.
- **Global Whole-Screen & Dot-Grid Zoom (`80%` - `135%`):** `[-]` / `[+]` buttons and `Ctrl+Scroll` scale all UI components, fonts, padding, graph orbits, and dot-grid spacing uniformly without glyph blur.

---

## DSA Concepts Used & End-to-End Pipeline

```text
User Types Query in SFML
  └─> Trie (modules/Trie.h)                  [O(L) live autocomplete]
  └─> Stack (modules/Stack.h)                [O(1) Back navigation history]
  └─> HashTable (modules/HashTable.h)        [O(1) avg Stopword pruning + Inverted Index lookup]
  └─> BM25Ranker (modules/BM25Ranker.h)      [O(A+B) sorted AND/OR merge + BM25 + d>c>b>a]
  └─> MaxHeap (modules/Heap.h)               [O(N log K) Top-K verbatim result extraction]
  └─> DoublyLinkedList (DoublyLinkedList.h)  [O(1) prev/next context window t-1 <-> t <-> t+1]
  └─> Queue (modules/Queue.h)                [FIFO playback queue for Windows SAPI TTS + Graph BFS]
  └─> WeightedGraph (modules/Graph.h)        [BFS (Queue) + Dijkstra (MinHeap) recommendations]
```

See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) and [docs/COMPLEXITY_ANALYSIS.md](docs/COMPLEXITY_ANALYSIS.md) for detailed justifications, memory ownership rules, and Big-O tables.

---

## Folder Structure (Handbook Page 3 Compliant)

```text
/
├── modules/                      # Strict Zero-STL manual data structures & NLP ranker
│   ├── MyString.h                # Custom char* string & manual char utilities
│   ├── DynamicArray.h            # Custom 2x resizable array template
│   ├── DoublyLinkedList.h        # Single-owner TurnNode* list (prev <-> curr <-> next)
│   ├── Stack.h                   # LIFO linked stack for SFML Back navigation
│   ├── Queue.h                   # FIFO linked queue for Graph BFS & SAPI TTS
│   ├── Trie.h                    # 36-way prefix tree for live autocomplete
│   ├── HashTable.h               # StopwordSet, InvertedIndex & O(1) TeamIndexTable
│   ├── HistoryLog.h              # Persistent DoublyLinkedList session & audit history
│   ├── Heap.h                    # Unified BinaryHeap (MaxHeap, MinHeap & heap sort)
│   ├── Graph.h                   # Weighted semantic graph (BFS + Dijkstra)
│   └── BM25Ranker.h              # Team-partitioned AND/OR/SUBSTR + Okapi BM25 + stems
├── src/                          # Application backend, SFML GUI & unit tests
│   ├── main.cpp                  # Entry point (interactive GUI & 5-view --screenshot)
│   ├── SystemUtils.h             # Shared Zero-STL line reader, UTF-16 & QPC timers
│   ├── AppController.h/.cpp      # Coordinates all modules + async Gemini + history persistence
│   ├── TranscriptParser.h/.cpp   # Manual char-level parser for 138 AMI files
│   ├── GUIManager.h/.cpp         # SFML 3.0.2 4-mode Studio GUI, zoom & graph renderer
│   ├── VoiceEngine.h/.cpp        # Windows <sapi.h> asynchronous TTS + Queue
│   ├── GeminiClient.h/.cpp       # Optional <winhttp.h> Gemini client + any-team brief
│   └── test_runner.cpp           # 79 unit, memory-stress & corpus integration tests
├── data/                         # Corpus, configs, queries & benchmark logs
│   ├── transcripts/              # 138 AMI plain-text meeting transcripts
│   ├── manifest.txt              # Ordered list of 138 transcript filenames
│   ├── stopwords.txt             # Conversational AMI & English stopwords
│   ├── team_roles.txt            # Canonical speaker role map across teams
│   ├── test_queries.txt          # Structured Bento starters & benchmark queries
│   └── benchmark_log.txt         # Measured QPC runtime logs
├── docs/                         # Architecture notes, complexity tables, viva guide & UI captures
│   ├── ARCHITECTURE.md
│   ├── COMPLEXITY_ANALYSIS.md
│   ├── VIVA_GUIDE.md
│   ├── gui_bento_hero.png
│   ├── gui_screenshot.png
│   ├── gui_brief_mode.png
│   ├── gui_light_graph.png
│   └── gui_history_mode.png
├── .env.example                  # Optional Gemini API template (copy to .env)
├── .gitignore                    # Excludes .env secrets, *.exe binaries & runtime logs
├── build.bat                     # One-click g++ build script for Windows MSYS2 UCRT64
├── requirements.txt              # Compiler, SFML 3.0.2 & Zero-STL build specification
└── README.md                     # Project documentation (Handbook Part B compliant)
```

---

## Installation / How to Run

### Prerequisites (Windows + MSYS2 UCRT64)
1. Install MSYS2 (`C:\msys64`) and install the UCRT64 toolchain + **SFML 3.0.2** inside the MSYS2 UCRT64 terminal:
   ```bash
   pacman -S --noconfirm mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-sfml
   ```
2. *(Optional LLM Synthesis)* Copy `.env.example` to `.env` and add your Gemini API key (the engine works 100% offline with C++ BM25 synthesis if skipped).

### Compile & Run
```powershell
# 1. Optional: enable live Gemini synthesis
copy .env.example .env

# 2. Build both test_runner.exe and app.exe (auto-detects C:\msys64\ucrt64\bin)
.\build.bat

# 3. Run automated DS unit, memory-stress, and 138-transcript corpus tests
.\test_runner.exe

# 4. Launch the interactive SFML 3.0.2 Studio GUI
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

### Sample Automated Test & Benchmark Output (`.\test_runner.exe`)
```text
[Test 1] MyString & DynamicArray...
[Test 2] DoublyLinkedList, Stack & Queue...
[Test 3] Trie, HashTable, MaxHeap/MinHeap & WeightedGraph...
[Test 4] Destructor, HistoryLog DLL & TeamIndexTable Tests...
[Test 5] Full 138 AMI Corpus Integration & Benchmarks...
  Corpus: 138 meetings, 48148 turns, 708925 words, 9579 vocab
  [LLM] Gemini Live (gemini-3.5-flash-lite) -> ...

=== CS-216 Project #2 Benchmark Report ===
Corpus: 138 meetings | 48148 turns | 708925 words | 9579 unique terms
Ingestion (DoublyLinkedList + TeamHashTable + Trie): 577.00 ms (Hash collisions: 2659)
Graph Construction (414 weighted edges): 80.00 ms
Trie Autocomplete (500 prefix queries): 8.74 ms
HashTable Inverted Index (50000 O(1) lookups): 5.84 ms (postings refs: 18350k)
Team-Partitioned BM25 + MaxHeap (160 searches): 189.32 ms (1.183 ms/query)
WeightedGraph BFS (Queue) + Dijkstra (MinHeap) x100: 11.32 ms

Tests Passed: 78 | Failed: 0  (79 | Failed: 0 when .env Gemini key is configured)
```

---

## Code Highlights

### Single-Owner `TurnNode*` Memory & `DoublyLinkedList` Context Window (`modules/DoublyLinkedList.h`)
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

### Smart AND-with-OR Fallback + Stage Precedence (`modules/BM25Ranker.h`)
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

- **Measured Speed:** Indexing all **138 transcripts (48,148 turns, 708,925 words)** into `DoublyLinkedList`, `InvertedIndex`, `TeamIndexTable`, `Trie`, and TF-IDF Cosine `WeightedGraph` completes in **~657 ms total** (`577 ms` ingestion + `80 ms` graph build), with average team-partitioned natural-language query latency of **`1.183 ms` per query** (`QueryPerformanceCounter` sub-millisecond timing).
- **Memory Efficiency:** Text is stored **once** in `DoublyLinkedList`; the `InvertedIndex`, `MaxHeap`, and `DynamicArray<TurnNode*>` hold only `TurnNode*` pointers.
- **Future Improvements:**
  - Add an optional `CircularQueue` microphone buffer (`sfml-audio`) for offline voice-to-text queries.
  - Export selected search reports and graph trails to structured `.txt` / `.csv` study briefs.
  - Add interactive pan/zoom on the SFML `WeightedGraph` recommendation canvas.
