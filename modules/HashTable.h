#ifndef HASH_TABLE_H
#define HASH_TABLE_H

#include "MyString.h"
#include "DynamicArray.h"
#include "DoublyLinkedList.h"

// ============================================================================
// HashTable.h — Separate Chaining Hash Tables (Non-Linear DS)
// ----------------------------------------------------------------------------
// Role in Project:
//   1. StopwordSet: O(1) avg filler-word filter during indexing and querying.
//   2. InvertedIndex: Global djb2 separate-chaining table mapping each token
//      and stem -> sorted Posting list (SentenceNode* pointers) in O(1) avg.
//   3. CategoryIndexTable: Second-level hash partition mapping Category (e.g.
//      "AI & ML", "Systems") -> dedicated InvertedIndex + sentence list for
//      partitioned category-scoped searches.
// Complexity: O(1) avg insert/lookup; prime bucket counts keep chains short.
// ============================================================================

inline unsigned long long myHashString(const MyString& key) {
    unsigned long long h = 5381ULL;
    for (int i = 0; i < key.length(); ++i) {
        unsigned char ch = static_cast<unsigned char>(myToLowerChar(key[i]));
        h = ((h << 5) + h) + ch; // h * 33 + ch
    }
    return h;
}

class StopwordSet {
private:
    struct Node {
        MyString word;
        Node* next;
        explicit Node(const MyString& w, Node* nxt = nullptr) : word(w), next(nxt) {}
    };

    Node** buckets;
    int bucketCount;
    int count;

public:
    explicit StopwordSet(int numBuckets = 1031)
        : bucketCount(numBuckets > 8 ? numBuckets : 1031), count(0) {
        buckets = new Node*[bucketCount];
        for (int i = 0; i < bucketCount; ++i) buckets[i] = nullptr;
    }

    StopwordSet(const StopwordSet&) = delete;
    StopwordSet& operator=(const StopwordSet&) = delete;

    ~StopwordSet() {
        clear();
        delete[] buckets;
        buckets = nullptr;
    }

    void clear() {
        for (int i = 0; i < bucketCount; ++i) {
            Node* curr = buckets[i];
            while (curr != nullptr) {
                Node* nxt = curr->next;
                delete curr;
                curr = nxt;
            }
            buckets[i] = nullptr;
        }
        count = 0;
    }

    void insert(const MyString& rawWord) {
        MyString w = rawWord.toLower().trim();
        if (w.isEmpty()) return;
        int idx = static_cast<int>(myHashString(w) % static_cast<unsigned long long>(bucketCount));
        Node* curr = buckets[idx];
        while (curr != nullptr) {
            if (curr->word.equals(w)) return;
            curr = curr->next;
        }
        buckets[idx] = new Node(w, buckets[idx]);
        ++count;
    }

    bool contains(const MyString& rawWord) const {
        MyString w = rawWord.toLower();
        int idx = static_cast<int>(myHashString(w) % static_cast<unsigned long long>(bucketCount));
        Node* curr = buckets[idx];
        while (curr != nullptr) {
            if (curr->word.equals(w)) return true;
            curr = curr->next;
        }
        return false;
    }

    int size() const { return count; }
};

struct Posting {
    SentenceNode* sentence;
    int termFreq;

    Posting() : sentence(nullptr), termFreq(0) {}
    Posting(SentenceNode* s, int tf) : sentence(s), termFreq(tf) {}
};

class InvertedIndex {
public:
    struct Entry {
        MyString term;
        DynamicArray<Posting> postings; // Maintained sorted by sentence->sentenceId ascending
        int totalOccurrences;
        Entry* next;

        explicit Entry(const MyString& t, Entry* nxt = nullptr)
            : term(t), postings(4), totalOccurrences(0), next(nxt) {}
    };

private:
    Entry** buckets;
    int bucketCount;
    int termCount;
    int collisionCount;

    Entry* findOrCreate(const MyString& term) {
        int idx = static_cast<int>(myHashString(term) % static_cast<unsigned long long>(bucketCount));
        Entry* curr = buckets[idx];
        while (curr != nullptr) {
            if (curr->term.equals(term)) return curr;
            curr = curr->next;
        }
        if (buckets[idx] != nullptr) ++collisionCount;
        Entry* created = new Entry(term, buckets[idx]);
        buckets[idx] = created;
        ++termCount;
        return created;
    }

public:
    explicit InvertedIndex(int numBuckets = 16381)
        : bucketCount(numBuckets > 64 ? numBuckets : 16381),
          termCount(0),
          collisionCount(0) {
        buckets = new Entry*[bucketCount];
        for (int i = 0; i < bucketCount; ++i) buckets[i] = nullptr;
    }

    InvertedIndex(const InvertedIndex&) = delete;
    InvertedIndex& operator=(const InvertedIndex&) = delete;

    ~InvertedIndex() {
        clear();
        delete[] buckets;
        buckets = nullptr;
    }

