// entry.h - one waiting person, the scheduling policies and the FAIR head starts.
#pragma once
#include <cstdint>
#include <cstring>

namespace qe {

// How the queue decides who is served next.
//   FIFO   - first come, first served; priority is ignored.
//   STRICT - highest priority first, then by arrival (can starve normal users).
//   FAIR   - a person with priority p is sorted as if they had arrived
//            BOOST[p] people earlier; nobody is overtaken more than 256 times.
enum class Policy { FIFO, STRICT, FAIR };

constexpr int NUM_PRIORITIES = 4;          // 0 = normal ... 3 = most urgent
constexpr int MAX_PRIORITY = NUM_PRIORITIES - 1;
constexpr int64_t BOOST[NUM_PRIORITIES] = {0, 16, 64, 256};
constexpr int64_t MAX_BOOST = 256;

struct Entry {
    uint64_t seq = 0;      // token number: 1, 2, 3, ... in order of arrival
    uint64_t userId = 0;
    int64_t joinTime = 0;  // supplied by the caller; the engine never reads a clock
    int priority = 0;      // 0..3
};

inline const char* policyName(Policy p) {
    switch (p) {
        case Policy::FIFO: return "FIFO";
        case Policy::STRICT: return "STRICT";
        case Policy::FAIR: return "FAIR";
    }
    return "?";
}

inline bool parsePolicy(const char* s, Policy& out) {
    if (!strcmp(s, "FIFO") || !strcmp(s, "fifo")) { out = Policy::FIFO; return true; }
    if (!strcmp(s, "STRICT") || !strcmp(s, "strict")) { out = Policy::STRICT; return true; }
    if (!strcmp(s, "FAIR") || !strcmp(s, "fair")) { out = Policy::FAIR; return true; }
    return false;
}

}  // namespace qe
