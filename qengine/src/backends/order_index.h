// order_index.h - the (token, priority) -> integer index mapping used by the tree
// backends.  A smaller index always means "served earlier", so a person's
// position is the number of occupied indexes up to and including their own.
#pragma once
#include <cstdint>
#include "entry.h"

namespace qe {

// FIFO:  index = seq
// FAIR:  index = (seq + 256 - BOOST[p]) * 4 + (3 - p)      (Eq. 2.3)
// STRICT has no fixed-size integer key, so the trees do not support it.
inline uint64_t orderIndex(uint64_t seq, int priority, Policy policy) {
    if (policy == Policy::FIFO) return seq;
    return (seq + static_cast<uint64_t>(MAX_BOOST - BOOST[priority])) * NUM_PRIORITIES +
           static_cast<uint64_t>(MAX_PRIORITY - priority);
}

inline uint64_t seqFromIndex(uint64_t index, Policy policy, int* priorityOut) {
    if (policy == Policy::FIFO) {
        if (priorityOut) *priorityOut = -1;
        return index;
    }
    int p = MAX_PRIORITY - static_cast<int>(index % NUM_PRIORITIES);
    if (priorityOut) *priorityOut = p;
    return index / NUM_PRIORITIES - static_cast<uint64_t>(MAX_BOOST - BOOST[p]);
}

// Number of indexes needed for tokens 1..maxTokens.
inline uint64_t orderIndexSpace(uint64_t maxTokens, Policy policy) {
    return orderIndex(maxTokens, 0, policy) + 1;
}

}  // namespace qe
