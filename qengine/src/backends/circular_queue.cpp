#include "backends.h"

namespace qe {

static size_t roundUpPow2(size_t n) {
    size_t p = 1;
    while (p < n) p <<= 1;
    return p;
}

CircularQueue::CircularQueue(Policy p, size_t capacity, bool growable)
    : QueueBackend(p), growable_(growable) {
    size_t cap = roundUpPow2(capacity ? capacity : 1);
    ring_ = new Entry[cap];
    mask_ = cap - 1;
}

void CircularQueue::grow() {
    size_t cap = (mask_ + 1) * 2;
    Entry* bigger = new Entry[cap];
    for (size_t i = 0; i < count_; ++i) bigger[i] = at(i);
    delete[] ring_;
    ring_ = bigger;
    mask_ = cap - 1;
    head_ = 0;
}

bool CircularQueue::push(const Entry& e) {
    if (count_ == mask_ + 1) {
        if (!growable_) {
            ++rejected_;
            return false;
        }
        grow();
    }
    // Insert from the back.  Under FAIR a newcomer can pass at most 256 people.
    size_t i = count_;
    while (i > 0 && less(e, at(i - 1))) {
        at(i) = at(i - 1);
        --i;
    }
    at(i) = e;
    ++count_;
    return true;
}

bool CircularQueue::pop(Entry& out) {
    if (count_ == 0) return false;
    out = at(0);
    head_ = (head_ + 1) & mask_;
    --count_;
    return true;
}

// The ring is sorted by orderLess, and within one priority it is sorted by
// token, so for each priority a probe entry can be found by binary search.
long long CircularQueue::indexOf(uint64_t seq) const {
    int tries = policy_ == Policy::FIFO ? 1 : NUM_PRIORITIES;
    for (int p = 0; p < tries; ++p) {
        Entry probe;
        probe.seq = seq;
        probe.priority = p;
        size_t lo = 0, hi = count_;
        while (lo < hi) {
            size_t mid = lo + (hi - lo) / 2;
            if (less(at(mid), probe)) lo = mid + 1;
            else hi = mid;
        }
        if (lo < count_ && at(lo).seq == seq) return static_cast<long long>(lo);
    }
    return -1;
}

bool CircularQueue::remove(uint64_t seq) {
    long long idx = indexOf(seq);
    if (idx < 0) return false;
    for (size_t i = static_cast<size_t>(idx) + 1; i < count_; ++i) at(i - 1) = at(i);
    --count_;
    return true;
}

bool CircularQueue::find(uint64_t seq, Entry& out) const {
    long long idx = indexOf(seq);
    if (idx < 0) return false;
    out = at(static_cast<size_t>(idx));
    return true;
}

long long CircularQueue::position(uint64_t seq) const {
    long long idx = indexOf(seq);
    return idx < 0 ? -1 : idx + 1;
}

}  // namespace qe
