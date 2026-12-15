#include "backends.h"

namespace qe {

const std::vector<std::string>& backendNames() {
    static const std::vector<std::string> names = {
        "reference", "array", "circular", "circular_grow", "linked_list", "linked_list_pool",
        "hash_dll", "hash_dll_pool", "heap", "fenwick", "segtree"};
    return names;
}

std::unique_ptr<QueueBackend> makeBackend(const std::string& name, const BackendConfig& cfg,
                                          std::string* error) {
    auto fail = [&](const std::string& why) -> std::unique_ptr<QueueBackend> {
        if (error) *error = why;
        return nullptr;
    };
    Policy p = cfg.policy;
    if ((name == "fenwick" || name == "segtree") && p == Policy::STRICT)
        return fail(name + " does not support STRICT (priority-first has no fixed-size integer key)");
    if (name == "reference") return std::unique_ptr<QueueBackend>(new ReferenceQueue(p));
    if (name == "array") return std::unique_ptr<QueueBackend>(new ArrayQueue(p));
    if (name == "circular") return std::unique_ptr<QueueBackend>(new CircularQueue(p, cfg.capacity, false));
    if (name == "circular_grow") return std::unique_ptr<QueueBackend>(new CircularQueue(p, cfg.capacity, true));
    if (name == "linked_list") return std::unique_ptr<QueueBackend>(new LinkedListQueue(p, false));
    if (name == "linked_list_pool") return std::unique_ptr<QueueBackend>(new LinkedListQueue(p, true));
    if (name == "hash_dll") return std::unique_ptr<QueueBackend>(new HashDllQueue(p, false));
    if (name == "hash_dll_pool") return std::unique_ptr<QueueBackend>(new HashDllQueue(p, true));
    if (name == "heap") return std::unique_ptr<QueueBackend>(new HeapQueue(p));
    if (name == "fenwick") return std::unique_ptr<QueueBackend>(new FenwickQueue(p, cfg.maxTokens));
    if (name == "segtree") return std::unique_ptr<QueueBackend>(new SegTreeQueue(p, cfg.maxTokens));
    return fail("unknown backend '" + name + "'");
}

}  // namespace qe
