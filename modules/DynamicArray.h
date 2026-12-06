#ifndef DYNAMIC_ARRAY_H
#define DYNAMIC_ARRAY_H

// ============================================================================
// DynamicArray.h — Manual Contiguous Resizable Array Template (Linear DS)
// ----------------------------------------------------------------------------
// Role in Project: Stores variable-length InvertedIndex posting lists,
//   search hits, meeting turn pointers, and graph adjacency lists in
//   contiguous memory using 2x capacity doubling with Rule-of-Three + Move.
// Complexity: O(1) random access [], O(1) amortized pushBack, O(N) contains.
// ============================================================================

template <typename T>
class DynamicArray {
private:
    T* items;
    int count;
    int capacity;

    void grow(int minCap) {
        int newCap = (capacity > 0) ? capacity * 2 : 8;
        if (newCap < minCap) newCap = minCap;
        T* next = new T[newCap];
        for (int i = 0; i < count; ++i) {
            next[i] = items[i];
        }
        delete[] items;
        items = next;
        capacity = newCap;
    }

public:
    explicit DynamicArray(int initialCap = 8) {
        capacity = (initialCap > 0) ? initialCap : 8;
        count = 0;
        items = new T[capacity];
    }

    DynamicArray(const DynamicArray<T>& other) {
        capacity = other.capacity > 0 ? other.capacity : 8;
        count = other.count;
        items = new T[capacity];
        for (int i = 0; i < count; ++i) {
            items[i] = other.items[i];
        }
    }

    DynamicArray(DynamicArray<T>&& other) noexcept
        : items(other.items), count(other.count), capacity(other.capacity) {
        other.items = new T[8];
        other.count = 0;
        other.capacity = 8;
    }

    ~DynamicArray() {
        delete[] items;
        items = nullptr;
        count = 0;
        capacity = 0;
    }

    DynamicArray<T>& operator=(const DynamicArray<T>& other) {
        if (this == &other) return *this;
        delete[] items;
        capacity = other.capacity > 0 ? other.capacity : 8;
        count = other.count;
        items = new T[capacity];
        for (int i = 0; i < count; ++i) {
            items[i] = other.items[i];
        }
        return *this;
    }

    DynamicArray<T>& operator=(DynamicArray<T>&& other) noexcept {
        if (this == &other) return *this;
        delete[] items;
        items = other.items;
        count = other.count;
        capacity = other.capacity;
        other.items = new T[8];
        other.count = 0;
        other.capacity = 8;
        return *this;
    }

    void pushBack(const T& val) {
        if (count >= capacity) {
            grow(count + 1);
        }
        items[count++] = val;
    }

    void popBack() {
        if (count > 0) --count;
    }

    void clear() {
        count = 0;
    }

    void reserve(int minCap) {
        if (minCap > capacity) {
            grow(minCap);
        }
    }

    void removeAt(int index) {
        if (index < 0 || index >= count) return;
        for (int i = index; i < count - 1; ++i) {
            items[i] = items[i + 1];
        }
        --count;
    }

    bool contains(const T& val) const {
        for (int i = 0; i < count; ++i) {
            if (items[i] == val) return true;
        }
        return false;
    }

    int size() const { return count; }
    int getCapacity() const { return capacity; }
    bool isEmpty() const { return count == 0; }

    T& operator[](int index) { return items[index]; }
    const T& operator[](int index) const { return items[index]; }
};

#endif // DYNAMIC_ARRAY_H
