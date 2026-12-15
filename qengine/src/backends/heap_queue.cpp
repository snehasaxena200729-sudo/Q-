#include "backends.h"

namespace qe {

void HeapQueue::siftUp(size_t i) {
    Entry e = heap_[i];
    while (i > 0) {
        size_t parent = (i - 1) / 2;
        if (!less(e, heap_[parent])) break;
        place(i, heap_[parent]);
        i = parent;
    }
    place(i, e);
}

void HeapQueue::siftDown(size_t i) {
    Entry e = heap_[i];
    while (true) {
        size_t child = 2 * i + 1;
        if (child >= count_) break;
        if (child + 1 < count_ && less(heap_[child + 1], heap_[child])) ++child;  // the one served earlier
        if (!less(heap_[child], e)) break;
        place(i, heap_[child]);
        i = child;
    }
    place(i, e);
}

bool HeapQueue::push(const Entry& e) {
    if (count_ == cap_) {
        size_t newCap = cap_ ? cap_ * 2 : 16;
        Entry* bigger = new Entry[newCap];
        for (size_t i = 0; i < count_; ++i) bigger[i] = heap_[i];
        delete[] heap_;
        heap_ = bigger;
        cap_ = newCap;
    }
    place(count_, e);
    ++count_;
    siftUp(count_ - 1);
    return true;
}

void HeapQueue::removeAt(size_t i) {
    slot_.erase(heap_[i].seq);
    --count_;
    if (i == count_) return;
    place(i, heap_[count_]);
    if (i > 0 && less(heap_[i], heap_[(i - 1) / 2])) siftUp(i);
    else siftDown(i);
}

bool HeapQueue::pop(Entry& out) {
    if (count_ == 0) return false;
    out = heap_[0];
    removeAt(0);
    return true;
}

bool HeapQueue::remove(uint64_t seq) {
    const size_t* i = slot_.get(seq);
    if (!i) return false;
    removeAt(*i);
    return true;
}

bool HeapQueue::find(uint64_t seq, Entry& out) const {
    const size_t* i = slot_.get(seq);
    if (!i) return false;
    out = heap_[*i];
    return true;
}

long long HeapQueue::position(uint64_t seq) const {
    const size_t* i = slot_.get(seq);
    if (!i) return -1;
    const Entry& target = heap_[*i];
    long long ahead = 0;  // a heap is only partly ordered: count everyone served earlier
    for (size_t k = 0; k < count_; ++k)
        if (less(heap_[k], target)) ++ahead;
    return ahead + 1;
}

}  // namespace qe