    void clear() {
        for (int i = 0; i < bucketCount; ++i) {
            Entry* curr = buckets[i];
            while (curr != nullptr) {
                Entry* nxt = curr->next;
                delete curr;
                curr = nxt;
            }
            buckets[i] = nullptr;
        }
        termCount = 0;
        collisionCount = 0;
    }

    void addOccurrence(const MyString& rawTerm, SentenceNode* s) {
        if (!s || rawTerm.isEmpty()) return;
        MyString term = rawTerm.toLower();
        Entry* entry = findOrCreate(term);
        entry->totalOccurrences += 1;

        int n = entry->postings.size();
        if (n > 0 && entry->postings[n - 1].sentence == s) {
            entry->postings[n - 1].termFreq += 1;
        } else {
            entry->postings.pushBack(Posting(s, 1));
        }
    }

    const Entry* lookup(const MyString& rawTerm) const {
        if (rawTerm.isEmpty()) return nullptr;
        MyString term = rawTerm.toLower();
        int idx = static_cast<int>(myHashString(term) % static_cast<unsigned long long>(bucketCount));
        Entry* curr = buckets[idx];
        while (curr != nullptr) {
            if (curr->term.equals(term)) return curr;
            curr = curr->next;
        }
        return nullptr;
    }

    void getAllEntries(DynamicArray<const Entry*>& outEntries) const {
        outEntries.clear();
        outEntries.reserve(termCount + 8);
        for (int i = 0; i < bucketCount; ++i) {
            Entry* curr = buckets[i];
            while (curr != nullptr) {
                outEntries.pushBack(curr);
                curr = curr->next;
            }
        }
    }

    int getUniqueTermCount() const { return termCount; }
    int getBucketCount() const { return bucketCount; }
    int getCollisionCount() const { return collisionCount; }
};

// ============================================================================
// CategoryIndexTable — O(1) Category-Partitioned Inverted Index HashTable
// Maps Category -> dedicated InvertedIndex + chronological sentences list,
// accelerating category-scoped queries without scanning unrelated documents.
// ============================================================================
class CategoryIndexTable {
public:
    struct CategoryBucket {
        MyString category;
        DynamicArray<SentenceNode*> sentences;
        InvertedIndex* index;
        CategoryBucket* next;

        CategoryBucket(const MyString& cat, CategoryBucket* nxt = nullptr)
            : category(cat),
              sentences(64),
              index(new InvertedIndex(1031)),
              next(nxt) {}

        ~CategoryBucket() {
            delete index;
            index = nullptr;
        }
    };

private:
    CategoryBucket** buckets;
    int bucketCount;
    int categoryCount;

    CategoryBucket* findOrCreate(const MyString& cat) {
        MyString key = cat.toLower().trim();
        int idx = static_cast<int>(myHashString(key) % static_cast<unsigned long long>(bucketCount));
        CategoryBucket* curr = buckets[idx];
        while (curr != nullptr) {
            if (curr->category.equalsIgnoreCase(cat)) return curr;
            curr = curr->next;
        }
        CategoryBucket* created = new CategoryBucket(cat, buckets[idx]);
        buckets[idx] = created;
        ++categoryCount;
        return created;
    }

public:
    explicit CategoryIndexTable(int numBuckets = 97)
        : bucketCount(numBuckets > 8 ? numBuckets : 97), categoryCount(0) {
        buckets = new CategoryBucket*[bucketCount];
        for (int i = 0; i < bucketCount; ++i) buckets[i] = nullptr;
    }

    CategoryIndexTable(const CategoryIndexTable&) = delete;
    CategoryIndexTable& operator=(const CategoryIndexTable&) = delete;

    ~CategoryIndexTable() {
        clear();
        delete[] buckets;
        buckets = nullptr;
    }

    void clear() {
        for (int i = 0; i < bucketCount; ++i) {
            CategoryBucket* curr = buckets[i];
            while (curr != nullptr) {
                CategoryBucket* nxt = curr->next;
                delete curr;
                curr = nxt;
            }
            buckets[i] = nullptr;
        }
        categoryCount = 0;
    }

    void addSentence(SentenceNode* s) {
        if (!s || s->category.isEmpty()) return;
        CategoryBucket* b = findOrCreate(s->category);
        b->sentences.pushBack(s);
    }

    void addTermOccurrence(const MyString& cat, const MyString& term, SentenceNode* s) {
        if (!s || cat.isEmpty() || term.isEmpty()) return;
        CategoryBucket* b = findOrCreate(cat);
        b->index->addOccurrence(term, s);
    }

    const CategoryBucket* lookupCategory(const MyString& cat) const {
        if (cat.isEmpty()) return nullptr;
        MyString key = cat.toLower().trim();
        int idx = static_cast<int>(myHashString(key) % static_cast<unsigned long long>(bucketCount));
        CategoryBucket* curr = buckets[idx];
        while (curr != nullptr) {
            if (curr->category.equalsIgnoreCase(cat)) return curr;
            curr = curr->next;
        }
        return nullptr;
    }

    int getCategoryCount() const { return categoryCount; }
};

#endif // HASH_TABLE_H
