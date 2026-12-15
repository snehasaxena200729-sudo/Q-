#include "backends.h"

namespace qe {

bool ArrayQueue::push(const Entry& e) {
    if (count_ == cap_) {
        size_t newCap = cap_ ? cap_ * 2 : 16;
        Entry* bigger = new Entry[newCap];
        for (size_t i = 0; i < count_; ++i) bigger[i] = data_[i];
        delete[] data_;
        data_ = bigger;
        cap_ = newCap;
    }
    // Walk back from the end: under FIFO the new token is always last, so this is O(1).
    size_t i = count_;
    while (i > 0 && less(e, data_[i - 1])) {
        data_[i] = data_[i - 1];
        --i;
    }
    data_[i] = e;
    ++count_;
    return true;
}

bool ArrayQueue::pop(Entry& out) {
    if (count_ == 0) return false;
    out = data_[0];
    for (size_t i = 1; i < count_; ++i) data_[i - 1] = data_[i];
    --count_;
    return true;
}

long long ArrayQueue::indexOf(uint64_t seq) const {
    for (size_t i = 0; i < count_; ++i)
        if (data_[i].seq == seq) return static_cast<long long>(i);
    return -1;
}

bool ArrayQueue::remove(uint64_t seq) {
    long long idx = indexOf(seq);
    if (idx < 0) return false;
    for (size_t i = static_cast<size_t>(idx) + 1; i < count_; ++i) data_[i - 1] = data_[i];
    --count_;
    return true;
}

bool ArrayQueue::find(uint64_t seq, Entry& out) const {
    long long idx = indexOf(seq);
    if (idx < 0) return false;
    out = data_[idx];
    return true;
}

long long ArrayQueue::position(uint64_t seq) const {
    long long idx = indexOf(seq);
    return idx < 0 ? -1 : idx + 1;
}

}  // namespace qe
