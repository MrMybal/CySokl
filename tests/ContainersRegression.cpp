// CySokl - ContainersRegression.cpp
// Jalon 2: SmallVector / FixedVector / RingBuffer / SpscRingBuffer / Bitset with strict
// constructor/destructor accounting on non-trivial types (run under ASan/UBSan and TSan),
// randomized differential tests against the standard library and a multi-threaded SPSC stress.
//
// Copyright (c) 2026 MrMybal CyberAlien - MIT License
#include "cysokl/containers/Bitset.h"
#include "cysokl/containers/FixedVector.h"
#include "cysokl/containers/RingBuffer.h"
#include "cysokl/containers/SmallVector.h"
#include "cysokl/containers/Span.h"
#include "cysokl/platform/Cpu.h"

#include "TestHarness.h"

#include <atomic>
#include <cstdlib>
#include <deque>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

using namespace cysokl;

namespace {
const char* gSelfPath = nullptr;

int runSelf(const char* mode) {
#if CYSOKL_OS_WINDOWS
    const std::string cmd = std::string("\"\"") + gSelfPath + "\" " + mode + "\"";
#else
    const std::string cmd = std::string("\"") + gSelfPath + "\" " + mode;
#endif
    std::fflush(stdout);
    return std::system(cmd.c_str());
}

#if CYSOKL_ASAN_ACTIVE || CYSOKL_TSAN_ACTIVE || CYSOKL_DEBUG
constexpr usize kStressScale = 1;
#else
constexpr usize kStressScale = 8;
#endif

/// Non-trivial element with global, thread-safe lifetime accounting. Holds heap memory so that
/// ASan catches any double destruction, leak or use-after-destroy.
struct Life {
    static inline std::atomic<long> alive{0};
    static inline std::atomic<long> constructions{0};
    static inline std::atomic<long> destructions{0};
    static inline std::atomic<long> copies{0};
    static inline std::atomic<long> moves{0};

    std::unique_ptr<long> payload;

    Life() : payload(std::make_unique<long>(0)) { born(); }
    explicit Life(long v) : payload(std::make_unique<long>(v)) { born(); }
    Life(const Life& o) : payload(std::make_unique<long>(o.value())) {
        born();
        copies.fetch_add(1, std::memory_order_relaxed);
    }
    Life(Life&& o) noexcept : payload(std::move(o.payload)) {
        born();
        moves.fetch_add(1, std::memory_order_relaxed);
    }
    Life& operator=(const Life& o) {
        payload = std::make_unique<long>(o.value());
        return *this;
    }
    Life& operator=(Life&& o) noexcept {
        payload = std::move(o.payload);
        return *this;
    }
    ~Life() {
        alive.fetch_sub(1, std::memory_order_relaxed);
        destructions.fetch_add(1, std::memory_order_relaxed);
    }
    [[nodiscard]] long value() const { return payload ? *payload : -1; }
    friend bool operator==(const Life& a, const Life& b) { return a.value() == b.value(); }

    static void reset() {
        alive = 0;
        constructions = 0;
        destructions = 0;
        copies = 0;
        moves = 0;
    }
    static bool balanced() { return alive.load() == 0 && constructions.load() == destructions.load(); }

private:
    static void born() {
        alive.fetch_add(1, std::memory_order_relaxed);
        constructions.fetch_add(1, std::memory_order_relaxed);
    }
};

/// Copyable, NOT nothrow-movable: reallocation must copy, and a throwing copy must leave the
/// container untouched (strong guarantee).
struct Fragile {
    static inline int alive = 0;
    static inline int copiesBeforeThrow = -1; // -1: never throw
    int value = 0;
    explicit Fragile(int v) : value(v) { ++alive; }
    Fragile(const Fragile& o) : value(o.value) {
#if CYSOKL_HAS_EXCEPTIONS
        if (copiesBeforeThrow == 0) {
            throw std::runtime_error("copy failure injected");
        }
#endif
        if (copiesBeforeThrow > 0) {
            --copiesBeforeThrow;
        }
        ++alive;
    }
    Fragile(Fragile&& o) noexcept(false) : Fragile(static_cast<const Fragile&>(o)) {}
    Fragile& operator=(const Fragile&) = default;
    ~Fragile() { --alive; }
};
static_assert(!std::is_nothrow_move_constructible_v<Fragile>);

struct alignas(64) Wide {
    float lanes[16] = {};
    explicit Wide(float v = 0.0f) {
        for (float& l : lanes) {
            l = v;
        }
    }
};

template <typename Container>
std::vector<long> valuesOf(const Container& c) {
    std::vector<long> out;
    for (const auto& e : c) {
        out.push_back(e.value());
    }
    return out;
}
} // namespace

