#ifndef HISTORY_LOG_H
#define HISTORY_LOG_H

#include "MyString.h"
#include "DynamicArray.h"

// ============================================================================
// HistoryLog.h — Doubly Linked List Search & Navigation History Store
// Zero-STL manual DLL tracking Search, Pre-Brief, and Graph Explorer events
// with bidirectional traversal (head <-> ... <-> tail) and clean destructor.
// ============================================================================

struct HistoryRecord {
    int seqId;
    MyString mode;        // "SEARCH", "BRIEF", "GRAPH"
    MyString query;
    MyString teamScope;
    bool quarantineLast;
    int hitCount;
    MyString topMeeting;
    MyString topSnippet;
    bool usedGemini;
    double latencyMs;

    HistoryRecord()
        : seqId(0),
          mode("SEARCH"),
          query(""),
          teamScope("AUTO"),
          quarantineLast(true),
          hitCount(0),
          topMeeting("-"),
          topSnippet(""),
          usedGemini(false),
          latencyMs(0.0) {}
};

struct HistoryNode {
    HistoryRecord data;
    HistoryNode* prev;
    HistoryNode* next;

    explicit HistoryNode(const HistoryRecord& rec)
        : data(rec), prev(nullptr), next(nullptr) {}
};

class HistoryLog {
private:
    HistoryNode* head;
    HistoryNode* tail;
    int count;
    int nextSeq;

public:
    HistoryLog() : head(nullptr), tail(nullptr), count(0), nextSeq(1) {}

    HistoryLog(const HistoryLog&) = delete;
    HistoryLog& operator=(const HistoryLog&) = delete;

    ~HistoryLog() {
        clear();
    }

    void clear() {
        HistoryNode* curr = head;
        while (curr != nullptr) {
            HistoryNode* nxt = curr->next;
            delete curr;
            curr = nxt;
        }
        head = nullptr;
        tail = nullptr;
        count = 0;
    }

    HistoryNode* appendRecord(const HistoryRecord& recIn) {
        HistoryRecord rec = recIn;
        if (rec.seqId <= 0) rec.seqId = nextSeq++;
        else if (rec.seqId >= nextSeq) nextSeq = rec.seqId + 1;

        HistoryNode* node = new HistoryNode(rec);
        if (!tail) {
            head = node;
            tail = node;
        } else {
            tail->next = node;
            node->prev = tail;
            tail = node;
        }
        ++count;
        return node;
    }

    // Collects records newest-first by walking tail -> prev (DoublyLinkedList)
    void collectNewestFirst(DynamicArray<HistoryRecord>& outList, int maxItems = 100) const {
        outList.clear();
        HistoryNode* curr = tail;
        while (curr != nullptr && outList.size() < maxItems) {
            outList.pushBack(curr->data);
            curr = curr->prev;
        }
    }

    // Collects records oldest-first by walking head -> next
    void collectOldestFirst(DynamicArray<HistoryRecord>& outList) const {
        outList.clear();
        HistoryNode* curr = head;
        while (curr != nullptr) {
            outList.pushBack(curr->data);
            curr = curr->next;
        }
    }

    int size() const { return count; }
    bool isEmpty() const { return count == 0; }
    const HistoryNode* getHead() const { return head; }
    const HistoryNode* getTail() const { return tail; }
};

#endif // HISTORY_LOG_H
