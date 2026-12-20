#ifndef AVL_TREE_H
#define AVL_TREE_H

#include "MyString.h"
#include "DynamicArray.h"

// ============================================================================
// AVLTree.h — Self-Balancing Binary Search Tree for Document Catalog (DS #5)
// ----------------------------------------------------------------------------
// Role in Project: Indexes every document's metadata keyed by lowercase title
//   with strict AVL height invariants (|balanceFactor| <= 1) via explicit
//   LL, RR, LR, and RL rotations. Supports O(log D) exact title lookup,
//   O(D) alphabetically sorted in-order catalog traversal, and year-range
//   filtering.
// Complexity: O(log D) insert/findByTitle, O(D) in-order / year-range scan.
// ============================================================================

struct DocSummary {
    int docIdx;
    MyString title;
    MyString author;
    MyString source;
    int year;
    MyString category;
    MyString url;
    int sentenceCount;

    DocSummary()
        : docIdx(-1),
          title(""),
          author(""),
          source(""),
          year(0),
          category(""),
          url(""),
          sentenceCount(0) {}

    DocSummary(int idx, const MyString& t, const MyString& a, const MyString& s,
               int y, const MyString& c, const MyString& u, int sc)
        : docIdx(idx),
          title(t),
          author(a),
          source(s),
          year(y),
          category(c),
          url(u),
          sentenceCount(sc) {}
};

class AVLTree {
private:
    struct AVLNode {
        MyString key; // title.toLower()
        DocSummary doc;
        int height;
        AVLNode* left;
        AVLNode* right;

        AVLNode(const MyString& k, const DocSummary& d)
            : key(k), doc(d), height(1), left(nullptr), right(nullptr) {}
    };

    AVLNode* root;
    int nodeCount;
    int rotationCount;

    static int nodeHeight(const AVLNode* n) {
        return n ? n->height : 0;
    }

    static int maxInt(int a, int b) {
        return (a > b) ? a : b;
    }

    static void updateHeight(AVLNode* n) {
        if (!n) return;
        n->height = 1 + maxInt(nodeHeight(n->left), nodeHeight(n->right));
    }

    static int balanceFactor(const AVLNode* n) {
        return n ? (nodeHeight(n->left) - nodeHeight(n->right)) : 0;
    }

    AVLNode* rotateRight(AVLNode* y) {
        AVLNode* x = y->left;
        AVLNode* t2 = x->right;
        x->right = y;
        y->left = t2;
        updateHeight(y);
        updateHeight(x);
        ++rotationCount;
        return x;
    }

    AVLNode* rotateLeft(AVLNode* x) {
        AVLNode* y = x->right;
        AVLNode* t2 = y->left;
        y->left = x;
        x->right = t2;
        updateHeight(x);
        updateHeight(y);
        ++rotationCount;
        return y;
    }

    AVLNode* insertRec(AVLNode* node, const MyString& key, const DocSummary& doc) {
        if (!node) {
            ++nodeCount;
            return new AVLNode(key, doc);
        }

        int cmp = myStrCmp(key.c_str(), node->key.c_str());
        if (cmp < 0) {
            node->left = insertRec(node->left, key, doc);
        } else if (cmp > 0) {
            node->right = insertRec(node->right, key, doc);
        } else {
            node->doc = doc;
            return node;
        }

        updateHeight(node);
        int bf = balanceFactor(node);

        // LL Case
        if (bf > 1 && myStrCmp(key.c_str(), node->left->key.c_str()) < 0) {
            return rotateRight(node);
        }
        // RR Case
        if (bf < -1 && myStrCmp(key.c_str(), node->right->key.c_str()) > 0) {
            return rotateLeft(node);
        }
        // LR Case
        if (bf > 1 && myStrCmp(key.c_str(), node->left->key.c_str()) > 0) {
            node->left = rotateLeft(node->left);
            return rotateRight(node);
        }
        // RL Case
        if (bf < -1 && myStrCmp(key.c_str(), node->right->key.c_str()) < 0) {
            node->right = rotateRight(node->right);
            return rotateLeft(node);
        }

        return node;
    }

    static void destroyRec(AVLNode* node) {
        if (!node) return;
        destroyRec(node->left);
        destroyRec(node->right);
        delete node;
    }

    static void inOrderRec(const AVLNode* node, DynamicArray<DocSummary>& out) {
        if (!node) return;
        inOrderRec(node->left, out);
        out.pushBack(node->doc);
        inOrderRec(node->right, out);
    }

    static void yearRangeRec(const AVLNode* node, int minYear, int maxYear,
                             DynamicArray<DocSummary>& out) {
        if (!node) return;
        yearRangeRec(node->left, minYear, maxYear, out);
        if (node->doc.year >= minYear && node->doc.year <= maxYear) {
            out.pushBack(node->doc);
        }
        yearRangeRec(node->right, minYear, maxYear, out);
    }

    static bool verifyRec(const AVLNode* node, const char* minKey, const char* maxKey) {
        if (!node) return true;
        if (minKey && myStrCmp(node->key.c_str(), minKey) <= 0) return false;
        if (maxKey && myStrCmp(node->key.c_str(), maxKey) >= 0) return false;

        int lh = nodeHeight(node->left);
        int rh = nodeHeight(node->right);
        if (node->height != 1 + maxInt(lh, rh)) return false;

        int bf = lh - rh;
        if (bf < -1 || bf > 1) return false;

        return verifyRec(node->left, minKey, node->key.c_str()) &&
               verifyRec(node->right, node->key.c_str(), maxKey);
    }

public:
    AVLTree() : root(nullptr), nodeCount(0), rotationCount(0) {}

    AVLTree(const AVLTree&) = delete;
    AVLTree& operator=(const AVLTree&) = delete;

    ~AVLTree() {
        clear();
    }

    void clear() {
        destroyRec(root);
        root = nullptr;
        nodeCount = 0;
        rotationCount = 0;
    }

    void insert(const DocSummary& doc) {
        MyString key = doc.title.toLower().trim();
        if (key.isEmpty()) return;
        root = insertRec(root, key, doc);
    }

    const DocSummary* findByTitle(const MyString& title) const {
        MyString key = title.toLower().trim();
        const AVLNode* curr = root;
        while (curr != nullptr) {
            int cmp = myStrCmp(key.c_str(), curr->key.c_str());
            if (cmp == 0) return &curr->doc;
            curr = (cmp < 0) ? curr->left : curr->right;
        }
        return nullptr;
    }

    void collectInOrder(DynamicArray<DocSummary>& out) const {
        out.clear();
        out.reserve(nodeCount + 4);
        inOrderRec(root, out);
    }

    void collectByYearRange(int minYear, int maxYear, DynamicArray<DocSummary>& out) const {
        out.clear();
        yearRangeRec(root, minYear, maxYear, out);
    }

    bool verifyBalanced() const {
        return verifyRec(root, nullptr, nullptr);
    }

    int size() const { return nodeCount; }
    int getHeight() const { return nodeHeight(root); }
    int getRotationCount() const { return rotationCount; }
};

#endif // AVL_TREE_H