// ===================================================================================================
// Span
// ===================================================================================================
CYSOKL_TEST(Span_Helpers) {
    int data[10] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9};
    Span<int> all(data);
    CHECK_EQ(subspanClamped(all, 3, 4).size(), usize{4});
    CHECK_EQ(subspanClamped(all, 8, 100).size(), usize{2});
    CHECK(subspanClamped(all, 50).empty());
    CHECK_EQ(subspanClamped(all, 2)[0], 2);
    CHECK(spanContains(all, subspanClamped(all, 2, 3)));
    CHECK(!spanContains(subspanClamped(all, 2, 3), all));
    const u32 word = 0x01020304u;
    CHECK_EQ(objectBytes(word).size(), usize{4});
    CHECK_EQ(toStringView(toBytes("bytes")), std::string_view("bytes"));
}

// ===================================================================================================
// SmallVector
// ===================================================================================================
CYSOKL_TEST(SmallVector_InlineThenHeap) {
    Life::reset();
    {
        SmallVector<Life, 4> v;
        CHECK(v.isInline() && v.capacity() == 4 && v.empty());
        for (long i = 0; i < 4; ++i) {
            v.emplace_back(i);
        }
        CHECK(v.isInline());
        CHECK_EQ(Life::alive.load(), 4L);
        v.emplace_back(4); // spills to the heap
        CHECK(!v.isInline() && v.capacity() >= 5);
        CHECK_EQ(Life::alive.load(), 5L);
        CHECK(valuesOf(v) == (std::vector<long>{0, 1, 2, 3, 4}));
        v.pop_back();
        v.pop_back();
        v.shrink_to_fit(); // 3 elements fit inline again
        CHECK(v.isInline() && v.size() == 3);
        CHECK(valuesOf(v) == (std::vector<long>{0, 1, 2}));
        CHECK_EQ(Life::alive.load(), 3L);
    }
    CHECK(Life::balanced());

    SmallVector<int> defaults; // default inline capacity fills ~64 bytes
    CHECK(defaults.capacity() >= 8);
    static_assert(sizeof(SmallVector<int>) <= 64 + sizeof(void*));
}

CYSOKL_TEST(SmallVector_InsertEraseResize) {
    Life::reset();
    {
        SmallVector<Life, 2> v;
        v.emplace_back(1);
        v.emplace_back(3);
        v.insert(v.begin() + 1, Life(2));  // middle, grows
        v.insert(v.begin(), Life(0));      // front
        v.insert(v.end(), Life(4));        // back
        CHECK(valuesOf(v) == (std::vector<long>{0, 1, 2, 3, 4}));
        v.insert(v.begin() + 2, 3, Life(9));
        CHECK(valuesOf(v) == (std::vector<long>{0, 1, 9, 9, 9, 2, 3, 4}));
        const std::vector<Life> extra = [] {
            std::vector<Life> e;
            e.emplace_back(7);
            e.emplace_back(8);
            return e;
        }();
        v.insert(v.begin() + 1, extra.begin(), extra.end());
        CHECK(valuesOf(v) == (std::vector<long>{0, 7, 8, 1, 9, 9, 9, 2, 3, 4}));
        v.erase(v.begin() + 4, v.begin() + 7);
        CHECK(valuesOf(v) == (std::vector<long>{0, 7, 8, 1, 2, 3, 4}));
        v.erase(v.begin());
        CHECK(valuesOf(v) == (std::vector<long>{7, 8, 1, 2, 3, 4}));
        v.eraseUnordered(0); // last element moves into slot 0
        CHECK(valuesOf(v) == (std::vector<long>{4, 8, 1, 2, 3}));
        v.resize(7, Life(5));
        CHECK(valuesOf(v) == (std::vector<long>{4, 8, 1, 2, 3, 5, 5}));
        v.resize(2);
        CHECK(valuesOf(v) == (std::vector<long>{4, 8}));
        v.resize(3);
        CHECK_EQ(v.back().value(), 0L); // value-initialised
        v.assign(4, Life(6));
        CHECK(valuesOf(v) == (std::vector<long>{6, 6, 6, 6}));
        v = {Life(1), Life(2)};
        CHECK(valuesOf(v) == (std::vector<long>{1, 2}));
        CHECK_EQ(Life::alive.load(), 2L + 2L); // v + extra
    }
    CHECK(Life::balanced());

    SmallVector<int, 4> ints = {1, 2, 3};
    ints.insert(ints.begin() + 1, {10, 11});
    CHECK(ints == (SmallVector<int, 4>{1, 10, 11, 2, 3}));
    CHECK(*ints.rbegin() == 3);
    CHECK_EQ(ints.at(1), 10);
}

