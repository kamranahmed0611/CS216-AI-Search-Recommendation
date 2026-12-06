#ifndef QUEUE_H
#define QUEUE_H

// ============================================================================
// Queue.h — Manual FIFO Linked Queue Template (Linear DS)
// ----------------------------------------------------------------------------
// Role in Project: Shared by WeightedGraph BFS level-order exploration and
//   VoiceEngine asynchronous SAPI text-to-speech utterance scheduling.
// Complexity: O(1) enqueue, dequeue, and front; O(N) destructor cleanup.
// ============================================================================

template <typename T>
class Queue {
private:
    struct Node {
        T data;
        Node* next;
        explicit Node(const T& val) : data(val), next(nullptr) {}
    };

    Node* frontNode;
    Node* rearNode;
    int count;

public:
    Queue() : frontNode(nullptr), rearNode(nullptr), count(0) {}

    Queue(const Queue&) = delete;
    Queue& operator=(const Queue&) = delete;

    ~Queue() {
        clear();
    }

    void clear() {
        while (frontNode != nullptr) {
            Node* nxt = frontNode->next;
            delete frontNode;
            frontNode = nxt;
        }
        rearNode = nullptr;
        count = 0;
    }

    void enqueue(const T& val) {
        Node* node = new Node(val);
        if (rearNode != nullptr) {
            rearNode->next = node;
        } else {
            frontNode = node;
        }
        rearNode = node;
        ++count;
    }

    bool dequeue(T& outVal) {
        if (!frontNode) return false;
        outVal = frontNode->data;
        Node* old = frontNode;
        frontNode = frontNode->next;
        if (frontNode == nullptr) rearNode = nullptr;
        delete old;
        --count;
        return true;
    }

    bool front(T& outVal) const {
        if (!frontNode) return false;
        outVal = frontNode->data;
        return true;
    }

    bool isEmpty() const { return frontNode == nullptr; }
    int size() const { return count; }
};

#endif // QUEUE_H
