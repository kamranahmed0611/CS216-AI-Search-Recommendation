#ifndef HEAP_H
#define HEAP_H

#include "DynamicArray.h"

// ============================================================================
// Heap.h — Unified Binary Heap & Heap Sort Templates (Non-Linear DS)
// ----------------------------------------------------------------------------
// Role in Project:
//   - MaxHeap<T> (BinaryHeap<T, true>): Extracts Top-K BM25 + Stage-Weighted
//     search results without sorting every candidate (O(N log K)).
//   - MinHeap<T> (BinaryHeap<T, false>): Drives Dijkstra's priority queue in
//     WeightedGraph for shortest semantic meeting traversal (O((V+E) log V)).
//   - manualHeapSortDesc / Asc: In-place O(N log N) deterministic sorting.
// ============================================================================

template <typename T, bool IsMax>
class BinaryHeap {
private:
    DynamicArray<T> data;

    // Returns true if candidate element `a` has strictly higher heap priority than `b`.
    static bool hasHigherPriority(const T& a, const T& b) {
        if (IsMax) return b < a; // MaxHeap: larger values bubble toward root
        return a < b;            // MinHeap: smaller values bubble toward root
    }

    // Restores heap order bottom-up after insertion at index `idx` — O(log N).
    void siftUp(int idx) {
        while (idx > 0) {
            int parent = (idx - 1) / 2;
            if (hasHigherPriority(data[idx], data[parent])) {
                T tmp = data[parent];
                data[parent] = data[idx];
                data[idx] = tmp;
                idx = parent;
            } else {
                break;
            }
        }
    }

    // Restores heap order top-down after extracting the root — O(log N).
    void siftDown(int idx) {
        int n = data.size();
        while (true) {
            int left = 2 * idx + 1;
            int right = 2 * idx + 2;
            int best = idx;

            if (left < n && hasHigherPriority(data[left], data[best])) best = left;
            if (right < n && hasHigherPriority(data[right], data[best])) best = right;

            if (best != idx) {
                T tmp = data[idx];
                data[idx] = data[best];
                data[best] = tmp;
                idx = best;
            } else {
                break;
            }
        }
    }

public:
    BinaryHeap() : data(16) {}

    void clear() { data.clear(); }
    bool isEmpty() const { return data.isEmpty(); }
    int size() const { return data.size(); }

    void push(const T& item) {
        data.pushBack(item);
        siftUp(data.size() - 1);
    }

    bool peek(T& outItem) const {
        if (data.isEmpty()) return false;
        outItem = data[0];
        return true;
    }

    bool pop(T& outItem) {
        if (data.isEmpty()) return false;
        outItem = data[0];
        int last = data.size() - 1;
        if (last > 0) {
            data[0] = data[last];
            data.popBack();
            siftDown(0);
        } else {
            data.popBack();
        }
        return true;
    }
};

template <typename T>
using MaxHeap = BinaryHeap<T, true>;

template <typename T>
using MinHeap = BinaryHeap<T, false>;

// Sorts a DynamicArray in descending order via MaxHeap extraction — O(N log N).
template <typename T>
inline void manualHeapSortDesc(DynamicArray<T>& arr) {
    MaxHeap<T> heap;
    for (int i = 0; i < arr.size(); ++i) {
        heap.push(arr[i]);
    }
    arr.clear();
    T item;
    while (heap.pop(item)) {
        arr.pushBack(item);
    }
}

// Sorts a DynamicArray in ascending order via MinHeap extraction — O(N log N).
template <typename T>
inline void manualHeapSortAsc(DynamicArray<T>& arr) {
    MinHeap<T> heap;
    for (int i = 0; i < arr.size(); ++i) {
        heap.push(arr[i]);
    }
    arr.clear();
    T item;
    while (heap.pop(item)) {
        arr.pushBack(item);
    }
}

#endif // HEAP_H