CYSOKL_TEST(SmallVector_SelfAliasingGrowth) {
    Life::reset();
    {
        SmallVector<Life, 2> v;
        v.emplace_back(41);
        v.emplace_back(42);
        v.push_back(v[0]); // at capacity: the argument lives in the buffer being reallocated
        v.push_back(v.back());
        CHECK(valuesOf(v) == (std::vector<long>{41, 42, 41, 41}));
        v.insert(v.begin(), v[1]); // inserting a copy of an element of the vector
        CHECK(valuesOf(v) == (std::vector<long>{42, 41, 42, 41, 41}));
        v.resize(v.capacity() + 3, v[0]);
        CHECK_EQ(v.back().value(), 42L);
    }
    CHECK(Life::balanced());
}

CYSOKL_TEST(SmallVector_CopyMoveSwapAcrossStorage) {
    Life::reset();
    {
        SmallVector<Life, 3> small;
        small.emplace_back(1);
        SmallVector<Life, 3> big;
        for (long i = 0; i < 10; ++i) {
            big.emplace_back(i);
        }
        SmallVector<Life, 3> copyBig = big;
        CHECK(valuesOf(copyBig) == valuesOf(big));

        const Life* heapBuffer = big.data();
        SmallVector<Life, 3> movedBig = std::move(big); // steals the heap buffer
        CHECK(movedBig.data() == heapBuffer && big.empty() && big.isInline());
        SmallVector<Life, 3> movedSmall = std::move(small); // element-wise
        CHECK(movedSmall.size() == 1 && movedSmall.isInline() && small.empty());

        swap(movedSmall, movedBig); // inline <-> heap
        CHECK(movedSmall.size() == 10 && movedBig.size() == 1);
        CHECK(valuesOf(movedBig) == (std::vector<long>{1}));
        movedSmall.swap(copyBig); // heap <-> heap
        CHECK(movedSmall.size() == 10 && copyBig.size() == 10);

        copyBig = movedBig; // copy-assign heap <- inline
        CHECK(valuesOf(copyBig) == (std::vector<long>{1}));
        movedBig = std::move(movedSmall); // move-assign inline <- heap
        CHECK_EQ(movedBig.size(), usize{10});
        const auto& alias = movedBig;
        movedBig = alias; // self copy-assignment
        CHECK_EQ(movedBig.size(), usize{10});
        CHECK(movedBig == movedBig);
        CHECK(!(movedBig == copyBig));
    }
    CHECK(Life::balanced());
}

CYSOKL_TEST(SmallVector_MoveOnlyAndOverAligned) {
    SmallVector<std::unique_ptr<int>, 2> ptrs;
    for (int i = 0; i < 20; ++i) {
        ptrs.push_back(std::make_unique<int>(i));
    }
    ptrs.erase(ptrs.begin() + 5);
    ptrs.insert(ptrs.begin(), std::make_unique<int>(-1));
    CHECK(*ptrs[0] == -1 && *ptrs[6] == 6 && ptrs.size() == 20);
    SmallVector<std::unique_ptr<int>, 2> taken = std::move(ptrs);
    CHECK(taken.size() == 20 && ptrs.empty());

    SmallVector<Wide, 2> wides;
    CHECK(isPtrAligned(wides.data(), 64));
    for (int i = 0; i < 9; ++i) {
        wides.emplace_back(static_cast<float>(i));
        CHECK(isPtrAligned(wides.data(), 64));
    }
    CHECK_EQ(wides[8].lanes[15], 8.0f);
}

