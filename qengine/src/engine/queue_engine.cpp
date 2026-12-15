#include "engine.h"
#include <algorithm>
#include <cstdio>
#include <stdexcept>

namespace qe {

const char* statusName(TokenStatus s) {
    switch (s) {
        case TokenStatus::Waiting: return "waiting";
        case TokenStatus::Served: return "served";
        case TokenStatus::Cancelled: return "cancelled";
        default: return "unknown";
    }
}

QueueEngine::QueueEngine(const EngineConfig& cfg) : cfg_(cfg) {
    std::string err;
    backend_ = makeBackend(cfg.backend, cfg.backendConfig, &err);
    if (!backend_) throw std::invalid_argument(err);
}

uint64_t QueueEngine::tokenOfUser(uint64_t userId) const {
    const uint64_t* t = userToken_.get(userId);
    return t ? *t : 0;
}

JoinResult QueueEngine::join(uint64_t userId, int priority, int64_t now) {
    JoinResult r;
    if (priority < 0 || priority > MAX_PRIORITY) {
        r.error = "priority must be 0..3";
        ++refused_;
        return r;
    }
    if (userToken_.contains(userId)) {
        r.error = "user is already waiting";
        r.token = tokenOfUser(userId);
        ++refused_;
        return r;
    }
    Entry e;
    e.seq = nextToken_;
    e.userId = userId;
    e.joinTime = now;
    e.priority = priority;
    if (!backend_->push(e)) {
        r.error = "queue is full";
        ++refused_;
        return r;
    }
    ++nextToken_;
    ++joined_;
    userToken_.put(userId, e.seq);
    tokenStatus_.put(e.seq, static_cast<uint8_t>(TokenStatus::Waiting));
    if (backend_->size() > peakSize_) {
        peakSize_ = backend_->size();
        peakTime_ = now;
    }
    r.ok = true;
    r.token = e.seq;
    r.position = backend_->position(e.seq);
    refreshWatches();
    return r;
}

bool QueueEngine::serve(int64_t now, Entry* servedOut) {
    Entry e;
    if (!backend_->pop(e)) return false;
    userToken_.erase(e.userId);
    tokenStatus_.put(e.seq, static_cast<uint8_t>(TokenStatus::Served));
    ++served_;
    int64_t wait = now - e.joinTime;
    totalWait_ += wait;
    longestWait_ = std::max(longestWait_, wait);
    if (haveLastServe_) {
        gaps_[gapNext_] = now - lastServe_;
        gapNext_ = (gapNext_ + 1) % GAP_WINDOW;
        if (gapCount_ < GAP_WINDOW) ++gapCount_;
    }
    haveLastServe_ = true;
    lastServe_ = now;
    if (servedOut) *servedOut = e;
    refreshWatches();
    return true;
}

bool QueueEngine::cancel(uint64_t token, int64_t /*now*/) {
    Entry e;
    if (!backend_->find(token, e)) return false;
    backend_->remove(token);
    userToken_.erase(e.userId);
    tokenStatus_.put(token, static_cast<uint8_t>(TokenStatus::Cancelled));
    ++cancelled_;
    refreshWatches();
    return true;
}

long long QueueEngine::position(uint64_t token) const { return backend_->position(token); }

TokenStatus QueueEngine::status(uint64_t token) const {
    const uint8_t* s = tokenStatus_.get(token);
    return s ? static_cast<TokenStatus>(*s) : TokenStatus::Unknown;
}

double QueueEngine::averageServiceTime() const {
    if (gapCount_ < GAP_WINDOW) return static_cast<double>(cfg_.defaultServiceTime);
    int64_t sum = 0;
    for (int i = 0; i < GAP_WINDOW; ++i) sum += gaps_[i];
    return static_cast<double>(sum) / GAP_WINDOW;
}

double QueueEngine::eta(uint64_t token) const {
    long long pos = position(token);
    return pos < 0 ? -1 : static_cast<double>(pos) * averageServiceTime();
}

double QueueEngine::worstCaseEta(uint64_t token) const {
    if (policy() != Policy::FAIR) return policy() == Policy::FIFO ? eta(token) : -1;  // STRICT: no bound
    Entry e;
    if (!backend_->find(token, e)) return -1;
    long long pos = position(token);
    return static_cast<double>(pos + MAX_BOOST - BOOST[e.priority]) * averageServiceTime();
}

double QueueEngine::etaForNewArrival() const {
    return static_cast<double>(backend_->size() + 1) * averageServiceTime();
}

void QueueEngine::watch(uint64_t token) {
    for (const Watch& w : watches_)
        if (w.token == token) return;
    watches_.push_back({token, position(token), status(token)});
}

void QueueEngine::unwatch(uint64_t token) {
    watches_.erase(std::remove_if(watches_.begin(), watches_.end(),
                                  [&](const Watch& w) { return w.token == token; }),
                   watches_.end());
}

void QueueEngine::refreshWatches() {
    for (Watch& w : watches_) {
        long long now = position(w.token);
        TokenStatus st = status(w.token);
        if (now != w.last || st != w.lastStatus) {
            pending_.push_back({w.token, w.last, now, st});
            w.last = now;
            w.lastStatus = st;
        }
    }
}

std::vector<PositionUpdate> QueueEngine::drainUpdates() {
    std::vector<PositionUpdate> out;
    out.swap(pending_);
    return out;
}

std::vector<Entry> QueueEngine::waitingInOrder() const {
    std::vector<std::pair<long long, Entry>> items;
    items.reserve(backend_->size());
    userToken_.forEach([&](uint64_t, uint64_t token) {
        Entry e;
        if (backend_->find(token, e)) items.push_back({backend_->position(token), e});
    });
    std::sort(items.begin(), items.end(),
              [](const std::pair<long long, Entry>& a, const std::pair<long long, Entry>& b) { return a.first < b.first; });
    std::vector<Entry> out;
    out.reserve(items.size());
    for (auto& it : items) out.push_back(it.second);
    return out;
}

EngineStats QueueEngine::stats() const {
    EngineStats s;
    s.joined = joined_;
    s.served = served_;
    s.cancelled = cancelled_;
    s.refused = refused_;
    s.abandonmentRate = served_ + cancelled_ ? static_cast<double>(cancelled_) / (served_ + cancelled_) : 0;
    s.averageWait = served_ ? static_cast<double>(totalWait_) / served_ : 0;
    s.longestWait = longestWait_;
    s.waiting = backend_->size();
    s.peakSize = peakSize_;
    s.peakTime = peakTime_;
    s.averageServiceTime = averageServiceTime();
    return s;
}

QueueEngine& QueueManager::add(const EngineConfig& cfg) {
    engines_.push_back(std::unique_ptr<QueueEngine>(new QueueEngine(cfg)));
    return *engines_.back();
}

QueueEngine* QueueManager::get(const std::string& name) {
    for (auto& e : engines_)
        if (e->name() == name) return e.get();
    return nullptr;
}

QueueEngine* QueueManager::recommend() {
    QueueEngine* best = nullptr;
    for (auto& e : engines_) {
        if (!best || e->etaForNewArrival() < best->etaForNewArrival() ||
            (e->etaForNewArrival() == best->etaForNewArrival() && e->size() < best->size()))
            best = e.get();
    }
    return best;
}

std::string formatDuration(double seconds) {
    if (seconds < 0) return "unknown";
    long long s = static_cast<long long>(seconds + 0.5);
    char buf[64];
    if (s >= 3600) std::snprintf(buf, sizeof buf, "%lldh %lldm", s / 3600, (s % 3600) / 60);
    else if (s >= 60) std::snprintf(buf, sizeof buf, "%lldm %llds", s / 60, s % 60);
    else std::snprintf(buf, sizeof buf, "%llds", s);
    return buf;
}

}  // namespace qe
