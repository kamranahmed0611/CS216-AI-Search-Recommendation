# System Architecture — CS-216 Project #2

## 1. Strict Model-vs-Code & Zero-STL Design Boundary

All core retrieval, indexing, ranking, context extraction, and recommendation behaviors are executed deterministically in pure C++17 inside `/modules` and `/src` with **zero STL containers or algorithms**.

- **Single-Owner Turn Storage:** Every spoken turn (`TurnNode`) is allocated once inside `DoublyLinkedList` (`modules/DoublyLinkedList.h`). The master `DynamicArray<TurnNode*>`, `InvertedIndex` posting lists, and `MaxHeap` candidates store only `TurnNode*` pointers—eliminating duplicate string copies across 48,148 turns and ensuring clean teardown in `~DoublyLinkedList()`.
- **Interconnected Data Structure Pipeline:**
  1. **Ingestion (`TranscriptParser`):** Reads `data/manifest.txt` and parses all 138 transcripts character-by-character (`HH:MM:SS Speaker X`), loading `DoublyLinkedList`, `DynamicArray<TurnNode*>`, `HashTable` (`StopwordSet`, `InvertedIndex`, & $O(1)$ `TeamIndexTable`), `Trie`, and `WeightedGraph`, indexing both exact tokens and Porter-lite stems (`myStemToken`).
  2. **Autocomplete (`Trie`):** Walks typed characters in $O(L)$ and sorts completions by document frequency (with 1-edit prefix fallback for typos).
  3. **Query Execution & History (`Stack` + `HistoryLog` + `TeamIndexTable` + `BM25Ranker` + `MaxHeap`):**
     - Pushes prior query/filter/selection onto `backHistory` (`Stack<HistoryEntry>`), clears/updates `forwardHistory` (`Stack`), and appends structured nodes to `HistoryLog` (`DoublyLinkedList`, persisted to `data/search_history.txt`).
     - Strips conversational fillers (`um`, `uh`, `mm-hmm`, `the`) via `StopwordSet` ($O(1)$ avg).
     - Routes team-scoped queries in $O(1)$ to that team's dedicated `TeamBucket::index` inside `TeamIndexTable` (~1,300-5,500 turns instead of scanning all 48,148), while enforcing `TS3012d` Pre-Meeting Quarantine.
     - Runs two-pointer sorted Intersection (`AND`), falling back to sorted Union (`OR`) when `AND` hits $< K$, plus raw substring scan if postings yield zero matches.
     - Scores candidates with Okapi BM25 + multi-term coverage + stage precedence (`d > c > b > a`) and extracts Top-$K$ via `MaxHeap`.
  4. **Dialogue Gap-Bridging, Full-Meeting Canvas & Voice (`DoublyLinkedList` + `Queue` + `<sapi.h>`):**
     - Stepping `curr->prev` and `curr->next` retrieves `[t-1, t, t+1]` within the same `meetingId`, while `getFullMeetingTurns` exposes the entire sequential meeting transcript centered automatically on matches.
     - Clicking **Listen (TTS)** enqueues utterances into a manual FIFO `Queue<MyString>` consumed asynchronously by Windows SAPI.
  5. **Any-Team Pre-Meeting Briefing & Quarantine:** Dynamically inspects `TeamIndexTable::getLastStage(teamId)` for any of the 35 teams (e.g., `IS1005c` or `TS3012d`) and synthesizes a 4-section brief exclusively from earlier stages (0% future leakage).
  6. **Semantic Recommendations (`WeightedGraph` + `Queue` + `MinHeap`):**
     - Nodes = 138 meetings; weighted edges = intra-team session links + high-IDF shared keyword overlap.
     - **BFS** (`Queue<int>`) discovers 1-hop and 2-hop related meetings rendered in a 2-ring concentric Graph Explorer.
     - **Dijkstra** (`MinHeap<DijkstraNode>`) finds the shortest semantic distance trail (`1 / (weight + 0.05)`) between start and target vertices while respecting `TS3012d` quarantine.
  7. **Non-Blocking Async Gemini Synthesis (`GeminiClient` via `<winhttp.h>`):**
     - Spawns background Win32 worker thread (`CreateThread` + `CRITICAL_SECTION`) when toggled ON so the 60-FPS SFML UI never freezes during HTTPS synthesis, falling back deterministically offline whenever disabled or unreachable.

## 2. Why Each Data Structure Was Selected (10-Mark Justification)

| Data Structure | Category | Why Selected Over Alternatives |
| :--- | :--- | :--- |
| **`MyString` + `DynamicArray<T>`** | Linear | Contiguous $O(1)$ random access by `turnId` and $2\times$ amortized growth for variable-length posting lists without `<string>` or `<vector>`. |
| **`DoublyLinkedList` & `HistoryLog`** | Linear | Constant-time $O(1)$ bidirectional traversal (`t-1 <-> t <-> t+1`) for Dialogue Gap-Bridging, plus persistent bidirectional history tracking without scanning or re-indexing, and clean single-owner `~DoublyLinkedList()` / `~HistoryLog()`. |
| **`Stack<T>`** | Linear | Natural LIFO model for bidirectional Undo/Redo (`backHistory` + `forwardHistory`) across SFML queries, pre-briefs, and graph jumps in $O(1)$. |
| **`Queue<T>`** | Linear | Natural FIFO model shared cleanly by both `WeightedGraph::bfsRecommend` level-order exploration and `VoiceEngine` turn-by-turn SAPI playback. |
| **`Trie`** | Non-Linear | Prefix lookup depends only on query prefix length $O(L)$, independent of vocabulary size ($V = 9,579$), beating linear array scans or hash scans for autocomplete. |
| **`HashTable` (`InvertedIndex` + `TeamIndexTable`)** | Non-Linear | Expected $O(1)$ stopword pruning, global inverted-index lookup across 708,925 words (`2,659` collisions across `16,381` buckets), and $O(1)$ team partitioning across 35 teams (~`0.64 ms`/query). |
| **`MaxHeap` & `MinHeap`** | Non-Linear | Extracting Top-$K$ ($K=12$) from $N$ candidates takes $O(N \log K)$ without sorting all candidates; `MinHeap` gives $O(\log V)$ priority updates in Dijkstra. |
| **`WeightedGraph`** | Non-Linear | Models cross-meeting topical similarity and intra-team continuity naturally as weighted adjacency lists supporting multi-hop BFS and Dijkstra discovery. |
