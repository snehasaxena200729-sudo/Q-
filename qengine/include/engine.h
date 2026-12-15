// engine.h - QueueEngine (a usable queue on top of any backend) and
// QueueManager (several queues, recommends the one with the shortest wait).
#pragma once
#include <memory>
#include <string>
#include <vector>
#include "backend.h"
#include "../src/ds/hashmap.h"

namespace qe {

enum class TokenStatus : uint8_t { Unknown = 0, Waiting, Served, Cancelled };
const char* statusName(TokenStatus s);

struct EngineConfig {
    std::string name = "queue";
    std::string backend = "fenwick";
    BackendConfig backendConfig;          // policy lives here
    int64_t defaultServiceTime = 60;      // used until eight people have been served (time units of the caller)
};

struct JoinResult {
    bool ok = false;
    uint64_t token = 0;
    long long position = -1;
    std::string error;
};

// Reported for watched tokens after every join, serve and cancel.
struct PositionUpdate {
    uint64_t token = 0;
    long long from = -1;   // -1 = not waiting
    long long to = -1;
    TokenStatus status = TokenStatus::Unknown;
};

struct EngineStats {
    uint64_t joined = 0, served = 0, cancelled = 0, refused = 0;
    double abandonmentRate = 0;      // cancelled / (served + cancelled)
    double averageWait = 0;          // of served people
    int64_t longestWait = 0;
    size_t waiting = 0;
    size_t peakSize = 0;
    int64_t peakTime = 0;
    double averageServiceTime = 0;
};

class QueueEngine {
public:
    // Throws std::invalid_argument for an unknown backend or unsupported policy.
    explicit QueueEngine(const EngineConfig& cfg);

    JoinResult join(uint64_t userId, int priority, int64_t now);
    bool serve(int64_t now, Entry* served = nullptr);
    bool cancel(uint64_t token, int64_t now);

    long long position(uint64_t token) const;
    bool find(uint64_t token, Entry& out) const { return backend_->find(token, out); }
    TokenStatus status(uint64_t token) const;
    bool isWaiting(uint64_t userId) const { return userToken_.contains(userId); }
    uint64_t tokenOfUser(uint64_t userId) const;

    double averageServiceTime() const;
    double eta(uint64_t token) const;          // position x average service time       (Eq. 2.4)
    double worstCaseEta(uint64_t token) const; // FAIR: (position + 256 - BOOST[p]) x avg (Eq. 2.5); -1 otherwise
    double etaForNewArrival() const;           // (size + 1) x average service time

    void watch(uint64_t token);
    void unwatch(uint64_t token);
    std::vector<PositionUpdate> drainUpdates();

    // All waiting entries in serving order (O(n log n); for displays, not hot paths).
    std::vector<Entry> waitingInOrder() const;

    EngineStats stats() const;
    size_t size() const { return backend_->size(); }
    const std::string& name() const { return cfg_.name; }
    const std::string& backendName() const { return cfg_.backend; }
    Policy policy() const { return cfg_.backendConfig.policy; }
    const QueueBackend& backend() const { return *backend_; }

private:
    void refreshWatches();

    EngineConfig cfg_;
    std::unique_ptr<QueueBackend> backend_;
    HashMap<uint64_t> userToken_;     // userId -> waiting token (refuses duplicates)
    HashMap<uint8_t> tokenStatus_;    // token -> TokenStatus of every token ever issued
    uint64_t nextToken_ = 1;

    // statistics
    uint64_t joined_ = 0, served_ = 0, cancelled_ = 0, refused_ = 0;
    int64_t totalWait_ = 0, longestWait_ = 0;
    size_t peakSize_ = 0;
    int64_t peakTime_ = 0;

    // service time: average gap between the last eight serves
    static constexpr int GAP_WINDOW = 8;
    int64_t gaps_[GAP_WINDOW] = {};
    int gapCount_ = 0, gapNext_ = 0;
    bool haveLastServe_ = false;
    int64_t lastServe_ = 0;

    struct Watch { uint64_t token; long long last; TokenStatus lastStatus; };
    std::vector<Watch> watches_;
    std::vector<PositionUpdate> pending_;
};

class QueueManager {
public:
    QueueEngine& add(const EngineConfig& cfg);
    QueueEngine* get(const std::string& name);
    size_t count() const { return engines_.size(); }
    QueueEngine& at(size_t i) { return *engines_[i]; }
    // The queue where a new arrival would wait least (ties: fewest people), or nullptr if none.
    QueueEngine* recommend();

private:
    std::vector<std::unique_ptr<QueueEngine>> engines_;
};

std::string formatDuration(double seconds);

}  // namespace qe
