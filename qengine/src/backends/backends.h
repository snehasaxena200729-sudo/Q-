// backends.h - declarations of the concrete backends.
#pragma once
#include <vector>
#include "backend.h"
#include "../ds/fenwick.h"
#include "../ds/hashmap.h"
#include "../ds/node_pool.h"
#include "../ds/segtree.h"

namespace qe {

// Unsorted vector that scans everything on every call: slow but obviously correct.
class ReferenceQueue : public QueueBackend {
public:
    explicit ReferenceQueue(Policy p) : QueueBackend(p) {}
    bool push(const Entry& e) override;
    bool pop(Entry& out) override;
    bool remove(uint64_t seq) override;
    bool find(uint64_t seq, Entry& out) const override;
    long long position(uint64_t seq) const override;
    size_t size() const override { return items_.size(); }
    size_t memoryBytes() const override { return sizeof(*this) + items_.capacity() * sizeof(Entry); }
    bool supports(Policy) const override { return true; }
private:
    std::vector<Entry> items_;
};

// Sorted array; serving shifts everyone forward.
class ArrayQueue : public QueueBackend {
public:
    explicit ArrayQueue(Policy p) : QueueBackend(p) {}
    ~ArrayQueue() override { delete[] data_; }
    bool push(const Entry& e) override;
    bool pop(Entry& out) override;
    bool remove(uint64_t seq) override;
    bool find(uint64_t seq, Entry& out) const override;
    long long position(uint64_t seq) const override;
    size_t size() const override { return count_; }
    size_t memoryBytes() const override { return sizeof(*this) + cap_ * sizeof(Entry); }
    bool supports(Policy) const override { return true; }
private:
    long long indexOf(uint64_t seq) const;
    Entry* data_ = nullptr;
    size_t count_ = 0;
    size_t cap_ = 0;
};

// Ring buffer (power-of-two size) kept in serving order; serve moves the head.
class CircularQueue : public QueueBackend {
public:
    CircularQueue(Policy p, size_t capacity, bool growable);
    ~CircularQueue() override { delete[] ring_; }
    bool push(const Entry& e) override;
    bool pop(Entry& out) override;
    bool remove(uint64_t seq) override;
    bool find(uint64_t seq, Entry& out) const override;
    long long position(uint64_t seq) const override;
    size_t size() const override { return count_; }
    size_t memoryBytes() const override { return sizeof(*this) + (mask_ + 1) * sizeof(Entry); }
    bool supports(Policy) const override { return true; }
private:
    Entry& at(size_t i) { return ring_[(head_ + i) & mask_]; }
    const Entry& at(size_t i) const { return ring_[(head_ + i) & mask_]; }
    long long indexOf(uint64_t seq) const;  // O(P log n) binary search
    void grow();
    Entry* ring_;
    size_t mask_;
    size_t head_ = 0;
    size_t count_ = 0;
    bool growable_;
};

// Singly linked list in serving order.
class LinkedListQueue : public QueueBackend {
public:
    LinkedListQueue(Policy p, bool pooled) : QueueBackend(p), pooled_(pooled) {}
    ~LinkedListQueue() override;
    bool push(const Entry& e) override;
    bool pop(Entry& out) override;
    bool remove(uint64_t seq) override;
    bool find(uint64_t seq, Entry& out) const override;
    long long position(uint64_t seq) const override;
    size_t size() const override { return count_; }
    size_t memoryBytes() const override;
    bool supports(Policy) const override { return true; }
    struct Node { Entry e; Node* next = nullptr; };
private:
    Node* newNode();
    void freeNode(Node* n);
    Node* head_ = nullptr;
    Node* tail_ = nullptr;
    size_t count_ = 0;
    bool pooled_;
    NodePool<Node> pool_;
};

// Hash map (token -> node) + doubly linked list in serving order.
class HashDllQueue : public QueueBackend {
public:
    HashDllQueue(Policy p, bool pooled) : QueueBackend(p), pooled_(pooled) {}
    ~HashDllQueue() override;
    bool push(const Entry& e) override;
    bool pop(Entry& out) override;
    bool remove(uint64_t seq) override;
    bool find(uint64_t seq, Entry& out) const override;
    long long position(uint64_t seq) const override;
    size_t size() const override { return count_; }
    size_t memoryBytes() const override;
    bool supports(Policy) const override { return true; }
    struct Node { Entry e; Node* prev = nullptr; Node* next = nullptr; };
private:
    Node* newNode();
    void freeNode(Node* n);
    void unlink(Node* n);
    Node* head_ = nullptr;
    Node* tail_ = nullptr;
    size_t count_ = 0;
    bool pooled_;
    HashMap<Node*> index_;
    NodePool<Node> pool_;
};

// Binary min-heap ordered by orderLess + hash map from token to heap slot.
class HeapQueue : public QueueBackend {
public:
    explicit HeapQueue(Policy p) : QueueBackend(p) {}
    ~HeapQueue() override { delete[] heap_; }
    bool push(const Entry& e) override;
    bool pop(Entry& out) override;
    bool remove(uint64_t seq) override;
    bool find(uint64_t seq, Entry& out) const override;
    long long position(uint64_t seq) const override;
    size_t size() const override { return count_; }
    size_t memoryBytes() const override { return sizeof(*this) + cap_ * sizeof(Entry) + slot_.memoryBytes(); }
    bool supports(Policy) const override { return true; }
private:
    void place(size_t i, const Entry& e) { heap_[i] = e; slot_.put(e.seq, i); }
    void siftUp(size_t i);
    void siftDown(size_t i);
    void removeAt(size_t i);
    Entry* heap_ = nullptr;
    size_t count_ = 0;
    size_t cap_ = 0;
    HashMap<size_t> slot_;
};

// Shared code for the two counting-tree backends.  Tree must offer
// add(i, d), prefix(i), findKth(k), total(), memoryBytes().
template <typename Tree>
class CountingTreeQueue : public QueueBackend {
public:
    CountingTreeQueue(Policy p, uint64_t maxTokens);
    ~CountingTreeQueue() override { delete[] slots_; }
    bool push(const Entry& e) override;
    bool pop(Entry& out) override;
    bool remove(uint64_t seq) override;
    bool find(uint64_t seq, Entry& out) const override;
    long long position(uint64_t seq) const override;
    size_t size() const override { return count_; }
    size_t memoryBytes() const override {
        return sizeof(*this) + tree_.memoryBytes() + (maxTokens_ + 1) * sizeof(Entry);
    }
    bool supports(Policy p) const override { return p != Policy::STRICT; }
    uint64_t maxTokens() const { return maxTokens_; }
private:
    uint64_t maxTokens_;
    Tree tree_;
    Entry* slots_;  // slots_[seq].seq == seq when waiting, 0 otherwise -> find is O(1)
    size_t count_ = 0;
};

using FenwickQueue = CountingTreeQueue<Fenwick>;
using SegTreeQueue = CountingTreeQueue<SegTree>;

}  // namespace qe