CYSOKL_TEST(SmallVector_StrongExceptionGuarantee) {
#if CYSOKL_HAS_EXCEPTIONS
    Fragile::alive = 0;
    {
        SmallVector<Fragile, 2> v;
        v.emplace_back(1);
        v.emplace_back(2); // full
        Fragile::copiesBeforeThrow = 1; // the second copy during reallocation throws
        bool threw = false;
        try {
            v.emplace_back(3);
        } catch (const std::runtime_error&) {
            threw = true;
        }
        Fragile::copiesBeforeThrow = -1;
        CHECK(threw);
        CHECK(v.isInline() && v.size() == 2); // unchanged
        CHECK(v[0].value == 1 && v[1].value == 2);
        CHECK_EQ(Fragile::alive, 2);
        v.emplace_back(3); // works once copies stop failing
        CHECK(v.size() == 3 && v[2].value == 3 && !v.isInline());
    }
    CHECK_EQ(Fragile::alive, 0);
#else
    CHECK(true);
#endif
}

CYSOKL_TEST(SmallVector_RandomDifferential) {
    Life::reset();
    {
        std::mt19937 rng(20261129);
        SmallVector<Life, 5> v;
        std::vector<long> ref;
        for (usize step = 0; step < 20000 * kStressScale; ++step) {
            const auto op = static_cast<unsigned>(rng() % 10u);
            const long value = static_cast<long>(rng() % 1000u);
            if (op < 3) {
                v.emplace_back(value);
                ref.push_back(value);
            } else if (op == 3 && !ref.empty()) {
                v.pop_back();
                ref.pop_back();
            } else if (op == 4) {
                const usize at = ref.empty() ? 0 : rng() % (ref.size() + 1);
                v.insert(v.begin() + static_cast<isize>(at), Life(value));
                ref.insert(ref.begin() + static_cast<isize>(at), value);
            } else if (op == 5 && !ref.empty()) {
                const usize at = rng() % ref.size();
                v.erase(v.begin() + static_cast<isize>(at));
                ref.erase(ref.begin() + static_cast<isize>(at));
            } else if (op == 6) {
                const usize n = rng() % 12u;
                v.resize(n, Life(value));
                ref.resize(n, value);
            } else if (op == 7 && !ref.empty()) {
                const usize a = rng() % ref.size();
                const usize b = a + rng() % (ref.size() - a + 1);
                v.erase(v.begin() + static_cast<isize>(a), v.begin() + static_cast<isize>(b));
                ref.erase(ref.begin() + static_cast<isize>(a), ref.begin() + static_cast<isize>(b));
            } else if (op == 8) {
                SmallVector<Life, 5> copy = v;
                v = std::move(copy);
            } else if (op == 9 && rng() % 8u == 0) {
                v.shrink_to_fit();
            }
            if (valuesOf(v) != ref || Life::alive.load() != static_cast<long>(ref.size())) {
                CHECK(false);
                break;
            }
        }
    }
    CHECK(Life::balanced());
}

// ===================================================================================================
// FixedVector
// ===================================================================================================
CYSOKL_TEST(FixedVector_Capacity) {
    Life::reset();
    {
        FixedVector<Life, 4> v;
        static_assert(FixedVector<Life, 4>::capacity() == 4);
        CHECK(v.tryEmplaceBack(1) != nullptr);
        CHECK(v.tryPushBack(Life(2)));
        v.emplace_back(4);
        v.insert(v.begin() + 2, Life(3));
        CHECK(v.full() && v.remaining() == 0);
        CHECK(valuesOf(v) == (std::vector<long>{1, 2, 3, 4}));
        CHECK(v.tryEmplaceBack(5) == nullptr); // full: refused, no overflow
        CHECK_EQ(Life::alive.load(), 4L);
        FixedVector<Life, 4> copy = v;
        FixedVector<Life, 4> moved = std::move(v);
        CHECK(v.empty() && moved == copy);
        moved.erase(moved.begin() + 1, moved.begin() + 3);
        CHECK(valuesOf(moved) == (std::vector<long>{1, 4}));
        moved.eraseUnordered(0);
        CHECK(valuesOf(moved) == (std::vector<long>{4}));
        moved.resize(3, Life(8));
        CHECK(valuesOf(moved) == (std::vector<long>{4, 8, 8}));
        copy = moved;
        CHECK(copy == moved);
    }
    CHECK(Life::balanced());
    CHECK(runSelf("--death-fixed-overflow") != 0);
    CHECK(runSelf("--death-smallvector-at") != 0);
}

