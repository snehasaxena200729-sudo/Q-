#include "backends.h"

namespace qe {

bool ReferenceQueue::push(const Entry& e) {
    items_.push_back(e);
    return true;
}

bool ReferenceQueue::pop(Entry& out) {
    if (items_.empty()) return false;
    size_t best = 0;
    for (size_t i = 1; i < items_.size(); ++i)
        if (less(items_[i], items_[best])) best = i;
    out = items_[best];
    items_.erase(items_.begin() + static_cast<long>(best));
    return true;
}

bool ReferenceQueue::remove(uint64_t seq) {
    for (size_t i = 0; i < items_.size(); ++i)
        if (items_[i].seq == seq) {
            items_.erase(items_.begin() + static_cast<long>(i));
            return true;
        }
    return false;
}

bool ReferenceQueue::find(uint64_t seq, Entry& out) const {
    for (const Entry& e : items_)
        if (e.seq == seq) { out = e; return true; }
    return false;
}

long long ReferenceQueue::position(uint64_t seq) const {
    Entry target;
    if (!find(seq, target)) return -1;
    long long ahead = 0;
    for (const Entry& e : items_)
        if (less(e, target)) ++ahead;
    return ahead + 1;
}

}  // namespace qe
