#ifndef TRIE_H
#define TRIE_H

#include "MyString.h"
#include "DynamicArray.h"

// ============================================================================
// Trie.h — 36-Way Alphanumeric Prefix Tree (Non-Linear DS)
// ----------------------------------------------------------------------------
// Role in Project: Indexes every unique non-stopword corpus token along with
//   its document frequency so the GUI delivers instant O(L) prefix completions
//   ranked by frequency, with a 1-character backspace fallback for typos.
// Complexity: O(L) prefix walk (independent of vocabulary size V), ~O(V * L) storage.
// ============================================================================

struct TrieSuggestion {
    MyString word;
    int freq;

    TrieSuggestion() : word(""), freq(0) {}
    TrieSuggestion(const MyString& w, int f) : word(w), freq(f) {}
};

class Trie {
private:
    static const int ALPHABET = 36; // 0..25 = 'a'..'z', 26..35 = '0'..'9'

    struct TrieNode {
        TrieNode* children[ALPHABET];
        bool isEnd;
        int docFreq;

        TrieNode() : isEnd(false), docFreq(0) {
            for (int i = 0; i < ALPHABET; ++i) {
                children[i] = nullptr;
            }
        }
    };

    TrieNode* root;
    int uniqueWords;
    int nodeCount;

    static int charToIndex(char c) {
        char lc = myToLowerChar(c);
        if (lc >= 'a' && lc <= 'z') return lc - 'a';
        if (lc >= '0' && lc <= '9') return 26 + (lc - '0');
        return -1;
    }

    static char indexToChar(int idx) {
        if (idx >= 0 && idx < 26) return static_cast<char>('a' + idx);
        if (idx >= 26 && idx < 36) return static_cast<char>('0' + (idx - 26));
        return '\0';
    }

    void destroyNode(TrieNode* node) {
        if (!node) return;
        for (int i = 0; i < ALPHABET; ++i) {
            if (node->children[i] != nullptr) {
                destroyNode(node->children[i]);
            }
        }
        delete node;
    }

    void collectWords(const TrieNode* node, MyString& buffer,
                      DynamicArray<TrieSuggestion>& outList, int capLimit) const {
        if (!node || outList.size() >= capLimit) return;
        if (node->isEnd) {
            outList.pushBack(TrieSuggestion(buffer, node->docFreq));
        }
        for (int i = 0; i < ALPHABET; ++i) {
            if (node->children[i] != nullptr && outList.size() < capLimit) {
                buffer.pushBack(indexToChar(i));
                collectWords(node->children[i], buffer, outList, capLimit);
                buffer.popBack();
            }
        }
    }

    static void sortSuggestionsDesc(DynamicArray<TrieSuggestion>& arr) {
        // Manual insertion sort by frequency descending, then alphabetical
        int n = arr.size();
        for (int i = 1; i < n; ++i) {
            TrieSuggestion key = arr[i];
            int j = i - 1;
            while (j >= 0 && (arr[j].freq < key.freq ||
                   (arr[j].freq == key.freq && arr[j].word.length() > key.word.length()))) {
                arr[j + 1] = arr[j];
                --j;
            }
            arr[j + 1] = key;
        }
    }

    const TrieNode* walkPrefix(const MyString& prefix) const {
        const TrieNode* curr = root;
        for (int i = 0; i < prefix.length(); ++i) {
            int idx = charToIndex(prefix[i]);
            if (idx < 0) return nullptr;
            if (!curr->children[idx]) return nullptr;
            curr = curr->children[idx];
        }
        return curr;
    }

public:
    Trie() : uniqueWords(0), nodeCount(1) {
        root = new TrieNode();
    }

    Trie(const Trie&) = delete;
    Trie& operator=(const Trie&) = delete;

    ~Trie() {
        clear();
        delete root;
        root = nullptr;
    }

    void clear() {
        if (root) {
            for (int i = 0; i < ALPHABET; ++i) {
                if (root->children[i] != nullptr) {
                    destroyNode(root->children[i]);
                    root->children[i] = nullptr;
                }
            }
        }
        uniqueWords = 0;
        nodeCount = 1;
    }

    void insert(const MyString& word, int freqIncrement = 1) {
        if (word.isEmpty()) return;
        TrieNode* curr = root;
        for (int i = 0; i < word.length(); ++i) {
            int idx = charToIndex(word[i]);
            if (idx < 0) continue;
            if (curr->children[idx] == nullptr) {
                curr->children[idx] = new TrieNode();
                ++nodeCount;
            }
            curr = curr->children[idx];
        }
        if (curr != root) {
            if (!curr->isEnd) {
                curr->isEnd = true;
                ++uniqueWords;
            }
            curr->docFreq += freqIncrement;
        }
    }

    bool contains(const MyString& word) const {
        const TrieNode* node = walkPrefix(word);
        return node != nullptr && node->isEnd;
    }

    void getSuggestions(const MyString& rawPrefix,
                        DynamicArray<MyString>& outWords,
                        int maxSuggestions = 6) const {
        outWords.clear();
        MyString prefix = rawPrefix.toLower().trim();
        if (prefix.isEmpty() || maxSuggestions <= 0) return;

        DynamicArray<TrieSuggestion> collected(64);
        const TrieNode* node = walkPrefix(prefix);

        if (node != nullptr) {
            MyString buf(prefix);
            collectWords(node, buf, collected, 120);
        }

        // 1-char backspace fuzzy fallback if exact prefix yields nothing
        if (collected.isEmpty() && prefix.length() >= 3) {
            MyString shorter = prefix.substr(0, prefix.length() - 1);
            const TrieNode* fallbackNode = walkPrefix(shorter);
            if (fallbackNode != nullptr) {
                MyString buf(shorter);
                collectWords(fallbackNode, buf, collected, 80);
            }
        }

        sortSuggestionsDesc(collected);
        int limit = (collected.size() < maxSuggestions) ? collected.size() : maxSuggestions;
        for (int i = 0; i < limit; ++i) {
            outWords.pushBack(collected[i].word);
        }
    }

    int getUniqueWordCount() const { return uniqueWords; }
    int getNodeCount() const { return nodeCount; }
};

#endif // TRIE_H
