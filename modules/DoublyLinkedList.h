#ifndef DOUBLY_LINKED_LIST_H
#define DOUBLY_LINKED_LIST_H

#include "MyString.h"
#include "DynamicArray.h"

// ============================================================================
// DoublyLinkedList.h — Single-Owner Chronological Turn Store (Linear DS)
// ----------------------------------------------------------------------------
// Role in Project: Allocates and owns every TurnNode across all 138 AMI
//   meetings exactly once. All secondary indices (HashTable, TeamIndexTable,
//   MaxHeap) hold lightweight TurnNode* pointers instead of copying strings.
//   `prev` and `next` pointers power O(1) dialogue gap-bridging [t-1..t+1].
// Complexity: O(1) appendTurn, O(radius) context window, O(N) destructor.
// ============================================================================

struct TurnNode {
    int turnId;
    int meetingIdx;
    MyString meetingId;
    MyString teamId;
    char stage;          // 'a', 'b', 'c', or 'd'
    MyString timestamp;
    MyString speaker;
    MyString speakerRole;
    MyString text;
    int wordCount;

    TurnNode* prev;
    TurnNode* next;

    TurnNode(int id, int mIdx, const MyString& mId, const MyString& tId,
             char stg, const MyString& ts, const MyString& spk,
             const MyString& txt, int words,
             const MyString& role = MyString("Team Member"))
        : turnId(id),
          meetingIdx(mIdx),
          meetingId(mId),
          teamId(tId),
          stage(stg),
          timestamp(ts),
          speaker(spk),
          speakerRole(role),
          text(txt),
          wordCount(words),
          prev(nullptr),
          next(nullptr) {}
};

class DoublyLinkedList {
private:
    TurnNode* head;
    TurnNode* tail;
    int count;

public:
    DoublyLinkedList() : head(nullptr), tail(nullptr), count(0) {}

    DoublyLinkedList(const DoublyLinkedList&) = delete;
    DoublyLinkedList& operator=(const DoublyLinkedList&) = delete;

    ~DoublyLinkedList() {
        clear();
    }

    void clear() {
        TurnNode* curr = head;
        while (curr != nullptr) {
            TurnNode* nxt = curr->next;
            delete curr;
            curr = nxt;
        }
        head = nullptr;
        tail = nullptr;
        count = 0;
    }

    TurnNode* appendTurn(int meetingIdx, const MyString& meetingId,
                         const MyString& teamId, char stage,
                         const MyString& timestamp, const MyString& speaker,
                         const MyString& text, int wordCount,
                         const MyString& role = MyString("Team Member")) {
        TurnNode* node = new TurnNode(
            count, meetingIdx, meetingId, teamId, stage,
            timestamp, speaker, text, wordCount, role
        );
        if (tail == nullptr) {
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

    // Collects [t - radius ... t ... t + radius] within the same meeting.
    void getContextWindow(TurnNode* target, int radius,
                          DynamicArray<TurnNode*>& outWindow) const {
        outWindow.clear();
        if (!target) return;
        if (radius < 0) radius = 0;

        DynamicArray<TurnNode*> before(radius + 1);
        TurnNode* cur = target->prev;
        int steps = 0;
        while (cur != nullptr && steps < radius &&
               cur->meetingId.equals(target->meetingId)) {
            before.pushBack(cur);
            cur = cur->prev;
            ++steps;
        }
        for (int i = before.size() - 1; i >= 0; --i) {
            outWindow.pushBack(before[i]);
        }

        outWindow.pushBack(target);

        cur = target->next;
        steps = 0;
        while (cur != nullptr && steps < radius &&
               cur->meetingId.equals(target->meetingId)) {
            outWindow.pushBack(cur);
            cur = cur->next;
            ++steps;
        }
    }

    TurnNode* getHead() const { return head; }
    TurnNode* getTail() const { return tail; }
    int size() const { return count; }
};

#endif // DOUBLY_LINKED_LIST_H