// ===================================================================================================
// RingBuffer
// ===================================================================================================
CYSOKL_TEST(RingBuffer_DequeSemanticsAndGrowth) {
    Life::reset();
    {
        RingBuffer<Life> r(4);
        CHECK(r.capacity() == 4 && r.empty());
        r.emplaceBack(2);
        r.emplaceBack(3);
        r.emplaceFront(1);
        r.emplaceFront(0); // wraps
        CHECK(r.full());
        CHECK(valuesOf(r) == (std::vector<long>{0, 1, 2, 3}));
        r.popFront();
        r.emplaceBack(4); // physically wrapped now
        r.emplaceBack(5); // grows while wrapped: order must be preserved
        CHECK(r.capacity() == 8);
        CHECK(valuesOf(r) == (std::vector<long>{1, 2, 3, 4, 5}));
        r.emplaceFront(r.back()); // self-aliasing
        CHECK_EQ(r.front().value(), 5L);
        r.popBack();
        Life out;
        CHECK(r.tryPopFront(out) && out.value() == 5);
        CHECK(valuesOf(r) == (std::vector<long>{1, 2, 3, 4}));
        RingBuffer<Life> copy = r;
        RingBuffer<Life> moved = std::move(r);
        CHECK(valuesOf(copy) == valuesOf(moved) && r.empty());
        auto it = moved.begin();
        it += 2;
        CHECK(it->value() == 3 && (moved.end() - moved.begin()) == 4);
        moved.clear();
        CHECK(moved.empty() && moved.capacity() == 8);
    }
    CHECK(Life::balanced());

    // Full buffer: growth path for both ends with aliasing.
    RingBuffer<std::string> s(2);
    s.pushBack("a");
    s.pushBack("b");
    s.pushBack(s.front());
    s.pushFront(s.back());
    CHECK(s.size() == 4 && s[0] == "a" && s[1] == "a" && s[2] == "b" && s[3] == "a");
}

CYSOKL_TEST(RingBuffer_OverwriteHistory) {
    RingBuffer<int> history(4);
    for (int i = 0; i < 10; ++i) {
        history.pushBackOverwrite(i);
    }
    CHECK(history.size() == 4 && history.capacity() == 4);
    CHECK(history[0] == 6 && history[3] == 9);
    history.pushBackOverwrite(history.front()); // aliasing the element being dropped
    CHECK(history[0] == 7 && history[3] == 6);
}

CYSOKL_TEST(RingBuffer_RandomDifferential) {
    Life::reset();
    {
        std::mt19937 rng(77);
        RingBuffer<Life> r;
        std::deque<long> ref;
        for (usize step = 0; step < 20000 * kStressScale; ++step) {
            const auto op = static_cast<unsigned>(rng() % 6u);
            const long value = static_cast<long>(rng() % 1000u);
            if (op == 0 || op == 1) {
                r.emplaceBack(value);
                ref.push_back(value);
            } else if (op == 2) {
                r.emplaceFront(value);
                ref.push_front(value);
            } else if (op == 3 && !ref.empty()) {
                r.popFront();
                ref.pop_front();
            } else if (op == 4 && !ref.empty()) {
                r.popBack();
                ref.pop_back();
            } else if (op == 5 && !ref.empty()) {
                const usize i = rng() % ref.size();
                if (r[i].value() != ref[i]) {
                    CHECK(false);
                    break;
                }
            }
            if (r.size() != ref.size() || Life::alive.load() != static_cast<long>(ref.size()) ||
                (!ref.empty() && (r.front().value() != ref.front() || r.back().value() != ref.back()))) {
                CHECK(false);
                break;
            }
        }
        const std::vector<long> expected(ref.begin(), ref.end());
        CHECK(valuesOf(r) == expected);
    }
    CHECK(Life::balanced());
}

