// tree_queue.h - implementation of CountingTreeQueue<Tree> (fenwick and segtree).
#pragma once
#include "backends.h"
#include "order_index.h"

namespace qe {

template <typename Tree>
CountingTreeQueue<Tree>::CountingTreeQueue(Policy p, uint64_t maxTokens)
    : QueueBackend(p),
      maxTokens_(maxTokens),
      tree_(static_cast<size_t>(orderIndexSpace(maxTokens, p == Policy::STRICT ? Policy::FAIR : p))),
      slots_(new Entry[maxTokens + 1]) {}

template <typename Tree>
bool CountingTreeQueue<Tree>::push(const Entry& e) {
    if (e.seq == 0 || e.seq > maxTokens_ || e.priority < 0 || e.priority > MAX_PRIORITY) {
        ++rejected_;  // sized once for a known maximum number of tokens
        return false;
    }
    slots_[e.seq] = e;
    tree_.add(static_cast<size_t>(orderIndex(e.seq, e.priority, policy_)), 1);
    ++count_;
    return true;
}

template <typename Tree>
bool CountingTreeQueue<Tree>::pop(Entry& out) {
    if (count_ == 0) return false;
    size_t idx = tree_.findKth(1);  // smallest occupied index
    uint64_t seq = seqFromIndex(idx, policy_, nullptr);
    out = slots_[seq];
    tree_.add(idx, -1);
    slots_[seq].seq = 0;
    --count_;
    return true;
}

template <typename Tree>
bool CountingTreeQueue<Tree>::remove(uint64_t seq) {
    if (seq == 0 || seq > maxTokens_ || slots_[seq].seq != seq) return false;
    tree_.add(static_cast<size_t>(orderIndex(seq, slots_[seq].priority, policy_)), -1);
    slots_[seq].seq = 0;
    --count_;
    return true;
}

template <typename Tree>
bool CountingTreeQueue<Tree>::find(uint64_t seq, Entry& out) const {
    if (seq == 0 || seq > maxTokens_ || slots_[seq].seq != seq) return false;
    out = slots_[seq];
    return true;
}

template <typename Tree>
long long CountingTreeQueue<Tree>::position(uint64_t seq) const {
    if (seq == 0 || seq > maxTokens_ || slots_[seq].seq != seq) return -1;
    // Position = number of occupied indexes up to and including this one: a prefix sum.
    return tree_.prefix(static_cast<size_t>(orderIndex(seq, slots_[seq].priority, policy_)));
}

}  // namespace qe
