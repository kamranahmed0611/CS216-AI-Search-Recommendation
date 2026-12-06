#ifndef STACK_H
#define STACK_H

// ============================================================================
// Stack.h — Manual LIFO Singly Linked Stack Template (Linear DS)
// ----------------------------------------------------------------------------
// Role in Project: Powers bidirectional navigation (`backHistory` and
//   `forwardHistory`) across search queries and graph inspections.
// Complexity: O(1) push, pop, and peek; O(N) deterministic ~Stack() cleanup.
// ============================================================================

template <typename T>
class Stack {
private:
    struct Node {
        T data;
        Node* next;
        explicit Node(const T& val, Node* nxt = nullptr) : data(val), next(nxt) {}
    };

    Node* topNode;
    int count;

public:
    Stack() : topNode(nullptr), count(0) {}

    Stack(const Stack&) = delete;
    Stack& operator=(const Stack&) = delete;

    ~Stack() {
        clear();
    }

    void clear() {
        while (topNode != nullptr) {
            Node* nxt = topNode->next;
            delete topNode;
            topNode = nxt;
        }
        count = 0;
    }

    void push(const T& val) {
        topNode = new Node(val, topNode);
        ++count;
    }

    bool pop(T& outVal) {
        if (!topNode) return false;
        outVal = topNode->data;
        Node* old = topNode;
        topNode = topNode->next;
        delete old;
        --count;
        return true;
    }

    bool peek(T& outVal) const {
        if (!topNode) return false;
        outVal = topNode->data;
        return true;
    }

    bool isEmpty() const { return topNode == nullptr; }
    int size() const { return count; }
};

#endif // STACK_H