// ===================================================================================================
// SpscRingBuffer
// ===================================================================================================
CYSOKL_TEST(Spsc_LayoutAvoidsFalseSharing) {
    using Queue = SpscRingBuffer<u64>;
    static_assert(alignof(Queue) == CY_CACHELINE_SIZE);
    static_assert(sizeof(Queue) >= 3 * CY_CACHELINE_SIZE);
    auto* q = new Queue(8); // aligned new (C++17)
    const auto producer = reinterpret_cast<uptr>(q->producerLine());
    const auto consumer = reinterpret_cast<uptr>(q->consumerLine());
    CHECK(isPtrAligned(q, CY_CACHELINE_SIZE));
    CHECK(producer % CY_CACHELINE_SIZE == 0 && consumer % CY_CACHELINE_SIZE == 0);
    CHECK((consumer > producer ? consumer - producer : producer - consumer) >= CY_CACHELINE_SIZE);
    delete q;
}

CYSOKL_TEST(Spsc_SingleThreadSemantics) {
    Life::reset();
    {
        SpscRingBuffer<Life> q(3); // rounded up to 4
        CHECK(q.capacity() == 4 && q.emptyApprox());
        CHECK(q.front() == nullptr);
        for (long i = 0; i < 4; ++i) {
            CHECK(q.tryEmplace(i));
        }
        CHECK(!q.tryEmplace(99)); // full
        CHECK_EQ(q.sizeApprox(), usize{4});
        Life out;
        CHECK(q.tryPop(out) && out.value() == 0);
        Life* f = q.front();
        REQUIRE(f != nullptr);
        CHECK_EQ(f->value(), 1L);
        q.popFront();
        CHECK(q.tryPush(Life(4)));
        CHECK(q.tryPush(Life(5))); // wraps around the slot array
        CHECK_EQ(q.sizeApprox(), usize{4});
        // 4 elements remain: the destructor must destroy them.
    }
    CHECK(Life::balanced());
}

CYSOKL_TEST(Spsc_ProducerConsumerStress) {
    const u64 count = 1'000'000ull * kStressScale;
    SpscRingBuffer<u64> q(1024);
    std::atomic<bool> orderOk{true};
    u64 consumedSum = 0;
    std::thread consumer([&] {
        u64 expected = 0;
        u64 value = 0;
        while (expected < count) {
            if (q.tryPop(value)) {
                if (value != expected) {
                    orderOk.store(false);
                }
                consumedSum += value;
                ++expected;
            } else {
                cpuRelax();
            }
        }
    });
    std::thread producer([&] {
        for (u64 i = 0; i < count;) {
            if (q.tryPush(i)) {
                ++i;
            } else {
                cpuRelax();
            }
        }
    });
    producer.join();
    consumer.join();
    CHECK(orderOk.load());
    CHECK_EQ(consumedSum, count * (count - 1) / 2);
    CHECK(q.emptyApprox());
}

CYSOKL_TEST(Spsc_NonTrivialStress) {
    Life::reset();
    const long count = 200000L * static_cast<long>(kStressScale);
    {
        SpscRingBuffer<Life> q(64);
        std::atomic<bool> ok{true};
        std::thread consumer([&] {
            long expected = 0;
            while (expected < count) {
                Life* item = q.front();
                if (item == nullptr) {
                    cpuRelax();
                    continue;
                }
                if (item->value() != expected) {
                    ok.store(false);
                }
                q.popFront();
                ++expected;
            }
        });
        for (long i = 0; i < count;) {
            if (q.tryEmplace(i)) {
                ++i;
            } else {
                cpuRelax();
            }
        }
        consumer.join();
        CHECK(ok.load());
        // Leave a few elements inside for the destructor.
        CHECK(q.tryEmplace(1L) && q.tryEmplace(2L));
    }
    CHECK(Life::balanced());
}

