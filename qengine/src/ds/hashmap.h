// hashmap.h - hand-written open-addressing hash map from uint64_t keys to V.
// Linear probing, prime-sized table, tombstones for deletion.
#pragma once
#include <cstddef>
#include <cstdint>
#include <new>

namespace qe {

template <typename V>
class HashMap {
public:
    explicit HashMap(size_t initialCapacity = 17) { allocate(nextPrime(initialCapacity < 17 ? 17 : initialCapacity)); }
    ~HashMap() { delete[] slots_; }
    HashMap(const HashMap&) = delete;             // the slot array must never be freed twice
    HashMap& operator=(const HashMap&) = delete;

    // Inserts or overwrites.
    void put(uint64_t key, const V& value) {
        if ((size_ + tombstones_ + 1) * 10 > capacity_ * 7) rehash((size_ + 1) * 3 + 17);  // drops tombstones; load ~1/3 after
        size_t i = slotFor(key);
        size_t firstTomb = capacity_;
        while (true) {
            Slot& s = slots_[i];
            if (s.state == EMPTY) break;
            if (s.state == FULL && s.key == key) { s.value = value; return; }
            if (s.state == TOMB && firstTomb == capacity_) firstTomb = i;
            i = (i + 1 == capacity_) ? 0 : i + 1;
        }
        if (firstTomb != capacity_) { i = firstTomb; --tombstones_; }
        slots_[i].state = FULL;
        slots_[i].key = key;
        slots_[i].value = value;
        ++size_;
    }

    // Pointer to the value, or nullptr.  A tombstone does not end the search.
    V* get(uint64_t key) { return const_cast<V*>(static_cast<const HashMap*>(this)->get(key)); }
    const V* get(uint64_t key) const {
        size_t i = slotFor(key);
        while (true) {
            const Slot& s = slots_[i];
            if (s.state == EMPTY) return nullptr;
            if (s.state == FULL && s.key == key) return &s.value;
            i = (i + 1 == capacity_) ? 0 : i + 1;
        }
    }
    bool contains(uint64_t key) const { return get(key) != nullptr; }

    bool erase(uint64_t key) {
        size_t i = slotFor(key);
        while (true) {
            Slot& s = slots_[i];
            if (s.state == EMPTY) return false;
            if (s.state == FULL && s.key == key) {
                s.state = TOMB;
                --size_;
                ++tombstones_;
                return true;
            }
            i = (i + 1 == capacity_) ? 0 : i + 1;
        }
    }

    template <typename F>
    void forEach(F f) const {
        for (size_t i = 0; i < capacity_; ++i)
            if (slots_[i].state == FULL) f(slots_[i].key, slots_[i].value);
    }

    void clear() {
        for (size_t i = 0; i < capacity_; ++i) slots_[i].state = EMPTY;
        size_ = tombstones_ = 0;
    }

    size_t size() const { return size_; }
    size_t capacity() const { return capacity_; }
    size_t memoryBytes() const { return sizeof(*this) + capacity_ * sizeof(Slot); }

private:
    enum State : uint8_t { EMPTY = 0, FULL = 1, TOMB = 2 };
    struct Slot {
        uint64_t key = 0;
        V value{};
        State state = EMPTY;
    };

    static bool isPrime(size_t n) {
        if (n < 2) return false;
        for (size_t d = 2; d * d <= n; ++d)
            if (n % d == 0) return false;
        return true;
    }
    static size_t nextPrime(size_t n) {
        while (!isPrime(n)) ++n;
        return n;
    }
    size_t slotFor(uint64_t key) const {
        uint64_t h = key * 0x9E3779B97F4A7C15ull;  // Fibonacci hashing spreads consecutive tokens
        h ^= h >> 29;
        return static_cast<size_t>(h % capacity_);
    }
    void allocate(size_t cap) {
        capacity_ = cap;
        slots_ = new Slot[cap];
        size_ = tombstones_ = 0;
    }
    void rehash(size_t wanted) {
        Slot* old = slots_;
        size_t oldCap = capacity_;
        allocate(nextPrime(wanted));
        for (size_t i = 0; i < oldCap; ++i)
            if (old[i].state == FULL) put(old[i].key, old[i].value);
        delete[] old;
    }

    Slot* slots_ = nullptr;
    size_t capacity_ = 0;
    size_t size_ = 0;
    size_t tombstones_ = 0;
};

}  // namespace qe
