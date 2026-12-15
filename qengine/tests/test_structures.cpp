// test_structures.cpp - the 17 unit tests.  Every check is counted.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <random>
#include <set>
#include <string>
#include <vector>
#include "engine.h"
#include "fenwick.h"
#include "hashmap.h"
#include "node_pool.h"
#include "segtree.h"

using namespace qe;

static long long checks = 0, failures = 0;
static std::string currentTest;

#define CHECK(cond)                                                                                     \
    do {                                                                                                \
        ++checks;                                                                                       \
        if (!(cond)) {                                                                                  \
            ++failures;                                                                                 \
            if (failures <= 20) std::printf("  FAIL %s:%d in %s: %s\n", __FILE__, __LINE__, currentTest.c_str(), #cond); \
        }                                                                                               \
    } while (0)

static const uint32_t SEED = 20261106;
static const Policy ALL_POLICIES[] = {Policy::FIFO, Policy::STRICT, Policy::FAIR};

static Entry E(uint64_t seq, int prio = 0, uint64_t user = 0) {
    Entry e;
    e.seq = seq;
    e.priority = prio;
    e.userId = user ? user : seq;
    return e;
}

static std::vector<std::string> namesFor(Policy p) {
    std::vector<std::string> out;
    for (const std::string& n : backendNames())
        if (!(p == Policy::STRICT && (n == "fenwick" || n == "segtree"))) out.push_back(n);
    return out;
}

static std::unique_ptr<QueueBackend> make(const std::string& name, Policy p, size_t capacity = 1 << 12, uint64_t maxTokens = 1 << 16) {
    BackendConfig cfg;
    cfg.policy = p;
    cfg.capacity = capacity;
    cfg.maxTokens = maxTokens;
    return makeBackend(name, cfg);
}

static std::vector<uint64_t> drain(QueueBackend& q) {
    std::vector<uint64_t> out;
    Entry e;
    while (q.pop(e)) out.push_back(e.seq);
    return out;
}

// 1
static void testOrderLess() {
    CHECK(orderLess(E(1), E(2), Policy::FIFO));
    CHECK(!orderLess(E(2), E(1), Policy::FIFO));
    CHECK(!orderLess(E(1), E(1), Policy::FIFO));
    CHECK(orderLess(E(1), E(2, 3), Policy::FIFO));      // FIFO ignores priority
    CHECK(orderLess(E(9, 1), E(2, 0), Policy::STRICT));  // higher priority first
    CHECK(orderLess(E(2, 1), E(9, 1), Policy::STRICT));  // then arrival
    CHECK(!orderLess(E(2, 0), E(9, 1), Policy::STRICT));
    // FAIR: key = seq - BOOST[p]
    CHECK(orderLess(E(17, 1), E(2, 0), Policy::FAIR));    // key 1 < 2
    CHECK(!orderLess(E(19, 1), E(2, 0), Policy::FAIR));   // key 3 > 2
    CHECK(orderLess(E(18, 1), E(2, 0), Policy::FAIR));    // tie on key 2: higher priority first
    CHECK(!orderLess(E(2, 0), E(18, 1), Policy::FAIR));
    CHECK(orderLess(E(300, 3), E(45, 0), Policy::FAIR));  // 44 < 45
    CHECK(!orderLess(E(302, 3), E(45, 0), Policy::FAIR)); // 46 > 45
    for (Policy p : ALL_POLICIES)  // strict weak ordering: irreflexive and asymmetric on samples
        for (int a = 1; a < 40; ++a)
            for (int pa = 0; pa < 4; ++pa)
                for (int b = 1; b < 40; ++b)
                    for (int pb = 0; pb < 4; ++pb) {
                        bool ab = orderLess(E(a, pa), E(b, pb), p), ba = orderLess(E(b, pb), E(a, pa), p);
                        CHECK(!(ab && ba));
                        if (a != b) CHECK(ab || ba);  // distinct tokens are always ordered
                    }
}

// 2
static void testHashMapVsBruteForce() {
    std::mt19937_64 rng(SEED);
    HashMap<uint64_t> h;
    std::map<uint64_t, uint64_t> ref;
    for (int i = 0; i < 100000; ++i) {
        uint64_t k = rng() % 5000;
        int op = static_cast<int>(rng() % 3);
        if (op == 0) {
            uint64_t v = rng();
            h.put(k, v);
            ref[k] = v;
        } else if (op == 1) {
            bool a = h.erase(k), b = ref.erase(k) > 0;
            CHECK(a == b);
        } else {
            const uint64_t* v = h.get(k);
            auto it = ref.find(k);
            CHECK((v != nullptr) == (it != ref.end()));
            if (v && it != ref.end()) CHECK(*v == it->second);
        }
        if (i % 1000 == 0) CHECK(h.size() == ref.size());
    }
    size_t seen = 0;
    h.forEach([&](uint64_t k, uint64_t v) { ++seen; CHECK(ref.count(k) && ref[k] == v); });
    CHECK(seen == ref.size());
}

// 3
static void testFenwickVsBruteForce() {
    std::mt19937_64 rng(SEED + 1);
    const size_t n = 2000;
    Fenwick f(n);
    std::vector<int> ref(n, 0);
    for (int i = 0; i < 100000; ++i) {
        size_t idx = rng() % n;
        if (rng() % 2 && ref[idx] == 0) { f.add(idx, 1); ref[idx] = 1; }
        else if (ref[idx] == 1) { f.add(idx, -1); ref[idx] = 0; }
        size_t q = rng() % n;
        long long s = 0;
        for (size_t j = 0; j <= q; ++j) s += ref[j];
        CHECK(f.prefix(q) == s);
        if (f.total() > 0) {
            long long k = 1 + static_cast<long long>(rng() % f.total());
            long long c = 0;
            size_t want = 0;
            for (size_t j = 0; j < n; ++j) { c += ref[j]; if (c >= k) { want = j; break; } }
            CHECK(f.findKth(k) == want);
        }
    }
}

// 4
static void testSegTreeVsBruteForce() {
    std::mt19937_64 rng(SEED + 2);
    const size_t n = 1999;
    SegTree t(n);
    std::vector<int> ref(n, 0);
    for (int i = 0; i < 100000; ++i) {
        size_t idx = rng() % n;
        if (rng() % 2 && ref[idx] == 0) { t.add(idx, 1); ref[idx] = 1; }
        else if (ref[idx] == 1) { t.add(idx, -1); ref[idx] = 0; }
        size_t l = rng() % n, r = rng() % n;
        if (l > r) std::swap(l, r);
        long long s = 0;
        for (size_t j = l; j <= r; ++j) s += ref[j];
        CHECK(t.rangeSum(l, r) == s);
        if (t.total() > 0) {
            long long k = 1 + static_cast<long long>(rng() % t.total());
            long long c = 0;
            size_t want = 0;
            for (size_t j = 0; j < n; ++j) { c += ref[j]; if (c >= k) { want = j; break; } }
            CHECK(t.findKth(k) == want);
        }
    }
}

// 5
static void testNodePool() {
    struct N { uint64_t a = 7; N* next = nullptr; };
    NodePool<N> pool(4);
    std::vector<N*> got;
    for (int i = 0; i < 4; ++i) got.push_back(pool.alloc());
    CHECK(pool.blocks() == 1);
    CHECK(pool.capacity() == 4);
    CHECK(got[0]->a == 7);
    N* fifth = pool.alloc();  // runs out: grows
    CHECK(pool.blocks() == 2);
    CHECK(pool.capacity() == 12);
    N* freed = got[2];
    pool.free(freed);
    CHECK(pool.live() == 4);
    N* again = pool.alloc();
    CHECK(again == freed);  // reused before new memory
    CHECK(pool.capacity() == 12);
    std::set<N*> distinct(got.begin(), got.end());
    distinct.insert(fifth);
    CHECK(distinct.size() == 5);
    for (int i = 0; i < 1000; ++i) pool.alloc();
    CHECK(pool.live() == 1005);
    CHECK(pool.capacity() >= 1005);
}

// 6
static void testEmptyAndOneElement() {
    for (Policy p : ALL_POLICIES)
        for (const std::string& n : namesFor(p)) {
            auto q = make(n, p);
            CHECK(q != nullptr);
            Entry e;
            CHECK(q->size() == 0);
            CHECK(!q->pop(e));
            CHECK(!q->remove(1));
            CHECK(!q->find(1, e));
            CHECK(q->position(1) == -1);
            CHECK(q->push(E(1, 2)));
            CHECK(q->size() == 1);
            CHECK(q->position(1) == 1);
            CHECK(q->find(1, e) && e.seq == 1 && e.priority == 2);
            CHECK(q->pop(e) && e.seq == 1);
            CHECK(q->size() == 0);
            CHECK(q->position(1) == -1);
            CHECK(q->push(E(2)));
            CHECK(q->remove(2));
            CHECK(!q->remove(2));
            CHECK(q->size() == 0);
            CHECK(q->memoryBytes() > 0);
        }
}

// 7: queue A B C D E, cancel C
static void testCancelExample() {
    for (Policy p : ALL_POLICIES)
        for (const std::string& n : namesFor(p)) {
            auto q = make(n, p);
            for (uint64_t s = 1; s <= 5; ++s) q->push(E(s));
            CHECK(q->position(4) == 4);
            CHECK(q->remove(3));
            CHECK(q->position(1) == 1);
            CHECK(q->position(2) == 2);
            CHECK(q->position(3) == -1);
            CHECK(q->position(4) == 3);
            CHECK(q->position(5) == 4);
            CHECK(q->size() == 4);
            CHECK((drain(*q) == std::vector<uint64_t>{1, 2, 4, 5}));
        }
}

// 8
static void testCancelHeadMiddleTail() {
    for (Policy p : ALL_POLICIES)
        for (const std::string& n : namesFor(p)) {
            auto q = make(n, p);
            for (uint64_t s = 1; s <= 9; ++s) q->push(E(s));
            CHECK(q->remove(1));  // head
            CHECK(q->position(2) == 1);
            CHECK(q->remove(9));  // tail
            CHECK(q->remove(5));  // middle
            CHECK(q->size() == 6);
            q->push(E(10));       // the tail must still work after removing the old tail
            CHECK(q->position(10) == 7);
            CHECK((drain(*q) == std::vector<uint64_t>{2, 3, 4, 6, 7, 8, 10}));
        }
}

// 9
static void testPriorityOrder() {
    // tokens 1..6 with priorities; expected serving order under each policy
    const int prio[] = {0, 0, 1, 0, 3, 2};
    for (Policy p : ALL_POLICIES) {
        std::vector<Entry> all;
        for (int i = 0; i < 6; ++i) all.push_back(E(i + 1, prio[i]));
        std::vector<Entry> sorted = all;
        std::sort(sorted.begin(), sorted.end(), [&](const Entry& a, const Entry& b) { return orderLess(a, b, p); });
        std::vector<uint64_t> want;
        for (auto& e : sorted) want.push_back(e.seq);
        if (p == Policy::FIFO) CHECK((want == std::vector<uint64_t>{1, 2, 3, 4, 5, 6}));
        if (p == Policy::STRICT) CHECK((want == std::vector<uint64_t>{5, 6, 3, 1, 2, 4}));
        if (p == Policy::FAIR) CHECK((want == std::vector<uint64_t>{5, 6, 3, 1, 2, 4}));  // keys: -251,-58,-13,1,2,4
        for (const std::string& n : namesFor(p)) {
            auto q = make(n, p);
            for (auto& e : all) q->push(e);
            for (size_t i = 0; i < want.size(); ++i) CHECK(q->position(want[i]) == (long long)i + 1);
            CHECK(drain(*q) == want);
        }
    }
    // FAIR: a priority-1 user can only pass the last 16 people
    for (const std::string& n : namesFor(Policy::FAIR)) {
        auto q = make(n, Policy::FAIR);
        for (uint64_t s = 1; s <= 40; ++s) q->push(E(s));
        q->push(E(41, 1));  // key 25 ties with token 25; the higher priority goes first
        CHECK(q->position(41) == 25);
        CHECK(q->position(25) == 26);
        CHECK(q->position(24) == 24);
    }
}

// 10
static void testCircularFixedAndGrowing() {
    for (Policy p : ALL_POLICIES) {
        auto fixed = make("circular", p, 8);
        auto grow = make("circular_grow", p, 8);
        for (uint64_t s = 1; s <= 8; ++s) {
            CHECK(fixed->push(E(s, static_cast<int>(s % 4))));
            CHECK(grow->push(E(s, static_cast<int>(s % 4))));
        }
        CHECK(!fixed->push(E(9)));  // full
        CHECK(fixed->rejectedJoins() == 1);
        CHECK(fixed->size() == 8);
        CHECK(grow->push(E(9)));
        CHECK(grow->size() == 9);
        CHECK(grow->rejectedJoins() == 0);
        // wrap the fixed ring around many times
        Entry e;
        uint64_t next = 10;
        for (int round = 0; round < 100; ++round) {
            CHECK(fixed->pop(e));
            CHECK(fixed->push(E(next++)));
        }
        CHECK(fixed->size() == 8);
        for (uint64_t s = 10; s < 200; ++s) grow->push(E(s, static_cast<int>(s % 4)));
        CHECK(grow->size() == 199);
        auto ref = make("reference", p);
        for (uint64_t s = 1; s < 200; ++s) ref->push(E(s, static_cast<int>(s % 4)));
        ref->remove(9);
        ref->push(E(9));  // the growing ring got token 9 with priority 0
        CHECK(drain(*grow) == drain(*ref));
    }
}

// 11
static void testTreesAreFixedSize() {
    for (const char* n : {"fenwick", "segtree"}) {
        for (Policy p : {Policy::FIFO, Policy::FAIR}) {
            auto q = make(n, p, 16, 100);
            CHECK(q->push(E(100, 3)));
            CHECK(!q->push(E(101)));
            CHECK(!q->push(E(0)));
            CHECK(q->rejectedJoins() == 2);
            CHECK(q->size() == 1);
            CHECK(q->position(100) == 1);
            CHECK(q->position(101) == -1);
            CHECK(!q->remove(5000));
        }
        BackendConfig cfg;
        cfg.policy = Policy::STRICT;
        std::string err;
        CHECK(makeBackend(n, cfg, &err) == nullptr);
        CHECK(!err.empty());
        CHECK(make(n, Policy::FIFO)->supports(Policy::FIFO));
        CHECK(!make(n, Policy::FIFO)->supports(Policy::STRICT));
    }
    CHECK(makeBackend("no_such_backend", BackendConfig()) == nullptr);
}

// Runs a join/serve mix and returns, per priority, the most times a person was overtaken.
// Overtaken = served after someone who arrived later.
static std::vector<long long> maxOvertakes(QueueBackend& q, uint32_t seed, int ops, int priorityPercent) {
    std::mt19937 rng(seed);
    std::map<uint64_t, int> waiting;     // seq -> priority
    std::map<uint64_t, long long> over;  // seq -> times overtaken so far
    std::vector<long long> worst(NUM_PRIORITIES, 0);
    uint64_t next = 1;
    for (int i = 0; i < ops; ++i) {
        bool join = waiting.size() < 5 || (rng() % 100) < 50;
        if (join) {
            int p = (int)(rng() % 100) < priorityPercent ? 1 + (int)(rng() % 3) : 0;
            q.push(E(next, p));
            waiting[next] = p;
            over[next] = 0;
            ++next;
        } else {
            Entry e;
            q.pop(e);
            for (auto it = waiting.begin(); it != waiting.end() && it->first < e.seq; ++it) {
                long long c = ++over[it->first];
                worst[it->second] = std::max(worst[it->second], c);
            }
            waiting.erase(e.seq);
            over.erase(e.seq);
        }
    }
    return worst;
}

// 12
static void testFairnessBound() {
    for (const char* n : {"reference", "hash_dll", "heap", "fenwick", "segtree", "circular_grow"}) {
        auto q = make(n, Policy::FAIR, 1 << 12, 1 << 16);
        std::vector<long long> worst = maxOvertakes(*q, SEED, 20000, 50);
        for (int p = 0; p < NUM_PRIORITIES; ++p) CHECK(worst[p] <= MAX_BOOST - BOOST[p]);
        CHECK(worst[3] == 0);  // a priority-3 user is never overtaken
    }
    // adversarial: one normal user, then a long run of priority-3 arrivals
    auto q = make("fenwick", Policy::FAIR);
    q->push(E(1, 0));
    for (uint64_t s = 2; s <= 1000; ++s) q->push(E(s, 3));
    CHECK(q->position(1) == 257);  // tokens 2..257 have key <= 1
}

// 13
static void testStrictStarves() {
    auto q = make("heap", Policy::STRICT);
    q->push(E(1, 0));  // one normal user
    uint64_t next = 2;
    Entry e;
    for (int i = 0; i < 5000; ++i) {  // priority users keep arriving as fast as they are served
        q->push(E(next++, 1));
        CHECK(q->pop(e));
        CHECK(e.seq != 1);
    }
    CHECK(q->position(1) == 1 + 0);  // still waiting, never served
    CHECK(q->size() == 1);
    // the same arrivals under FAIR serve the normal user within 16 overtakes
    auto f = make("heap", Policy::FAIR);
    f->push(E(1, 0));
    next = 2;
    int servedAt = -1;
    for (int i = 0; i < 5000 && servedAt < 0; ++i) {
        f->push(E(next++, 1));
        f->pop(e);
        if (e.seq == 1) servedAt = i;
    }
    CHECK(servedAt >= 0 && servedAt <= 16);
}

static EngineConfig engineCfg(const std::string& backend, Policy p, int64_t defaultService = 60) {
    EngineConfig c;
    c.backend = backend;
    c.backendConfig.policy = p;
    c.backendConfig.maxTokens = 1 << 14;
    c.defaultServiceTime = defaultService;
    return c;
}

// 14
static void testEngineJourney() {
    for (const char* n : {"fenwick", "segtree", "hash_dll", "array", "heap"}) {
        QueueEngine q(engineCfg(n, Policy::FAIR));
        JoinResult a = q.join(100, 0, 0), b = q.join(200, 0, 10), c = q.join(300, 0, 20);
        CHECK(a.ok && b.ok && c.ok);
        CHECK(a.token == 1 && b.token == 2 && c.token == 3);
        CHECK(c.position == 3);
        JoinResult dup = q.join(200, 0, 30);
        CHECK(!dup.ok);
        CHECK(dup.token == 2);
        CHECK(q.status(2) == TokenStatus::Waiting);
        CHECK(q.cancel(2, 40));
        CHECK(!q.cancel(2, 41));
        CHECK(q.status(2) == TokenStatus::Cancelled);
        CHECK(q.position(3) == 2);
        CHECK(q.join(200, 0, 50).ok);  // may join again after cancelling
        Entry e;
        CHECK(q.serve(60, &e) && e.seq == 1 && e.userId == 100);
        CHECK(q.status(1) == TokenStatus::Served);
        CHECK(q.status(99) == TokenStatus::Unknown);
        CHECK(!q.isWaiting(100));
        CHECK(q.isWaiting(300));
        EngineStats s = q.stats();
        CHECK(s.joined == 4 && s.served == 1 && s.cancelled == 1 && s.refused == 1);
        CHECK(s.longestWait == 60);
        CHECK(s.peakSize == 3);
        CHECK(s.waiting == 2);
        CHECK(s.abandonmentRate == 0.5);
        std::vector<Entry> order = q.waitingInOrder();
        CHECK(order.size() == 2 && order[0].seq == 3 && order[1].seq == 4);
        CHECK(!q.join(1, 7, 0).ok);  // bad priority
    }
    bool threw = false;
    try { QueueEngine bad(engineCfg("fenwick", Policy::STRICT)); } catch (const std::exception&) { threw = true; }
    CHECK(threw);
}

// 15
static void testEngineServiceTime() {
    QueueEngine q(engineCfg("fenwick", Policy::FAIR, 300));
    for (uint64_t u = 1; u <= 30; ++u) q.join(u, 0, 0);
    CHECK(q.averageServiceTime() == 300);
    int64_t t = 0;
    for (int i = 0; i < 8; ++i) { t += 100; q.serve(t); }  // 7 gaps of 100: still the default
    CHECK(q.averageServiceTime() == 300);
    t += 100;
    q.serve(t);  // 8 gaps of 100
    CHECK(q.averageServiceTime() == 100);
    for (int i = 0; i < 8; ++i) { t += 40; q.serve(t); }  // only the last eight count
    CHECK(q.averageServiceTime() == 40);
    uint64_t token = q.tokenOfUser(30);
    long long pos = q.position(token);
    CHECK(pos == 13);
    CHECK(q.eta(token) == pos * 40.0);
    CHECK(q.worstCaseEta(token) == (pos + 256) * 40.0);  // Eq. 2.5
    JoinResult vip = q.join(99, 3, t);
    CHECK(q.worstCaseEta(vip.token) == q.position(vip.token) * 40.0);
    CHECK(q.etaForNewArrival() == (q.size() + 1) * 40.0);
    QueueEngine s(engineCfg("heap", Policy::STRICT));
    s.join(1, 0, 0);
    CHECK(s.worstCaseEta(1) == -1);  // no bound under STRICT
}

// 16
static void testEngineWatch() {
    QueueEngine q(engineCfg("fenwick", Policy::FAIR));
    for (uint64_t u = 1; u <= 4; ++u) q.join(u, 0, 0);
    q.watch(3);
    CHECK(q.drainUpdates().empty());
    q.serve(10);
    std::vector<PositionUpdate> u = q.drainUpdates();
    CHECK(u.size() == 1 && u[0].token == 3 && u[0].from == 3 && u[0].to == 2);
    q.join(50, 3, 20);  // a priority-3 arrival goes ahead
    u = q.drainUpdates();
    CHECK(u.size() == 1 && u[0].from == 2 && u[0].to == 3);
    q.join(51, 0, 20);  // joins behind: no change
    CHECK(q.drainUpdates().empty());
    q.cancel(4, 30);  // behind token 3: no change
    CHECK(q.drainUpdates().empty());
    q.cancel(3, 40);
    u = q.drainUpdates();
    CHECK(u.size() == 1 && u[0].to == -1 && u[0].status == TokenStatus::Cancelled);
    q.unwatch(3);
    q.serve(50);
    CHECK(q.drainUpdates().empty());
}

// 17
static void testQueueManagerRecommend() {
    QueueManager m;
    m.add(engineCfg("fenwick", Policy::FAIR));
    EngineConfig b = engineCfg("hash_dll", Policy::FIFO);
    b.name = "b";
    m.add(b);
    QueueEngine& a = m.at(0);
    CHECK(m.count() == 2);
    CHECK(m.get("b") != nullptr && m.get("nope") == nullptr);
    for (uint64_t u = 1; u <= 5; ++u) a.join(u, 0, 0);
    m.get("b")->join(100, 0, 0);
    CHECK(m.recommend() == m.get("b"));
    for (uint64_t u = 101; u <= 110; ++u) m.get("b")->join(u, 0, 0);
    CHECK(m.recommend() == &a);
    // a slower counter with fewer people can still be the worse choice
    QueueManager m2;
    EngineConfig slow = engineCfg("fenwick", Policy::FAIR, 600), fast = engineCfg("fenwick", Policy::FAIR, 60);
    slow.name = "slow";
    fast.name = "fast";
    m2.add(slow).join(1, 0, 0);
    m2.add(fast);
    for (uint64_t u = 1; u <= 4; ++u) m2.get("fast")->join(u, 0, 0);
    CHECK(m2.recommend()->name() == "fast");  // 5 x 60 < 2 x 600
    CHECK(QueueManager().recommend() == nullptr);
}

int main() {
    struct T { const char* name; void (*fn)(); };
    const T tests[] = {
        {"testOrderLess", testOrderLess},
        {"testHashMapVsBruteForce", testHashMapVsBruteForce},
        {"testFenwickVsBruteForce", testFenwickVsBruteForce},
        {"testSegTreeVsBruteForce", testSegTreeVsBruteForce},
        {"testNodePool", testNodePool},
        {"testEmptyAndOneElement", testEmptyAndOneElement},
        {"testCancelExample", testCancelExample},
        {"testCancelHeadMiddleTail", testCancelHeadMiddleTail},
        {"testPriorityOrder", testPriorityOrder},
        {"testCircularFixedAndGrowing", testCircularFixedAndGrowing},
        {"testTreesAreFixedSize", testTreesAreFixedSize},
        {"testFairnessBound", testFairnessBound},
        {"testStrictStarves", testStrictStarves},
        {"testEngineJourney", testEngineJourney},
        {"testEngineServiceTime", testEngineServiceTime},
        {"testEngineWatch", testEngineWatch},
        {"testQueueManagerRecommend", testQueueManagerRecommend},
    };
    int n = 0, failedTests = 0;
    for (const T& t : tests) {
        currentTest = t.name;
        long long before = failures, c0 = checks;
        t.fn();
        ++n;
        bool ok = failures == before;
        if (!ok) ++failedTests;
        std::printf("%2d %-30s %8lld checks  %s\n", n, t.name, checks - c0, ok ? "PASS" : "FAIL");
    }
    std::printf("\n%d tests (%d failed), %lld checks, %lld failures\n", n, failedTests, checks, failures);
    return failures ? 1 : 0;
}
