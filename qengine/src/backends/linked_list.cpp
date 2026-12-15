#include "backends.h"

namespace qe {

LinkedListQueue::~LinkedListQueue() {
    if (pooled_) return;  // the pool frees its blocks itself
    while (head_) {
        Node* next = head_->next;
        delete head_;
        head_ = next;
    }
}

LinkedListQueue::Node* LinkedListQueue::newNode() { return pooled_ ? pool_.alloc() : new Node(); }
void LinkedListQueue::freeNode(Node* n) {
    if (pooled_) pool_.free(n);
    else delete n;
}

size_t LinkedListQueue::memoryBytes() const {
    return sizeof(*this) + (pooled_ ? pool_.memoryBytes() - sizeof(pool_) : count_ * sizeof(Node));
}

bool LinkedListQueue::push(const Entry& e) {
    Node* n = newNode();
    n->e = e;
    if (!head_) {
        head_ = tail_ = n;
    } else if (!less(e, tail_->e)) {  // FIFO always appends: O(1)
        tail_->next = n;
        tail_ = n;
    } else if (less(e, head_->e)) {
        n->next = head_;
        head_ = n;
    } else {
        Node* cur = head_;  // a singly linked list can only walk forwards
        while (cur->next && !less(e, cur->next->e)) cur = cur->next;
        n->next = cur->next;
        cur->next = n;
    }
    ++count_;
    return true;
}

bool LinkedListQueue::pop(Entry& out) {
    if (!head_) return false;
    Node* n = head_;
    out = n->e;
    head_ = n->next;
    if (!head_) tail_ = nullptr;
    freeNode(n);
    --count_;
    return true;
}

bool LinkedListQueue::remove(uint64_t seq) {
    Node* prev = nullptr;
    Node* cur = head_;
    while (cur && cur->e.seq != seq) {
        prev = cur;
        cur = cur->next;
    }
    if (!cur) return false;
    if (prev) prev->next = cur->next;
    else head_ = cur->next;
    if (cur == tail_) tail_ = prev;
    freeNode(cur);
    --count_;
    return true;
}

bool LinkedListQueue::find(uint64_t seq, Entry& out) const {
    for (Node* cur = head_; cur; cur = cur->next)
        if (cur->e.seq == seq) { out = cur->e; return true; }
    return false;
}

long long LinkedListQueue::position(uint64_t seq) const {
    long long pos = 1;
    for (Node* cur = head_; cur; cur = cur->next, ++pos)
        if (cur->e.seq == seq) return pos;
    return -1;
}

}  // namespace qe
