#include "backends.h"

namespace qe {

HashDllQueue::~HashDllQueue() {
    if (pooled_) return;
    while (head_) {
        Node* next = head_->next;
        delete head_;
        head_ = next;
    }
}

HashDllQueue::Node* HashDllQueue::newNode() { return pooled_ ? pool_.alloc() : new Node(); }
void HashDllQueue::freeNode(Node* n) {
    if (pooled_) pool_.free(n);
    else delete n;
}

size_t HashDllQueue::memoryBytes() const {
    return sizeof(*this) - sizeof(index_) + index_.memoryBytes() +
           (pooled_ ? pool_.memoryBytes() - sizeof(pool_) : count_ * sizeof(Node));
}

bool HashDllQueue::push(const Entry& e) {
    Node* n = newNode();
    n->e = e;
    // Walk back from the tail: under FIFO this stops at once, under FAIR after at most ~256 steps.
    Node* after = tail_;
    while (after && less(e, after->e)) after = after->prev;
    n->prev = after;
    n->next = after ? after->next : head_;
    if (n->next) n->next->prev = n;
    else tail_ = n;
    if (after) after->next = n;
    else head_ = n;
    index_.put(e.seq, n);
    ++count_;
    return true;
}

void HashDllQueue::unlink(Node* n) {
    if (n->prev) n->prev->next = n->next;
    else head_ = n->next;
    if (n->next) n->next->prev = n->prev;
    else tail_ = n->prev;
}

bool HashDllQueue::pop(Entry& out) {
    if (!head_) return false;
    Node* n = head_;
    out = n->e;
    unlink(n);
    index_.erase(out.seq);
    freeNode(n);
    --count_;
    return true;
}

bool HashDllQueue::remove(uint64_t seq) {
    Node** found = index_.get(seq);
    if (!found) return false;
    Node* n = *found;
    unlink(n);
    index_.erase(seq);
    freeNode(n);
    --count_;
    return true;
}

bool HashDllQueue::find(uint64_t seq, Entry& out) const {
    Node* const* found = index_.get(seq);
    if (!found) return false;
    out = (*found)->e;
    return true;
}

long long HashDllQueue::position(uint64_t seq) const {
    Node* const* found = index_.get(seq);
    if (!found) return -1;
    long long pos = 1;
    for (Node* cur = (*found)->prev; cur; cur = cur->prev) ++pos;  // still a walk to the head
    return pos;
}

}  // namespace qe
