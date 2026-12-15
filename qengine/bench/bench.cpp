// bench.cpp - six workloads (Table 3.2) on every backend at several queue sizes.
//   build/bench [--quick] [--sizes 1000,10000] [--backends a,b] [--workloads ABCDEF] [--out DIR]
// Writes DIR/bench_<date>.csv, DIR/fairness_<date>.csv, DIR/memory_<date>.csv, DIR/machine_<date>.txt.
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <map>
#include <random>
#include <sstream>
#include <string>
#include <vector>
#include "backend.h"

using namespace qe;
using Clock = std::chrono::steady_clock;

enum Op { JOIN, SERVE, CANCEL, FIND, POSITION, NUM_OPS };
static const char* OP_NAMES[NUM_OPS] = {"join", "serve", "cancel", "find", "position"};

struct Workload {
    char id;
    const char* name;
    std::vector<Policy> policies;
    int weight[NUM_OPS];  // percent
    int priorityPercent;
};

static const std::vector<Workload> WORKLOADS = {
    {'A', "join-heavy", {Policy::FIFO}, {90, 10, 0, 0, 0}, 0},
    {'B', "lookup-heavy", {Policy::FIFO}, {10, 10, 0, 80, 0}, 0},
    {'C', "position-heavy", {Policy::FIFO}, {10, 10, 0, 0, 80}, 0},
    {'D', "cancel-heavy", {Policy::FIFO}, {45, 10, 45, 0, 0}, 0},
    {'E', "mixed realistic", {Policy::FAIR}, {25, 20, 5, 15, 35}, 10},
    {'F', "priority/fairness", {Policy::FAIR, Policy::STRICT}, {50, 50, 0, 0, 0}, 50},
};

struct Settings {
    std::vector<long long> sizes = {1000, 10000, 100000, 1000000};
    long long warmup = 20000, timed = 200000;
    int reps = 3;
    double limitSeconds = 20;
    std::vector<std::string> backends;
    std::string workloads = "ABCDEF";
    std::string out = "results";
    uint32_t seed = 20261106;
};

// Range-add / point-query Fenwick over tokens, used to count overtakes in O(log n).
struct OvertakeCounter {
    std::vector<int64_t> t;
    explicit OvertakeCounter(size_t n) : t(n + 2, 0) {}
    void addPrefix(size_t r, int64_t d) {  // +d on tokens 1..r
        for (size_t x = 1; x < t.size(); x += x & (~x + 1)) t[x] += d;
        for (size_t x = r + 1; x < t.size(); x += x & (~x + 1)) t[x] -= d;
    }
    int64_t at(size_t i) const {
        int64_t s = 0;
        for (size_t x = i; x > 0; x -= x & (~x + 1)) s += t[x];
        return s;
    }
};

struct FairnessResult {
    int64_t maxOvertakes[NUM_PRIORITIES] = {};
    double sumWait[NUM_PRIORITIES] = {};
    int64_t served[NUM_PRIORITIES] = {};
    int64_t maxWait[NUM_PRIORITIES] = {};
};

struct CellResult {
    bool dnf = false;
    double meanNs[NUM_OPS] = {};
    long long count[NUM_OPS] = {};
    uint64_t checksum = 1469598103934665603ull;
    double ms = 0;
    size_t memoryBytes = 0;
    FairnessResult fair;
};

static void mix(uint64_t& h, uint64_t v) { h = (h ^ v) * 1099511628211ull; }

