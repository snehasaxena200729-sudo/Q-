#include "segtree.h"

namespace qe {

SegTree::SegTree(size_t n) : n_(n ? n : 1), tree_(new int32_t[4 * (n ? n : 1)]()) {}

SegTree::~SegTree() { delete[] tree_; }

void SegTree::add(size_t i, int32_t delta) { add(1, 0, n_ - 1, i, delta); }

void SegTree::add(size_t node, size_t lo, size_t hi, size_t i, int32_t delta) {
    tree_[node] += delta;
    if (lo == hi) return;
    size_t mid = lo + (hi - lo) / 2;
    if (i <= mid) add(2 * node, lo, mid, i, delta);
    else add(2 * node + 1, mid + 1, hi, i, delta);
}

int64_t SegTree::rangeSum(size_t l, size_t r) const { return query(1, 0, n_ - 1, l, r); }

int64_t SegTree::query(size_t node, size_t lo, size_t hi, size_t l, size_t r) const {
    if (r < lo || hi < l) return 0;            // no overlap
    if (l <= lo && hi <= r) return tree_[node];  // node range fully inside the query
    size_t mid = lo + (hi - lo) / 2;
    return query(2 * node, lo, mid, l, r) + query(2 * node + 1, mid + 1, hi, l, r);
}

size_t SegTree::findKth(int64_t k) const {
    size_t node = 1, lo = 0, hi = n_ - 1;
    while (lo != hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (tree_[2 * node] >= k) {
            node = 2 * node;
            hi = mid;
        } else {
            k -= tree_[2 * node];
            node = 2 * node + 1;
            lo = mid + 1;
        }
    }
    return lo;
}

}  // namespace qe