// ===================================================================================================
// Bitset
// ===================================================================================================
CYSOKL_TEST(FixedBitset_OpsAndIteration) {
    constexpr FixedBitset<130> constBits = [] {
        FixedBitset<130> b;
        b.set(0).set(63).set(64).set(129);
        return b;
    }();
    static_assert(constBits.count() == 4 && constBits.test(129) && !constBits.test(1));
    static_assert(constBits.findFirstSet() == 0 && constBits.findNextSet(1) == 63 && constBits.findNextSet(65) == 129);
    static_assert(constBits.findNextSet(130) == kNpos && constBits.findFirstClear() == 1);

    FixedBitset<130> b = constBits;
    std::vector<usize> visited;
    for (const usize i : b.setBits()) {
        visited.push_back(i);
    }
    CHECK(visited == (std::vector<usize>{0, 63, 64, 129}));
    std::vector<usize> viaCallback;
    b.forEachSetBit([&](usize i) { viaCallback.push_back(i); });
    CHECK(viaCallback == visited);

    b.setAll();
    CHECK(b.all() && b.count() == 130 && b.findFirstClear() == kNpos);
    CHECK_EQ(b.words()[2], u64{0x3}); // tail bits beyond 130 stay clear
    b.flipAll();
    CHECK(b.none());
    FixedBitset<130> x;
    x.set(5).set(70);
    FixedBitset<130> y;
    y.set(70).set(100);
    CHECK((x & y).count() == 1 && (x | y).count() == 3 && (x ^ y).count() == 2);
    CHECK((~x).count() == 128);
    CHECK((x & y).test(70));
    x.flip(5);
    x.set(6, true);
    x.reset(70);
    CHECK(x.test(6) && !x.test(5) && x.count() == 1);
    FixedBitset<64> exact;
    exact.setAll();
    CHECK(exact.count() == 64 && exact.all());
    FixedBitset<0> zero;
    CHECK(zero.none() && zero.findFirstSet() == kNpos && zero.all());
}

CYSOKL_TEST(DynamicBitset_RandomDifferential) {
    std::mt19937 rng(4242);
    DynamicBitset bits;
    std::vector<bool> ref;
    for (usize step = 0; step < 20000; ++step) {
        const auto op = static_cast<unsigned>(rng() % 8u);
        if (op == 0) {
            const usize n = rng() % 300u;
            const bool v = (rng() & 1u) != 0;
            bits.resize(n, v);
            ref.resize(n, v);
        } else if (op == 1) {
            const bool v = (rng() & 1u) != 0;
            bits.pushBack(v);
            ref.push_back(v);
        } else if (!ref.empty() && op <= 4) {
            const usize i = rng() % ref.size();
            if (op == 2) {
                bits.set(i);
                ref[i] = true;
            } else if (op == 3) {
                bits.reset(i);
                ref[i] = false;
            } else {
                bits.flip(i);
                ref[i] = !ref[i];
            }
        } else if (op == 5) {
            bits.flipAll();
            ref.flip();
        }
        // Full comparison every few steps.
        if (step % 16 == 0) {
            usize expectedCount = 0;
            std::vector<usize> expectedSet;
            for (usize i = 0; i < ref.size(); ++i) {
                if (ref[i]) {
                    ++expectedCount;
                    expectedSet.push_back(i);
                }
            }
            std::vector<usize> gotSet;
            for (const usize i : bits.setBits()) {
                gotSet.push_back(i);
            }
            usize firstClear = kNpos;
            for (usize i = 0; i < ref.size(); ++i) {
                if (!ref[i]) {
                    firstClear = i;
                    break;
                }
            }
            if (bits.size() != ref.size() || bits.count() != expectedCount || gotSet != expectedSet ||
                bits.findFirstClear() != firstClear) {
                CHECK(false);
                break;
            }
        }
    }
    DynamicBitset a(100);
    DynamicBitset b(100, true);
    a.set(3).set(99);
    CHECK((a & b).count() == 2 && (a | b).count() == 100 && (a ^ b).count() == 98);
    CHECK(DynamicBitset(10, true) == ~DynamicBitset(10));
    DynamicBitset small(128, true);
    CHECK(small.count() == 128 && small.wordCount() == 2);
}

int main(int argc, char** argv) {
    if (argc > 1) {
#if CYSOKL_COMPILER_MSVC_ABI
        _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#endif
        setAssertHandler([](const AssertInfo&, void*) { return AssertAction::Continue; });
        if (std::strcmp(argv[1], "--death-fixed-overflow") == 0) {
            FixedVector<int, 2> v;
            v.push_back(1);
            v.push_back(2);
            v.push_back(3); // must abort, never write out of bounds
            return 0;
        }
        if (std::strcmp(argv[1], "--death-smallvector-at") == 0) {
            SmallVector<int, 2> v = {1, 2};
            const int x = v.at(2); // must abort in every build
            CY_UNUSED(x);
            return 0;
        }
    }
    gSelfPath = argv[0];
    return cysokl::test::runAll("containers", argc, argv);
}