static CellResult runCell(const std::string& backend, const Workload& w, Policy policy, long long n, const Settings& s,
                          bool trackFairness) {
    CellResult r;
    BackendConfig cfg;
    cfg.policy = policy;
    cfg.capacity = static_cast<size_t>(n + s.warmup + s.timed + 16);  // fixed ring big enough for the run
    cfg.maxTokens = static_cast<uint64_t>(n + s.warmup + s.timed + 16);
    std::unique_ptr<QueueBackend> q = makeBackend(backend, cfg);
    std::mt19937_64 rng(s.seed);
    std::vector<uint64_t> live;
    std::vector<uint32_t> livePos(cfg.maxTokens + 1, UINT32_MAX);
    std::unique_ptr<OvertakeCounter> oc;
    std::vector<int64_t> base, joinedAt;
    if (trackFairness) {
        oc.reset(new OvertakeCounter(cfg.maxTokens));
        base.assign(cfg.maxTokens + 1, 0);
        joinedAt.assign(cfg.maxTokens + 1, 0);
    }
    uint64_t nextSeq = 1;
    long long opIndex = 0;
    auto start = Clock::now();
    auto addLive = [&](uint64_t seq) { livePos[seq] = static_cast<uint32_t>(live.size()); live.push_back(seq); };
    auto dropLive = [&](uint64_t seq) {
        uint32_t i = livePos[seq];
        if (i == UINT32_MAX) return;
        live[i] = live.back();
        livePos[live[i]] = i;
        live.pop_back();
        livePos[seq] = UINT32_MAX;
    };
    auto overLimit = [&]() {
        return std::chrono::duration<double>(Clock::now() - start).count() > s.limitSeconds;
    };
    auto makeEntry = [&]() {
        Entry e;
        e.seq = nextSeq++;
        e.userId = e.seq;
        e.joinTime = opIndex;
        e.priority = static_cast<int>(rng() % 100) < w.priorityPercent ? 1 + static_cast<int>(rng() % 3) : 0;
        return e;
    };
    auto onJoined = [&](const Entry& e) {
        addLive(e.seq);
        if (trackFairness) { base[e.seq] = oc->at(e.seq); joinedAt[e.seq] = opIndex; }
    };
    auto onServed = [&](const Entry& e) {
        dropLive(e.seq);
        if (!trackFairness) return;
        int p = e.priority;
        int64_t over = oc->at(e.seq) - base[e.seq];
        r.fair.maxOvertakes[p] = std::max(r.fair.maxOvertakes[p], over);
        int64_t wait = static_cast<int64_t>(opIndex) - joinedAt[e.seq];
        r.fair.sumWait[p] += static_cast<double>(wait);
        r.fair.maxWait[p] = std::max(r.fair.maxWait[p], wait);
        ++r.fair.served[p];
        if (e.seq > 1) oc->addPrefix(e.seq - 1, 1);  // everyone still waiting who arrived earlier was overtaken
    };

    // 1. fill the queue to n people
    for (long long i = 0; i < n; ++i) {
        Entry e = makeEntry();
        if (q->push(e)) onJoined(e);
        if ((i & 1023) == 0 && overLimit()) { r.dnf = true; return r; }
    }
    if (w.id == 'C') r.memoryBytes = q->memoryBytes();

    // 2. warm-up, then timed operations
    double totalNs[NUM_OPS] = {};
    int cumulative[NUM_OPS];
    for (int k = 0, c = 0; k < NUM_OPS; ++k) cumulative[k] = (c += w.weight[k]);
    for (long long i = 0; i < s.warmup + s.timed; ++i, ++opIndex) {
        bool timed = i >= s.warmup;
        int roll = static_cast<int>(rng() % 100), op = 0;
        while (roll >= cumulative[op]) ++op;
        uint64_t target = live.empty() ? 1 : live[rng() % live.size()];
        Entry e;
        Clock::time_point t0, t1;
        switch (op) {
            case JOIN: {
                e = makeEntry();
                t0 = Clock::now();
                bool ok = q->push(e);
                t1 = Clock::now();
                if (ok) onJoined(e);
                break;
            }
            case SERVE: {
                t0 = Clock::now();
                bool ok = q->pop(e);
                t1 = Clock::now();
                if (ok) { mix(r.checksum, e.seq); onServed(e); }
                break;
            }
            case CANCEL: {
                t0 = Clock::now();
                bool ok = q->remove(target);
                t1 = Clock::now();
                if (ok) dropLive(target);
                mix(r.checksum, ok);
                break;
            }
            case FIND: {
                t0 = Clock::now();
                bool ok = q->find(target, e);
                t1 = Clock::now();
                mix(r.checksum, ok ? e.userId : 0);
                break;
            }
            default: {
                t0 = Clock::now();
                long long pos = q->position(target);
                t1 = Clock::now();
                mix(r.checksum, static_cast<uint64_t>(pos));
                break;
            }
        }
        if (timed) {
            totalNs[op] += static_cast<double>(std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0).count());
            ++r.count[op];
        }
        if ((i & 255) == 0 && overLimit()) { r.dnf = true; return r; }
    }
    for (int k = 0; k < NUM_OPS; ++k) r.meanNs[k] = r.count[k] ? totalNs[k] / r.count[k] : 0;
    if (trackFairness)  // people still waiting (starving under STRICT) count too
        for (uint64_t seq : live) {
            Entry e;
            q->find(seq, e);
            r.fair.maxOvertakes[e.priority] = std::max(r.fair.maxOvertakes[e.priority], oc->at(seq) - base[seq]);
            r.fair.maxWait[e.priority] = std::max<int64_t>(r.fair.maxWait[e.priority], opIndex - joinedAt[seq]);
        }
    r.ms = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    return r;
}

