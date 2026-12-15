// order.h - the single rule for who is served first.
// Every backend uses orderLess() both to serve and to answer position queries,
// so the position a user is told always matches the real order of service.
#pragma once
#include "entry.h"

namespace qe {

// FAIR key: smaller keys are served first.  key = seq - BOOST[p]   (Eq. 2.1)
inline int64_t fairKey(const Entry& e) {
    return static_cast<int64_t>(e.seq) - BOOST[e.priority];
}

// True if a is served before b under the given policy.
inline bool orderLess(const Entry& a, const Entry& b, Policy policy) {
    switch (policy) {
        case Policy::FIFO:
            return a.seq < b.seq;
        case Policy::STRICT:
            if (a.priority != b.priority) return a.priority > b.priority;
            return a.seq < b.seq;
        case Policy::FAIR: {
            int64_t ka = fairKey(a), kb = fairKey(b);
            if (ka != kb) return ka < kb;
            if (a.priority != b.priority) return a.priority > b.priority;  // ties: higher priority
            return a.seq < b.seq;
        }
    }
    return false;
}

}  // namespace qe
