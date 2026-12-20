#ifndef DOUBLY_LINKED_LIST_H
#define DOUBLY_LINKED_LIST_H

#include "MyString.h"
#include "DynamicArray.h"

// ============================================================================
// DoublyLinkedList.h — Single-Owner Sentence Store & Query History (Linear DS)
// ----------------------------------------------------------------------------
// Role in Project:
//   1. DoublyLinkedList: Allocates and owns every SentenceNode across the
//      knowledge base exactly once. Secondary indices (InvertedIndex,
//      CategoryIndexTable, MaxHeap) hold lightweight SentenceNode* pointers.
//      `prev` and `next` pointers power O(radius) context window extraction.
//   2. HistoryList: Doubly-linked chronological store of QueryHistoryItem
//      records supporting O(1) append and O(N) newest-first traversal.
// Complexity: O(1) appendSentence/appendRecord, O(radius) context window.
// ============================================================================

struct SentenceNode {
    int sentenceId;
    int docIdx;
    MyString docTitle;
    MyString author;
    MyString source;
    int year;
    MyString category;
    MyString url;
    MyString text;
    int wordCount;

    SentenceNode* prev;
    SentenceNode* next;

    SentenceNode(int id, int dIdx, const MyString& title, const MyString& auth,
                 const MyString& src, int yr, const MyString& cat,
                 const MyString& u, const MyString& txt, int words)
        : sentenceId(id),
          docIdx(dIdx),
          docTitle(title),
          author(auth),
          source(src),
          year(yr),
          category(cat),
          url(u),
          text(txt),
          wordCount(words),
          prev(nullptr),
          next(nullptr) {}
};

class DoublyLinkedList {
private:
    SentenceNode* head;
    SentenceNode* tail;
    int count;

public:
    DoublyLinkedList() : head(nullptr), tail(nullptr), count(0) {}

    DoublyLinkedList(const DoublyLinkedList&) = delete;
    DoublyLinkedList& operator=(const DoublyLinkedList&) = delete;

    ~DoublyLinkedList() {
        clear();
    }

    void clear() {
        SentenceNode* curr = head;
        while (curr != nullptr) {
            SentenceNode* nxt = curr->next;
            delete curr;
            curr = nxt;
        }
        head = nullptr;
        tail = nullptr;
        count = 0;
    }

    SentenceNode* appendSentence(int docIdx, const MyString& title,
                                 const MyString& author, const MyString& source,
                                 int year, const MyString& category,
                                 const MyString& url, const MyString& text,
                                 int wordCount) {
        SentenceNode* node = new SentenceNode(
            count, docIdx, title, author, source, year, category, url, text, wordCount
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

    // Collects [s - radius ... s ... s + radius] within the same document (docIdx).
    void getContextWindow(SentenceNode* target, int radius,
                          DynamicArray<SentenceNode*>& outWindow) const {
        outWindow.clear();
        if (!target) return;
        if (radius < 0) radius = 0;

        DynamicArray<SentenceNode*> before(radius + 1);
        SentenceNode* cur = target->prev;
        int steps = 0;
        while (cur != nullptr && steps < radius && cur->docIdx == target->docIdx) {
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
        while (cur != nullptr && steps < radius && cur->docIdx == target->docIdx) {
            outWindow.pushBack(cur);
            cur = cur->next;
            ++steps;
        }
    }

    // Collects all sentences belonging to `docIdx` in document order.
    void getDocumentSentences(int docIdx,
                              DynamicArray<SentenceNode*>& outSentences) const {
        outSentences.clear();
        SentenceNode* cur = head;
        while (cur != nullptr) {
            if (cur->docIdx == docIdx) {
                outSentences.pushBack(cur);
            }
            cur = cur->next;
        }
    }

    SentenceNode* getHead() const { return head; }
    SentenceNode* getTail() const { return tail; }
    int size() const { return count; }
};

struct QueryHistoryItem {
    MyString query;
    MyString category;
    int hitCount;
    MyString topDocTitle;
    double latencyMs;

    QueryHistoryItem()
        : query(""), category("All"), hitCount(0), topDocTitle(""), latencyMs(0.0) {}

    QueryHistoryItem(const MyString& q, const MyString& cat, int hits,
                     const MyString& topDoc, double ms)
        : query(q), category(cat), hitCount(hits), topDocTitle(topDoc), latencyMs(ms) {}
};

class HistoryList {
private:
    struct Node {
        QueryHistoryItem item;
        Node* prev;
        Node* next;
        explicit Node(const QueryHistoryItem& it) : item(it), prev(nullptr), next(nullptr) {}
    };

    Node* head;
    Node* tail;
    int count;

public:
    HistoryList() : head(nullptr), tail(nullptr), count(0) {}

    HistoryList(const HistoryList&) = delete;
    HistoryList& operator=(const HistoryList&) = delete;

    ~HistoryList() {
        clear();
    }

    void clear() {
        Node* curr = head;
        while (curr != nullptr) {
            Node* nxt = curr->next;
            delete curr;
            curr = nxt;
        }
        head = nullptr;
        tail = nullptr;
        count = 0;
    }

    void appendRecord(const QueryHistoryItem& item) {
        Node* node = new Node(item);
        if (tail == nullptr) {
            head = node;
            tail = node;
        } else {
            tail->next = node;
            node->prev = tail;
            tail = node;
        }
        ++count;
    }

    void collectNewestFirst(DynamicArray<QueryHistoryItem>& out) const {
        out.clear();
        out.reserve(count + 4);
        Node* curr = tail;
        while (curr != nullptr) {
            out.pushBack(curr->item);
            curr = curr->prev;
        }
    }

    int size() const { return count; }
};

#endif // DOUBLY_LINKED_LIST_H