static std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> out;
    std::stringstream in(s);
    std::string item;
    while (std::getline(in, item, sep))
        if (!item.empty()) out.push_back(item);
    return out;
}

static std::string shell(const char* cmd) {
    std::string out;
    if (FILE* p = popen(cmd, "r")) {
        char buf[256];
        while (fgets(buf, sizeof buf, p)) out += buf;
        pclose(p);
    }
    while (!out.empty() && (out.back() == '\n' || out.back() == '\r')) out.pop_back();
    return out;
}

int main(int argc, char** argv) {
    Settings s;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&]() { return i + 1 < argc ? std::string(argv[++i]) : std::string(); };
        if (a == "--quick") {
            s.sizes = {1000, 10000, 100000};
            s.warmup = 5000;
            s.timed = 50000;
            s.reps = 1;
            s.limitSeconds = 5;
        } else if (a == "--sizes") {
            s.sizes.clear();
            for (auto& x : split(next(), ',')) s.sizes.push_back(atoll(x.c_str()));
        } else if (a == "--backends") s.backends = split(next(), ',');
        else if (a == "--workloads") s.workloads = next();
        else if (a == "--reps") s.reps = atoi(next().c_str());
        else if (a == "--ops") s.timed = atoll(next().c_str());
        else if (a == "--limit") s.limitSeconds = atof(next().c_str());
        else if (a == "--out") s.out = next();
        else { std::fprintf(stderr, "unknown option %s\n", a.c_str()); return 2; }
    }
    if (s.backends.empty())
        for (auto& n : backendNames())
            if (n != "reference") s.backends.push_back(n);

    char stamp[32];
    std::time_t now = std::time(nullptr);
    std::strftime(stamp, sizeof stamp, "%Y-%m-%d_%H%M", std::localtime(&now));
    std::string base = s.out + "/";
    FILE* csv = std::fopen((base + "bench_" + stamp + ".csv").c_str(), "w");
    FILE* fair = std::fopen((base + "fairness_" + stamp + ".csv").c_str(), "w");
    FILE* mem = std::fopen((base + "memory_" + stamp + ".csv").c_str(), "w");
    FILE* machine = std::fopen((base + "machine_" + stamp + ".txt").c_str(), "w");
    if (!csv || !fair || !mem || !machine) { std::fprintf(stderr, "cannot write to %s\n", s.out.c_str()); return 1; }
    std::fprintf(csv, "workload,policy,backend,n,op,mean_ns,count,status,checksum,cell_ms\n");
    std::fprintf(fair, "policy,backend,n,priority,max_overtakes,mean_wait_ops,max_wait_ops,served\n");
    std::fprintf(mem, "backend,n,bytes,bytes_per_person\n");
    std::fprintf(machine, "date: %s\nhost: %s\ncpu: %s\ncores: %s\ncompiler: %s\nflags: -O2\nseed: %u\nreps: %d\nwarmup: %lld\ntimed: %lld\nlimit_s: %.0f\n",
                 stamp, shell("uname -srm").c_str(),
                 shell("(sysctl -n machdep.cpu.brand_string 2>/dev/null || grep -m1 'model name' /proc/cpuinfo | cut -d: -f2) | sed 's/^ *//'").c_str(),
                 shell("getconf _NPROCESSORS_ONLN").c_str(),
#ifdef __clang__
                 "clang " __clang_version__,
#else
                 "gcc " __VERSION__,
#endif
                 s.seed, s.reps, s.warmup, s.timed, s.limitSeconds);
    std::fclose(machine);

    for (const Workload& w : WORKLOADS) {
        if (s.workloads.find(w.id) == std::string::npos) continue;
        for (Policy p : w.policies)
            for (const std::string& b : s.backends) {
                if (p == Policy::STRICT && (b == "fenwick" || b == "segtree")) continue;
                bool skip = false;
                for (long long n : s.sizes) {
                    if (skip) {
                        std::fprintf(csv, "%c,%s,%s,%lld,*,,,SKIPPED,,\n", w.id, policyName(p), b.c_str(), n);
                        continue;
                    }
                    std::vector<CellResult> reps;
                    for (int k = 0; k < s.reps; ++k) {
                        reps.push_back(runCell(b, w, p, n, s, w.id == 'F' && k == 0));
                        if (reps.back().dnf) break;
                    }
                    if (reps.back().dnf) {
                        std::fprintf(csv, "%c,%s,%s,%lld,*,,,DNF,,\n", w.id, policyName(p), b.c_str(), n);
                        std::printf("%c %-6s %-17s N=%-8lld DNF\n", w.id, policyName(p), b.c_str(), n);
                        skip = true;  // larger sizes of the same backend are skipped, never estimated
                        continue;
                    }
                    for (int op = 0; op < NUM_OPS; ++op) {
                        if (!reps[0].count[op]) continue;
                        std::vector<double> m;
                        for (auto& r : reps) m.push_back(r.meanNs[op]);
                        std::sort(m.begin(), m.end());
                        std::fprintf(csv, "%c,%s,%s,%lld,%s,%.1f,%lld,ok,%016llx,%.0f\n", w.id, policyName(p), b.c_str(), n,
                                     OP_NAMES[op], m[m.size() / 2], reps[0].count[op], (unsigned long long)reps[0].checksum,
                                     reps[0].ms);
                    }
                    std::printf("%c %-6s %-17s N=%-8lld %.0f ms\n", w.id, policyName(p), b.c_str(), n, reps[0].ms);
                    std::fflush(stdout);
                    if (w.id == 'C') std::fprintf(mem, "%s,%lld,%zu,%.1f\n", b.c_str(), n, reps[0].memoryBytes, double(reps[0].memoryBytes) / n);
                    if (w.id == 'F')
                        for (int pr = 0; pr < NUM_PRIORITIES; ++pr) {
                            const FairnessResult& f = reps[0].fair;
                            std::fprintf(fair, "%s,%s,%lld,%d,%lld,%.1f,%lld,%lld\n", policyName(p), b.c_str(), n, pr,
                                         (long long)f.maxOvertakes[pr], f.served[pr] ? f.sumWait[pr] / f.served[pr] : 0.0,
                                         (long long)f.maxWait[pr], (long long)f.served[pr]);
                        }
                    std::fflush(csv);
                }
            }
    }
    std::fclose(csv);
    std::fclose(fair);
    std::fclose(mem);
    std::printf("results written to %s (stamp %s)\n", s.out.c_str(), stamp);
    return 0;
}
