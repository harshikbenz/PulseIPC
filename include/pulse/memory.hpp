#pragma once
#include "pulse/posix.hpp"
#include <algorithm>
#include <cstddef>
#include <limits>
#include <memory>
#include <new>
#include <sys/mman.h>
#include <type_traits>

namespace pulse {
// One owner, one size class. The free list is external to the objects so a
// constructor that throws cannot destroy our bookkeeping.
template<class T, std::size_t N>
class Slab {
    static_assert(N && std::is_nothrow_destructible_v<T>);
    struct Cell {
        alignas(T) std::byte bytes[sizeof(T)];
        std::size_t next;
        bool live = false;
    };
    std::array<Cell,N> cells_;
    std::size_t first_ = 0, used_ = 0;
public:
    Slab() {
        for (std::size_t i = 0; i < N; ++i) cells_[i].next = i + 1;
    }
    Slab(const Slab&) = delete;
    Slab& operator=(const Slab&) = delete;
    ~Slab() {
        for (auto& c : cells_)
            if (c.live) std::destroy_at(std::launder(reinterpret_cast<T*>(c.bytes)));
    }
    template<class... Args> T* create(Args&&... args) {
        if (first_ == N) throw std::bad_alloc();
        auto& c = cells_[first_];
        auto* value = ::new(c.bytes) T(std::forward<Args>(args)...);
        first_ = c.next;
        c.live = true;
        ++used_;
        return value;
    }
    void destroy(T* value) {
        auto addr = reinterpret_cast<std::uintptr_t>(value);
        auto begin = reinterpret_cast<std::uintptr_t>(cells_.data());
        if (addr < begin || (addr-begin)/sizeof(Cell) >= N)
            throw std::invalid_argument("foreign slab pointer");
        auto i = (addr-begin)/sizeof(Cell);
        auto& c = cells_[i];
        if (static_cast<void*>(c.bytes) != value || !c.live)
            throw std::invalid_argument("invalid slab release");
        std::destroy_at(value);
        c.live = false;
        c.next = first_;
        first_ = i;
        --used_;
    }
    std::size_t used() const { return used_; }
};

// An independent first-fit or best-fit heap. Only the headers and the payload live inside
// the mapping. This allocator provides max_align_t alignment, like malloc.
class Arena {
    struct alignas(std::max_align_t) Block {
        std::size_t size;
        Block* next;
        bool free;
    };
    static constexpr auto alignment = alignof(Block);
    Block* head_;
    std::size_t bytes_;
    static void merge_next(Block* block) {
        auto* next = block->next;
        if (!next || !next->free) return;
        block->size += sizeof(Block) + next->size;
        block->next = next->next;
        std::destroy_at(next);
    }
public:
    explicit Arena(std::size_t bytes) : bytes_(bytes) {
        if (bytes < sizeof(Block)+alignment) throw std::invalid_argument("arena too small");
        void* p = mmap(nullptr,bytes,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
        if (p == MAP_FAILED) fail("arena mmap");
        head_ = ::new(p) Block{bytes-sizeof(Block), nullptr, true};
    }
    Arena(const Arena&) = delete;
    Arena& operator=(const Arena&) = delete;
    ~Arena() { munmap(head_,bytes_); }

    enum class Fit { first, best };

    void* allocate(std::size_t count, Fit fit=Fit::first) {
        if (!count || count > bytes_ || count > std::numeric_limits<std::size_t>::max()-(alignment-1))
            throw std::bad_alloc();
        const auto n = (count+alignment-1)/alignment*alignment;
        Block* found=nullptr;
        for (auto* b=head_; b; b=b->next) {
            if (!b->free || b->size < n) continue;
            if (!found || b->size < found->size) found=b;
            if (fit==Fit::first || b->size==n) break;
        }
        if (!found) throw std::bad_alloc();
        if (found->size-n >= sizeof(Block)+alignment) {
            auto* rest = reinterpret_cast<std::byte*>(found+1)+n;
            found->next = ::new(rest) Block{found->size-n-sizeof(Block),found->next,true};
            found->size = n;
        }
        found->free = false;
        return found+1;
    }

    void release(void* ptr) {
        if (!ptr) return;
        Block* previous=nullptr;
        for (auto* b=head_; b; previous=b,b=b->next) {
            if (b+1 != ptr) continue;
            if (b->free) break;
            b->free = true;
            merge_next(b);
            if (previous && previous->free) merge_next(previous);
            return;
        }
        throw std::invalid_argument("invalid arena release");
    }
    std::size_t largest_free() const {
        std::size_t best=0;
        for (auto* b=head_; b; b=b->next)
            if (b->free) best=std::max(best,b->size);
        return best;
    }
};
}  // namespace pulse
