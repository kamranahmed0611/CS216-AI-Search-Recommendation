# Viva Defense Quick Guide — CS-216 Project #2

**Project #2:** AI-Powered Intelligent Search and Recommendation System  
**Domain:** NLP and Information Retrieval (Strict Zero-STL C++17 + SFML 3.0.2)

---

## 1. 30-Second Elevator Pitch
> "We built **Project #2: AI-Powered Intelligent Search and Recommendation System** in **100% manual Zero-STL C++17** with an **SFML 3.0.2 Studio GUI**. Our engine indexes **138 AMI Meeting Corpus transcripts (48,148 dialogue turns, 708,925 words)** using a single-owner `DoublyLinkedList`, a 36-way `Trie` for live prefix autocomplete, a two-tier `HashTable` (`InvertedIndex` + $O(1)$ `TeamIndexTable` across 35 teams) with Porter-lite stemming, a unified `BinaryHeap` (`MaxHeap` for Top-K BM25 ranking and `MinHeap` for Dijkstra), dual `Stack`s + persistent `HistoryLog` (`DoublyLinkedList`) for Undo/Redo/Replay history, a `Queue` shared between Graph BFS and Windows SAPI voice playback, and a TF-IDF cosine `WeightedGraph` with 2-ring BFS exploration and Dijkstra shortest paths."

---

## 2. Common Viva Questions & Crisp Answers

1. **Q: Did you use any STL containers or STL algorithms anywhere (`vector`, `map`, `string`, `sort`)?**
   - **A:** No. Every structure—including `MyString` (`modules/MyString.h`), `DynamicArray<T>`, `DoublyLinkedList`, `HistoryLog`, `Stack<T>`, `Queue<T>`, `Trie`, `StopwordSet`, `InvertedIndex`, `TeamIndexTable`, unified `BinaryHeap<T, IsMax>` (`MaxHeap`/`MinHeap` + `manualHeapSortDesc`), and `WeightedGraph`—is built manually with raw pointers, `new`/`delete`, and custom destructors. Only `<iostream>`, `<fstream>`, `<cmath>`, `<ctime>`, `<SFML/Graphics.hpp>`, `<windows.h>`, `<sapi.h>`, and `<winhttp.h>` are included.

2. **Q: How do your data structures work together as one connected pipeline?**
   - **A:** Typing hits **`Trie`** (`getSuggestions`) in $O(L)$ -> submitting pushes the prior state onto `backHistory` (**`Stack`**) and logs a **`HistoryLog`** (`DoublyLinkedList`) node -> **`StopwordSet`** (**`HashTable`**) strips spoken fillers -> **`TeamIndexTable`** (**`HashTable`**) routes team-scoped queries in $O(1)$ directly to that team's dedicated **`InvertedIndex`** (or falls back to the global index + raw substring scan) -> `BM25Ranker` performs linear two-pointer AND/OR merging + Okapi BM25 + stage weighting (`d > c > b > a`) -> **`MaxHeap`** extracts Top-24 results -> clicking any hit opens surrounding turns via **`DoublyLinkedList`** (`prev`/`next`), schedules TTS via **`Queue`**, and runs **BFS (`Queue`) + Dijkstra (`MinHeap`)** on **`WeightedGraph`**.

3. **Q: Why does `DoublyLinkedList` own all `TurnNode`s instead of storing strings in every index?**
   - **A:** All `48,148` `TurnNode` objects live once on the heap inside `DoublyLinkedList`. Storing lightweight `TurnNode*` pointers in `InvertedIndex`, `TeamIndexTable`, and `MaxHeap` avoids ~30 MB+ of duplicated string allocations, makes `[t-1, t, t+1]` dialogue gap-bridging $O(1)$, and guarantees clean teardown inside `~DoublyLinkedList()`.

4. **Q: How does team-wise search stay fast, and how does stemming work without STL `<regex>`?**
   - **A:** `TeamIndexTable` hashes each Team ID (`ES2002`..`TS3012`) to a `TeamBucket` containing only that team's turns and dedicated `InvertedIndex`. Scoped queries inspect only ~1,300–5,500 turns instead of 48,148. During indexing and querying, `myStemToken` (Porter-lite manual suffix rules) strips common endings (`-ies`, `-ing`, `-ed`, `-s`) while skipping alphanumeric codes containing digits (such as `TS3006d` or `L_C_D_`) so meeting IDs stay exact.

5. **Q: Where is the AI / NLP component, and what happens offline?**
   - **A:** Statistical NLP & Information Retrieval (**Okapi BM25** with `k1=1.5, b=0.75`, stopword pruning, bigram proximity scoring, stage precedence `d > c > b > a`, and **TF-IDF cosine edge weights** on `WeightedGraph`) executes natively in C++ in ~`1–4 ms/query`. An optional background Win32 worker thread (`CreateThread`) sends only Top-K bridged evidence turns to Gemini via native WinHTTP + manual JSON parsing when toggled ON, while instantly displaying the offline C++ grounded answer if disabled or offline.

6. **Q: How do you guarantee zero future data leakage in the Any-Team Pre-Briefing mode?**
   - **A:** `TeamIndexTable` records each team's highest observed stage (`lastStage`: `'c'` for `IS1005`, `'d'` for all other 34 teams). `AppController::generateTeamPreBrief` strictly filters out every turn whose stage is `>= lastStage`, and `GeminiClient` scrubs any echoed blocked meeting ID from generated prose (`0%` leakage verified across `TS3012`, `IS1005`, and `ES2003` in `test_runner.exe`).

---

## 3. Semester Project Handbook Checklist Verification

| Requirement (CS-216 Handbook) | Status | Project Evidence |
| :--- | :--- | :--- |
| Zero STL containers / algorithms / `std::string` | **Pass** | Verified by automated `Select-String` static header audit (`0` hits) |
| $\ge 5$ manual Data Structures ($\ge 1$ linear + non-linear) | **Pass** | **10** DSs: `MyString`, `DynamicArray`, `DoublyLinkedList`, `HistoryLog`, `Stack`, `Queue`, `Trie`, `HashTable`/`TeamIndexTable`, `BinaryHeap` (`MaxHeap`/`MinHeap`), `WeightedGraph` |
| SFML GUI connected to live C++ backend | **Pass** | SFML 3.0.2 4-mode Studio GUI (`Search`, `Pre-Brief`, `Graph`, `History`) + Evidence Drawer |
| Max 3 Group Members | **Pass** | Kamran Ahmed (`2503607`), Abdullah Saqib (`2503613`), M Ashmaad Rashid (`2503617`) |
| Clean Folder Layout (`/src`, `/modules`, `/data`, `/docs`) | **Pass** | Organized per Handbook Part B Page 3 (`README.md`, `requirements.txt`, `build.bat`) |
| Google Classroom Zip Reminder | **Note** | When creating your submission `.zip`, include `/modules`, `/src`, `/data`, `/docs`, `README.md`, `requirements.txt`, `build.bat` (exclude `.env` API key & compiled `*.exe` if requested). |
