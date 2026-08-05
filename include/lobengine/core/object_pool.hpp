#pragma once

#include <cstddef>
#include <new>
#include <vector>

namespace lobengine {

// Fixed-capacity, index-based free-list allocator for T. The backing storage
// is heap-allocated once at construction (mirrors OrderBook's own bounded,
// pre-sized price-level vectors) — after that, acquire()/release() never
// call malloc/free, the property the matching engine's hot path depends on
// (see CLAUDE.md's "zero malloc/free on the order lifecycle" note).
// acquire() default-constructs T in place; callers fill in fields
// afterward, matching how Order was already built at the one call site this
// pool exists for. Capacity is a compile-time non-type template parameter
// (not a runtime constructor arg) so pool identity/sizing is part of the
// type, but the storage itself still lives on the heap via storage_ — so an
// OrderBook holding one of these by value never grows a multi-MB stack
// footprint.
template <typename T, std::size_t Capacity>
class ObjectPool {
public:
    ObjectPool() : storage_(Capacity), free_list_(Capacity), free_top_(Capacity) {
        for (std::size_t i = 0; i < Capacity; ++i) {
            free_list_[i] = Capacity - 1 - i;
        }
    }

    ObjectPool(const ObjectPool&) = delete;
    ObjectPool& operator=(const ObjectPool&) = delete;
    ObjectPool(ObjectPool&&) = delete;
    ObjectPool& operator=(ObjectPool&&) = delete;

    // Destroys any objects still outstanding (never released back to the
    // pool) so T's destructor always runs exactly once per acquire(), even
    // if a caller forgets to release() before the pool itself goes away.
    ~ObjectPool() {
        std::vector<bool> freed(Capacity, false);
        for (std::size_t i = 0; i < free_top_; ++i) freed[free_list_[i]] = true;
        for (std::size_t i = 0; i < Capacity; ++i) {
            if (!freed[i]) slot_ptr(i)->~T();
        }
    }

    static constexpr std::size_t capacity() noexcept { return Capacity; }
    std::size_t in_use() const noexcept { return Capacity - free_top_; }

    // Returns nullptr on exhaustion — callers size Capacity to their
    // expected peak in-flight object count; running out is a capacity
    // planning error, not a per-call condition worth elaborate recovery.
    T* acquire() {
        if (free_top_ == 0) return nullptr;
        std::size_t idx = free_list_[--free_top_];
        return ::new (static_cast<void*>(&storage_[idx])) T{};
    }

    // Precondition: obj was returned by acquire() on this pool and has not
    // already been released.
    void release(T* obj) noexcept {
        std::size_t idx = index_of(obj);
        obj->~T();
        free_list_[free_top_++] = idx;
    }

private:
    struct alignas(alignof(T)) Slot {
        std::byte bytes[sizeof(T)];
    };

    T* slot_ptr(std::size_t idx) noexcept { return std::launder(reinterpret_cast<T*>(&storage_[idx])); }

    std::size_t index_of(const T* obj) const noexcept {
        const auto* base = reinterpret_cast<const std::byte*>(storage_.data());
        const auto* p = reinterpret_cast<const std::byte*>(obj);
        return static_cast<std::size_t>(p - base) / sizeof(Slot);
    }

    std::vector<Slot> storage_;
    std::vector<std::size_t> free_list_;
    std::size_t free_top_;
};

}  // namespace lobengine
