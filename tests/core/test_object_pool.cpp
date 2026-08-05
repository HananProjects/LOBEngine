#include "lobengine/core/object_pool.hpp"

#include <gtest/gtest.h>

using namespace lobengine;

namespace {
struct Widget {
    int value = -1;
};
}  // namespace

TEST(ObjectPool, AcquireReturnsDefaultConstructedObject) {
    ObjectPool<Widget, 4> pool;
    Widget* w = pool.acquire();
    ASSERT_NE(w, nullptr);
    EXPECT_EQ(w->value, -1);
    EXPECT_EQ(pool.in_use(), 1u);
}

TEST(ObjectPool, ReleaseMakesSlotReusable) {
    ObjectPool<Widget, 4> pool;
    Widget* a = pool.acquire();
    a->value = 7;
    pool.release(a);
    EXPECT_EQ(pool.in_use(), 0u);

    Widget* b = pool.acquire();
    EXPECT_EQ(b, a);          // same slot reused
    EXPECT_EQ(b->value, -1);  // freshly default-constructed, not the old 7
}

TEST(ObjectPool, ExhaustionReturnsNullptrWithoutCrashing) {
    ObjectPool<Widget, 2> pool;
    Widget* a = pool.acquire();
    Widget* b = pool.acquire();
    ASSERT_NE(a, nullptr);
    ASSERT_NE(b, nullptr);
    EXPECT_EQ(pool.acquire(), nullptr);
    EXPECT_EQ(pool.in_use(), 2u);

    pool.release(a);
    Widget* c = pool.acquire();  // freed capacity is usable again
    EXPECT_NE(c, nullptr);
}

TEST(ObjectPool, AllSlotsIndependentlyAddressable) {
    ObjectPool<Widget, 8> pool;
    Widget* slots[8];
    for (int i = 0; i < 8; ++i) {
        slots[i] = pool.acquire();
        ASSERT_NE(slots[i], nullptr);
        slots[i]->value = i;
    }
    for (int i = 0; i < 8; ++i) {
        EXPECT_EQ(slots[i]->value, i);  // writes to one slot never alias another
    }
}

// No explicit release() calls before the pool goes out of scope — this is
// the scenario that leaked under plain new/delete pre-M2 (see CLAUDE.md's
// ASan/LSan Linux-vs-macOS note). ASan's LeakSanitizer must see zero leaks
// here since the pool's destructor sweeps every still-outstanding object.
TEST(ObjectPool, DestructionWithOutstandingObjectsDoesNotLeak) {
    ObjectPool<Widget, 4> pool;
    pool.acquire();
    pool.acquire();
    EXPECT_EQ(pool.in_use(), 2u);
}
