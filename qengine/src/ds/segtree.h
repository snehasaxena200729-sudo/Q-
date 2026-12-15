// segtree.h - segment tree of counts over indexes 0..n-1 (recursive range sums).
#pragma once
#include <cstddef>
#include <cstdint>

namespace qe {

class SegTree {
public:
    explicit SegTree(size_t n);
    ~SegTree();
    SegTree(const SegTree&) = delete;
    SegTree& operator=(const SegTree&) = delete;

    void add(size_t i, int32_t delta);
    int64_t rangeSum(size_t l, size_t r) const;  // inclusive, l <= r < n
    int64_t prefix(size_t i) const { return rangeSum(0, i); }
    int64_t total() const { return tree_[1]; }
    size_t findKth(int64_t k) const;             // smallest index with prefix >= k
    size_t size() const { return n_; }
    size_t memoryBytes() const { return sizeof(*this) + 4 * n_ * sizeof(int32_t); }

private:
    void add(size_t node, size_t lo, size_t hi, size_t i, int32_t delta);
    int64_t query(size_t node, size_t lo, size_t hi, size_t l, size_t r) const;

    size_t n_;
    int32_t* tree_;  // node 1 is the root covering [0, n-1]
};

}  // namespace qe
