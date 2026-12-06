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
//      and stem -> sorted Posting list (TurnNode* pointers) in O(1) avg time.
//   3. TeamIndexTable: Second-level hash partition mapping TeamID (e.g.
//      TS3006) -> dedicated InvertedIndex + turns list + observed final stage
//      for ~35x smaller scan volume on team-scoped searches.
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
    TurnNode* turn;
    int termFreq;

    Posting() : turn(nullptr), termFreq(0) {}
    Posting(TurnNode* t, int tf) : turn(t), termFreq(tf) {}
};

class InvertedIndex {
public:
    struct Entry {
        MyString term;
        DynamicArray<Posting> postings; // Maintained sorted by turn->turnId ascending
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

    void addOccurrence(const MyString& rawTerm, TurnNode* turn) {
        if (!turn || rawTerm.isEmpty()) return;
        MyString term = rawTerm.toLower();
        Entry* entry = findOrCreate(term);
        entry->totalOccurrences += 1;

        int n = entry->postings.size();
        if (n > 0 && entry->postings[n - 1].turn == turn) {
            entry->postings[n - 1].termFreq += 1;
        } else {
            entry->postings.pushBack(Posting(turn, 1));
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

    // Collects all entries for graph/vocabulary processing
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

    int getTermCount() const { return termCount; }
    int getBucketCount() const { return bucketCount; }
    int getCollisionCount() const { return collisionCount; }
};

// ============================================================================
// TeamIndexTable — O(1) Team-Partitioned Inverted Index HashTable
// Maps TeamID (e.g. "TS3006") -> dedicated InvertedIndex + chronological turns
// + observed meeting stages, making team-filtered search ~35x faster.
// ============================================================================
class TeamIndexTable {
public:
    struct TeamBucket {
        MyString teamId;
        DynamicArray<TurnNode*> turns;
        InvertedIndex* index;
        char lastStage;
        MyString stagesMask; // e.g. "abcd" or "abc"
        TeamBucket* next;

        TeamBucket(const MyString& tid, TeamBucket* nxt = nullptr)
            : teamId(tid),
              turns(64),
              index(new InvertedIndex(1031)),
              lastStage('a'),
              stagesMask(""),
              next(nxt) {}

        ~TeamBucket() {
            delete index;
            index = nullptr;
        }
    };

private:
    TeamBucket** buckets;
    int bucketCount;
    int teamCount;

    TeamBucket* findOrCreate(const MyString& teamId) {
        MyString key = teamId.toLower();
        int idx = static_cast<int>(myHashString(key) % static_cast<unsigned long long>(bucketCount));
        TeamBucket* curr = buckets[idx];
        while (curr != nullptr) {
            if (curr->teamId.equalsIgnoreCase(teamId)) return curr;
            curr = curr->next;
        }
        TeamBucket* created = new TeamBucket(teamId, buckets[idx]);
        buckets[idx] = created;
        ++teamCount;
        return created;
    }

public:
    explicit TeamIndexTable(int numBuckets = 97)
        : bucketCount(numBuckets > 8 ? numBuckets : 97), teamCount(0) {
        buckets = new TeamBucket*[bucketCount];
        for (int i = 0; i < bucketCount; ++i) buckets[i] = nullptr;
    }

    TeamIndexTable(const TeamIndexTable&) = delete;
    TeamIndexTable& operator=(const TeamIndexTable&) = delete;

    ~TeamIndexTable() {
        clear();
        delete[] buckets;
        buckets = nullptr;
    }

    void clear() {
        for (int i = 0; i < bucketCount; ++i) {
            TeamBucket* curr = buckets[i];
            while (curr != nullptr) {
                TeamBucket* nxt = curr->next;
                delete curr;
                curr = nxt;
            }
            buckets[i] = nullptr;
        }
        teamCount = 0;
    }

    void registerMeetingStage(const MyString& teamId, char stage) {
        TeamBucket* b = findOrCreate(teamId);
        char st = myToLowerChar(stage);
        if (st > b->lastStage) b->lastStage = st;
        char tmp[2] = { st, '\0' };
        if (!b->stagesMask.containsIgnoreCase(tmp)) {
            b->stagesMask.pushBack(st);
        }
    }

    void addTurn(TurnNode* turn) {
        if (!turn) return;
        TeamBucket* b = findOrCreate(turn->teamId);
        b->turns.pushBack(turn);
        char st = myToLowerChar(turn->stage);
        if (st > b->lastStage) b->lastStage = st;
    }

    void addTermOccurrence(const MyString& teamId, const MyString& term, TurnNode* turn) {
        if (!turn || term.isEmpty()) return;
        TeamBucket* b = findOrCreate(teamId);
        b->index->addOccurrence(term, turn);
    }

    const TeamBucket* lookupTeam(const MyString& teamId) const {
        if (teamId.isEmpty()) return nullptr;
        MyString key = teamId.toLower();
        int idx = static_cast<int>(myHashString(key) % static_cast<unsigned long long>(bucketCount));
        TeamBucket* curr = buckets[idx];
        while (curr != nullptr) {
            if (curr->teamId.equalsIgnoreCase(teamId)) return curr;
            curr = curr->next;
        }
        return nullptr;
    }

    char getLastStage(const MyString& teamId) const {
        const TeamBucket* b = lookupTeam(teamId);
        return b ? b->lastStage : 'd';
    }

    int getTeamCount() const { return teamCount; }
};

#endif // HASH_TABLE_H
