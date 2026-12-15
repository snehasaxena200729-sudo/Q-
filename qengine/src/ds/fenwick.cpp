#include "fenwick.h"

namespace qe {

Fenwick::Fenwick(size_t n) : n_(n), topBit_(1), tree_(new int32_t[n + 1]()) {
    while (topBit_ * 2 <= n_) topBit_ *= 2;
}

Fenwick::~Fenwick() { delete[] tree_; }

void Fenwick::add(size_t i, int32_t delta) {
    total_ += delta;
    for (size_t x = i + 1; x <= n_; x += x & (~x + 1)) tree_[x] += delta;  // 0-based -> 1-based
}

int64_t Fenwick::prefix(size_t i) const {
    int64_t s = 0;
    for (size_t x = i + 1; x > 0; x -= x & (~x + 1)) s += tree_[x];  // remove the lowest set bit
    return s;
}

size_t Fenwick::findKth(int64_t k) const {
    size_t pos = 0;
    for (size_t step = topBit_; step > 0; step >>= 1) {
        size_t next = pos + step;
        if (next <= n_ && tree_[next] < k) {
            pos = next;
            k -= tree_[next];
        }
    }
    return pos;  // 1-based pos+1 is the answer, i.e. 0-based pos
}

}  // namespace qe
