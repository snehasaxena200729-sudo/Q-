// test_differential.cpp - runs every backend side by side with the reference
// queue on the same random operations and compares every answer.
//   build/test_differential [--ops N] [--seed S]
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>
#include <vector>
#include "backend.h"

using namespace qe;

static bool sameEntry(const Entry& a, const Entry& b) {
    return a.seq == b.seq && a.userId == b.userId && a.joinTime == b.joinTime && a.priority == b.priority;
}

// Returns 0 on success, else the 1-based number of the first operation that differed.
static long long runOne(const std::string& name, Policy policy, long long ops, uint32_t seed) {
    BackendConfig cfg;
    cfg.policy = policy;
    cfg.capacity = 1 << 16;  // the fixed ring never fills in this test
    cfg.maxTokens = static_cast<uint64_t>(ops) + 16;
    auto ref = makeBackend("reference", cfg);
    auto q = makeBackend(name, cfg);
    std::mt19937_64 rng(seed);
    std::vector<uint64_t> live;  // tokens currently waiting (for picking valid targets)
    uint64_t nextSeq = 1;
    const size_t target = 2000;

    auto fail = [&](long long i, const char* op, const std::string& got, const std::string& want) {
        std::printf("  MISMATCH %s/%s op %lld (%s): got %s, reference %s\n", name.c_str(), policyName(policy), i, op,
                    got.c_str(), want.c_str());
        return i;
    };
    auto pickToken = [&]() -> uint64_t {
        if (live.empty() || rng() % 8 == 0) return 1 + rng() % (nextSeq + 4);  // sometimes an absent token
        return live[rng() % live.size()];
    };
    auto dropLive = [&](uint64_t seq) {
        for (size_t i = 0; i < live.size(); ++i)
            if (live[i] == seq) { live[i] = live.back(); live.pop_back(); return; }
    };

    for (long long i = 1; i <= ops; ++i) {
        int r = static_cast<int>(rng() % 100);
        int joinPct = live.size() < target ? 40 : 25;
        if (r < joinPct) {
            Entry e;
            e.seq = nextSeq++;
            e.userId = rng() % 1000000;
            e.joinTime = i;
            e.priority = rng() % 10 < 7 ? 0 : 1 + static_cast<int>(rng() % 3);
            bool a = q->push(e), b = ref->push(e);
            if (a != b) return fail(i, "join", a ? "true" : "false", b ? "true" : "false");
            live.push_back(e.seq);
        } else if (r < 60) {
            Entry a, b;
            bool ga = q->pop(a), gb = ref->pop(b);
            if (ga != gb || (ga && !sameEntry(a, b)))
                return fail(i, "serve", ga ? std::to_string(a.seq) : "empty", gb ? std::to_string(b.seq) : "empty");
            if (ga) dropLive(a.seq);
        } else if (r < 70) {
            uint64_t t = pickToken();
            bool a = q->remove(t), b = ref->remove(t);
            if (a != b) return fail(i, "cancel", a ? "true" : "false", b ? "true" : "false");
            if (a) dropLive(t);
        } else if (r < 82) {
            uint64_t t = pickToken();
            Entry a, b;
            bool ga = q->find(t, a), gb = ref->find(t, b);
            if (ga != gb || (ga && !sameEntry(a, b))) return fail(i, "find", ga ? "found" : "missing", gb ? "found" : "missing");
        } else {
            uint64_t t = pickToken();
            long long a = q->position(t), b = ref->position(t);
            if (a != b) return fail(i, "position", std::to_string(a), std::to_string(b));
        }
        if (q->size() != ref->size()) return fail(i, "size", std::to_string(q->size()), std::to_string(ref->size()));
    }
    // finally, the whole remaining serving order must match
    Entry a, b;
    long long i = ops;
    while (ref->pop(b)) {
        ++i;
        if (!q->pop(a) || !sameEntry(a, b)) return fail(i, "final drain", std::to_string(a.seq), std::to_string(b.seq));
    }
    if (q->pop(a)) return fail(i + 1, "final drain", std::to_string(a.seq), "empty");
    return 0;
}

int main(int argc, char** argv) {
    long long ops = 200000;
    uint32_t seed = 20261106;
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--ops") && i + 1 < argc) ops = atoll(argv[++i]);
        else if (!strcmp(argv[i], "--seed") && i + 1 < argc) seed = static_cast<uint32_t>(atoll(argv[++i]));
    }
    int runs = 0, failed = 0;
    for (Policy p : {Policy::FIFO, Policy::STRICT, Policy::FAIR}) {
        for (const std::string& n : backendNames()) {
            if (n == "reference") continue;
            if (p == Policy::STRICT && (n == "fenwick" || n == "segtree")) continue;
            long long bad = runOne(n, p, ops, seed);
            ++runs;
            if (bad) ++failed;
            std::printf("%-17s %-6s %lld ops  %s\n", n.c_str(), policyName(p), ops, bad ? "FAIL" : "ok");
        }
    }
    std::printf("\ndifferential test: %d runs, %d failures (seed %u)\n", runs, failed, seed);
    return failed ? 1 : 0;
}
