// backend.h - QueueBackend, the abstract interface every data structure implements.
#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include "entry.h"
#include "order.h"

namespace qe {

struct BackendConfig {
    Policy policy = Policy::FAIR;
    size_t capacity = 1024;          // circular: fixed capacity / initial capacity (rounded to a power of two)
    uint64_t maxTokens = 1u << 20;   // fenwick, segtree: largest token number accepted
};

// Contract: tokens (Entry::seq) are >= 1 and are never pushed twice while waiting.
class QueueBackend {
public:
    explicit QueueBackend(Policy policy) : policy_(policy) {}
    virtual ~QueueBackend() = default;
    QueueBackend(const QueueBackend&) = delete;
    QueueBackend& operator=(const QueueBackend&) = delete;

    virtual bool push(const Entry& e) = 0;                  // join; false if refused
    virtual bool pop(Entry& out) = 0;                       // serve the next person
    virtual bool remove(uint64_t seq) = 0;                  // cancel
    virtual bool find(uint64_t seq, Entry& out) const = 0;  // token lookup
    virtual long long position(uint64_t seq) const = 0;     // 1 = next to be served, -1 = not waiting
    virtual size_t size() const = 0;
    virtual size_t memoryBytes() const = 0;
    virtual bool supports(Policy p) const = 0;

    Policy policy() const { return policy_; }
    uint64_t rejectedJoins() const { return rejected_; }

protected:
    bool less(const Entry& a, const Entry& b) const { return orderLess(a, b, policy_); }
    Policy policy_;
    uint64_t rejected_ = 0;
};

// Creates a backend by name.  Returns nullptr (and sets *error) for an unknown
// name or an unsupported name/policy combination (trees + STRICT).
std::unique_ptr<QueueBackend> makeBackend(const std::string& name, const BackendConfig& cfg,
                                          std::string* error = nullptr);

// The eleven backend names, reference first.
const std::vector<std::string>& backendNames();

}  // namespace qe
