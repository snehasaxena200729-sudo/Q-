// node_pool.h - hands out nodes from large pre-allocated blocks instead of one
// new/delete per node.  Freed nodes go on a free list and are reused first.
#pragma once
#include <cstddef>
#include <new>

namespace qe {

template <typename Node>
class NodePool {
public:
    explicit NodePool(size_t blockSize = 1024) : blockSize_(blockSize ? blockSize : 1) {}
    ~NodePool() {
        while (blocks_) {
            Block* next = blocks_->next;
            ::operator delete(blocks_);
            blocks_ = next;
        }
    }
    NodePool(const NodePool&) = delete;
    NodePool& operator=(const NodePool&) = delete;

    Node* alloc() {
        if (free_) {
            Cell* c = free_;
            free_ = c->next;
            ++live_;
            return new (c->storage) Node();
        }
        if (usedInBlock_ == currentBlockSize_) grow();
        Cell* c = &cellsOf(blocks_)[usedInBlock_++];
        ++live_;
        return new (c->storage) Node();
    }

    void free(Node* n) {
        n->~Node();
        Cell* c = reinterpret_cast<Cell*>(n);
        c->next = free_;
        free_ = c;
        --live_;
    }

    size_t live() const { return live_; }
    size_t capacity() const { return capacity_; }
    size_t blocks() const { return blockCount_; }
    size_t memoryBytes() const { return sizeof(*this) + blockCount_ * sizeof(Block) + capacity_ * sizeof(Cell); }

private:
    union Cell {
        Cell* next;
        alignas(Node) unsigned char storage[sizeof(Node)];
    };
    struct Block {
        Block* next;
        size_t count;
    };
    static Cell* cellsOf(Block* b) {
        return reinterpret_cast<Cell*>(reinterpret_cast<unsigned char*>(b) + cellOffset());
    }
    static size_t cellOffset() {
        size_t a = alignof(Cell);
        return (sizeof(Block) + a - 1) / a * a;
    }
    void grow() {
        size_t count = blockCount_ == 0 ? blockSize_ : currentBlockSize_ * 2;  // blocks double in size
        void* mem = ::operator new(cellOffset() + count * sizeof(Cell));
        Block* b = static_cast<Block*>(mem);
        b->next = blocks_;
        b->count = count;
        blocks_ = b;
        currentBlockSize_ = count;
        usedInBlock_ = 0;
        capacity_ += count;
        ++blockCount_;
    }

    size_t blockSize_;
    Block* blocks_ = nullptr;
    Cell* free_ = nullptr;
    size_t currentBlockSize_ = 0;
    size_t usedInBlock_ = 0;
    size_t capacity_ = 0;
    size_t blockCount_ = 0;
    size_t live_ = 0;
};

}  // namespace qe
