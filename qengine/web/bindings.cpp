// bindings.cpp - exposes QEngine to JavaScript through Emscripten's embind.
// Built by `make wasm` into web/qengine.js (the .wasm is embedded), which the
// presentation page and the Node.js website both load.
#include <emscripten/bind.h>
#include <emscripten/val.h>
#include <chrono>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include "engine.h"

using namespace qe;
using emscripten::val;

class JsEngine {
public:
    JsEngine(const std::string& backend, const std::string& policy, double maxTokens, double defaultServiceTime) {
        EngineConfig cfg;
        cfg.backend = backend;
        if (!parsePolicy(policy.c_str(), cfg.backendConfig.policy)) { error_ = "unknown policy " + policy; return; }
        cfg.backendConfig.maxTokens = static_cast<uint64_t>(maxTokens);
        cfg.backendConfig.capacity = 1024;
        cfg.defaultServiceTime = static_cast<int64_t>(defaultServiceTime);
        try {
            engine_.reset(new QueueEngine(cfg));
        } catch (const std::exception& e) {
            error_ = e.what();
        }
    }
    bool ok() const { return engine_ != nullptr; }
    std::string error() const { return error_; }

    val join(double userId, int priority, double now) {
        JoinResult r = engine_->join(static_cast<uint64_t>(userId), priority, static_cast<int64_t>(now));
        val o = val::object();
        o.set("ok", r.ok);
        o.set("token", static_cast<double>(r.token));
        o.set("position", static_cast<double>(r.position));
        o.set("error", r.error);
        return o;
    }
    val serve(double now) {
        Entry e;
        val o = val::object();
        bool ok = engine_->serve(static_cast<int64_t>(now), &e);
        o.set("ok", ok);
        if (ok) setEntry(o, e);
        return o;
    }
    bool cancel(double token, double now) { return engine_->cancel(static_cast<uint64_t>(token), static_cast<int64_t>(now)); }
    double position(double token) const { return static_cast<double>(engine_->position(static_cast<uint64_t>(token))); }
    std::string status(double token) const { return statusName(engine_->status(static_cast<uint64_t>(token))); }
    double eta(double token) const { return engine_->eta(static_cast<uint64_t>(token)); }
    double worstCaseEta(double token) const { return engine_->worstCaseEta(static_cast<uint64_t>(token)); }
    double etaForNewArrival() const { return engine_->etaForNewArrival(); }
    double averageServiceTime() const { return engine_->averageServiceTime(); }
    double size() const { return static_cast<double>(engine_->size()); }
    double memoryBytes() const { return static_cast<double>(engine_->backend().memoryBytes()); }
    std::string backendName() const { return engine_->backendName(); }
    std::string policyName() const { return qe::policyName(engine_->policy()); }
    void watch(double token) { engine_->watch(static_cast<uint64_t>(token)); }

    val drainUpdates() {
        val arr = val::array();
        for (const PositionUpdate& u : engine_->drainUpdates()) {
            val o = val::object();
            o.set("token", static_cast<double>(u.token));
            o.set("from", static_cast<double>(u.from));
            o.set("to", static_cast<double>(u.to));
            o.set("status", std::string(statusName(u.status)));
            arr.call<void>("push", o);
        }
        return arr;
    }
    // Everyone waiting, in serving order.
    val waiting() const {
        val arr = val::array();
        long long pos = 1;
        for (const Entry& e : engine_->waitingInOrder()) {
            val o = val::object();
            setEntry(o, e);
            o.set("position", static_cast<double>(pos++));
            arr.call<void>("push", o);
        }
        return arr;
    }
    val stats() const {
        EngineStats s = engine_->stats();
        val o = val::object();
        o.set("joined", static_cast<double>(s.joined));
        o.set("served", static_cast<double>(s.served));
        o.set("cancelled", static_cast<double>(s.cancelled));
        o.set("refused", static_cast<double>(s.refused));
        o.set("abandonmentRate", s.abandonmentRate);
        o.set("averageWait", s.averageWait);
        o.set("longestWait", static_cast<double>(s.longestWait));
        o.set("waiting", static_cast<double>(s.waiting));
        o.set("peakSize", static_cast<double>(s.peakSize));
        o.set("peakTime", static_cast<double>(s.peakTime));
        o.set("averageServiceTime", s.averageServiceTime);
        return o;
    }

private:
    static void setEntry(val& o, const Entry& e) {
        o.set("token", static_cast<double>(e.seq));
        o.set("userId", static_cast<double>(e.userId));
        o.set("priority", e.priority);
        o.set("joinTime", static_cast<double>(e.joinTime));
    }
    std::unique_ptr<QueueEngine> engine_;
    std::string error_;
};

static val backendNamesJs() {
    val arr = val::array();
    for (const std::string& n : backendNames()) arr.call<void>("push", n);
    return arr;
}

// For the presentation page: fill a backend with n people, then time `queries`
// random position queries.  Returns mean nanoseconds per query, or -1 if unsupported.
static double timePositionQueries(const std::string& backend, const std::string& policy, double n, double queries) {
    BackendConfig cfg;
    if (!parsePolicy(policy.c_str(), cfg.policy)) return -1;
    uint64_t count = static_cast<uint64_t>(n);
    cfg.capacity = static_cast<size_t>(count + 1);
    cfg.maxTokens = count + 1;
    auto q = makeBackend(backend, cfg);
    if (!q) return -1;
    std::mt19937_64 rng(20261106);
    for (uint64_t s = 1; s <= count; ++s) {
        Entry e;
        e.seq = s;
        e.userId = s;
        e.priority = rng() % 10 == 0 ? 1 + static_cast<int>(rng() % 3) : 0;
        q->push(e);
    }
    long long total = static_cast<long long>(queries);
    volatile long long sink = 0;
    auto t0 = std::chrono::steady_clock::now();
    for (long long i = 0; i < total; ++i) sink = sink + q->position(1 + rng() % count);
    auto t1 = std::chrono::steady_clock::now();
    return std::chrono::duration<double, std::nano>(t1 - t0).count() / static_cast<double>(total);
}

EMSCRIPTEN_BINDINGS(qengine) {
    emscripten::class_<JsEngine>("Engine")
        .constructor<std::string, std::string, double, double>()
        .function("ok", &JsEngine::ok)
        .function("error", &JsEngine::error)
        .function("join", &JsEngine::join)
        .function("serve", &JsEngine::serve)
        .function("cancel", &JsEngine::cancel)
        .function("position", &JsEngine::position)
        .function("status", &JsEngine::status)
        .function("eta", &JsEngine::eta)
        .function("worstCaseEta", &JsEngine::worstCaseEta)
        .function("etaForNewArrival", &JsEngine::etaForNewArrival)
        .function("averageServiceTime", &JsEngine::averageServiceTime)
        .function("size", &JsEngine::size)
        .function("memoryBytes", &JsEngine::memoryBytes)
        .function("backendName", &JsEngine::backendName)
        .function("policyName", &JsEngine::policyName)
        .function("watch", &JsEngine::watch)
        .function("drainUpdates", &JsEngine::drainUpdates)
        .function("waiting", &JsEngine::waiting)
        .function("stats", &JsEngine::stats);
    emscripten::function("backendNames", &backendNamesJs);
    emscripten::function("timePositionQueries", &timePositionQueries);
}
