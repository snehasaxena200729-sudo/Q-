// fenwick.h - Fenwick (binary indexed) tree of counts over indexes 0..n-1.
#pragma once
#include <cstddef>
#include <cstdint>

namespace qe {

class Fenwick {
public:
    explicit Fenwick(size_t n);
    ~Fenwick();
    Fenwick(const Fenwick&) = delete;
    Fenwick& operator=(const Fenwick&) = delete;

    void add(size_t i, int32_t delta);   // count[i] += delta
    int64_t prefix(size_t i) const;      // count[0] + ... + count[i]
    int64_t total() const { return total_; }
    // Smallest index whose prefix sum is >= k (1 <= k <= total), found by binary lifting.
    size_t findKth(int64_t k) const;
    size_t size() const { return n_; }
    size_t memoryBytes() const { return sizeof(*this) + (n_ + 1) * sizeof(int32_t); }

private:
    size_t n_;
    size_t topBit_;
    int32_t* tree_;  // 1-based
    int64_t total_ = 0;
};

}  // namespace qe
