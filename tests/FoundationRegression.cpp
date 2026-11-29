// CySokl - FoundationRegression.cpp
// Jalon 4: allocator interface and allocator-aware containers, Vector, HashMap / HashSet, TypeId,
// SlotMap, RefCounted / IntrusivePtr, SpinLock, FixedString, UTF transcoding, checked numerics,
// deterministic random generators and build tiers.
//
// Containers are exercised with a non-trivial element that owns heap memory (ASan catches double
// destruction / leaks) and through an allocator that verifies every size and alignment handed
// back to it. Randomized differential tests run against the standard library.
//
// Copyright (c) 2026 MrMybal CyberAlien - MIT License
#include "cysokl/containers/Bitset.h"
#include "cysokl/containers/HashMap.h"
#include "cysokl/containers/RingBuffer.h"
#include "cysokl/containers/SlotMap.h"
#include "cysokl/containers/SmallVector.h"
#include "cysokl/containers/Vector.h"
#include "cysokl/hash/Hasher.h"
#include "cysokl/hash/Name.h"
#include "cysokl/memory/Allocator.h"
#include "cysokl/memory/RefCounted.h"
#include "cysokl/text/FixedString.h"
#include "cysokl/text/Utf.h"
#include "cysokl/thread/SpinLock.h"
#include "cysokl/types/HandlePool.h"
#include "cysokl/types/Numeric.h"
#include "cysokl/types/Random.h"
#include "cysokl/types/TypeId.h"
#include "cysokl/types/Uuid.h"

#include "TestHarness.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <memory>
#include <random>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

using namespace cysokl;

// ===================================================================================================
// Helpers
// ===================================================================================================
namespace typeid_test {
struct Position {
    float x, y, z;
};
struct Velocity {
    float x, y, z;
};
enum class Mode : u8 { Idle, Run };
template <typename T>
struct Box {
    T value;
};
struct Stable {
    int id;
};
} // namespace typeid_test

CY_STABLE_TYPE_NAME(typeid_test::Stable, "Test.Stable");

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

/// Non-trivial element with global lifetime accounting. Owns heap memory so that ASan reports
/// any double destruction, leak or use-after-destroy.
struct Life {
    static inline std::atomic<long> alive{0};
    static inline std::atomic<long> constructions{0};
    static inline std::atomic<long> destructions{0};

    std::unique_ptr<long> payload;

    Life() : payload(std::make_unique<long>(0)) { born(); }
    explicit Life(long v) : payload(std::make_unique<long>(v)) { born(); }
    Life(const Life& o) : payload(std::make_unique<long>(o.value())) { born(); }
    Life(Life&& o) noexcept : payload(std::move(o.payload)) { born(); }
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
    }
    static bool balanced() { return alive.load() == 0 && constructions.load() == destructions.load(); }

private:
    static void born() {
        alive.fetch_add(1, std::memory_order_relaxed);
        constructions.fetch_add(1, std::memory_order_relaxed);
    }
};

/// Allocator that checks the contract of the interface: every block is freed exactly once, with
/// the size and alignment it was allocated with.
class TrackingAllocator final : public Allocator {
public:
    void* allocate(usize size, usize alignment) noexcept override {
        void* ptr = alignedAlloc(size, alignment);
        if (ptr != nullptr) {
            live_[ptr] = Block{size, alignment};
            liveBytes += size;
            ++allocations;
            if (!isPtrAligned(ptr, alignment)) {
                ++errors;
            }
        }
        return ptr;
    }
    void deallocate(void* ptr, usize size, usize alignment) noexcept override {
        if (ptr == nullptr) {
            return;
        }
        const auto it = live_.find(ptr);
        if (it == live_.end()) {
            ++errors; // unknown or already freed block
            return;
        }
        if (it->second.size != size || it->second.alignment != alignment) {
            ++errors; // the container lied about the block
        }
        liveBytes -= it->second.size;
        live_.erase(it);
        ++frees;
        alignedFree(ptr);
    }
    const char* name() const noexcept override { return "Tracking"; }

    [[nodiscard]] usize liveBlocks() const { return live_.size(); }
    [[nodiscard]] bool clean() const { return live_.empty() && errors == 0 && liveBytes == 0 && allocations == frees; }

    usize liveBytes = 0;
    usize allocations = 0;
    usize frees = 0;
    usize errors = 0;

private:
    struct Block {
        usize size;
        usize alignment;
    };
    std::unordered_map<void*, Block> live_;
};

template <typename T>
using TrackedVector = Vector<T, AllocatorRef>;

} // namespace

// ===================================================================================================
// Build tier
// ===================================================================================================
CYSOKL_TEST(BuildTierIsExclusive) {
    static_assert(CYSOKL_BUILD_DEBUG + CYSOKL_BUILD_DEVELOPMENT + CYSOKL_BUILD_SHIPPING == 1);
    static_assert(CYSOKL_BUILD_DEBUG == CYSOKL_DEBUG);
    const std::string tier = CYSOKL_BUILD_TIER_NAME;
    CHECK(tier == "Debug" || tier == "Development" || tier == "Shipping");
    CHECK_EQ(tier == "Debug", CYSOKL_DEBUG != 0);
#if CYSOKL_BUILD_SHIPPING
    static_assert(!CYSOKL_ENABLE_ENSURES);
#else
    static_assert(CYSOKL_ENABLE_ENSURES);
#endif
    int evaluations = 0;
    CHECK(CY_ENSURE(++evaluations == 1)); // evaluated exactly once in every tier
    CHECK_EQ(evaluations, 1);
}

// ===================================================================================================
// Allocator interface
// ===================================================================================================
CYSOKL_TEST(AllocatorPoliciesAreFreeOrOnePointer) {
    static_assert(std::is_empty_v<GlobalAllocator>);
    static_assert(sizeof(AllocatorRef) == sizeof(void*));
    static_assert(sizeof(Vector<int>) == 3 * sizeof(void*));
    static_assert(sizeof(Vector<int, AllocatorRef>) == 4 * sizeof(void*));
    static_assert(sizeof(SmallVector<int, 4>) == 3 * sizeof(void*) + 4 * sizeof(int));
    static_assert(sizeof(RingBuffer<int>) == 4 * sizeof(void*));
    static_assert(sizeof(HashMap<int, int>) == 4 * sizeof(void*));
    static_assert(std::is_same_v<Vector<int>, SmallVector<int, 0, GlobalAllocator>>);
    static_assert(std::is_same_v<DynamicBitset, BasicDynamicBitset<GlobalAllocator>>);
    CHECK(GlobalAllocator() == GlobalAllocator());
}

CYSOKL_TEST(DefaultAllocatorRoutesToAlignedAlloc) {
    Allocator& heap = defaultAllocator();
    CHECK(&heap == &defaultAllocator());
    CHECK(std::string(heap.name()) == "CySokl.Global");
    CHECK(heap.allocate(0, 16) == nullptr);

    void* block = heap.allocate(100, 64);
    REQUIRE(block != nullptr);
    CHECK(isPtrAligned(block, 64));
    std::memset(block, 0x5A, 100);

    // Default reallocate: allocate + copy + free, growing then shrinking.
    auto* grown = static_cast<unsigned char*>(heap.reallocate(block, 100, 4000, 64));
    REQUIRE(grown != nullptr);
    bool preserved = true;
    for (usize i = 0; i < 100; ++i) {
        preserved = preserved && grown[i] == 0x5A;
    }
    CHECK(preserved);
    auto* shrunk = static_cast<unsigned char*>(heap.reallocate(grown, 4000, 10, 64));
    REQUIRE(shrunk != nullptr);
    CHECK(shrunk[0] == 0x5A && shrunk[9] == 0x5A);
    CHECK(heap.reallocate(shrunk, 10, 0, 64) == nullptr); // size 0 frees
    void* fromNull = heap.reallocate(nullptr, 0, 32, 16);
    CHECK(fromNull != nullptr);
    heap.deallocate(fromNull, 32, 16);
    heap.deallocate(nullptr, 0, 16);

    AllocatorRef byDefault;
    CHECK(&byDefault.get() == &heap);
    CHECK(byDefault == AllocatorRef(heap));
}

CYSOKL_TEST(AllocatorNewAndDelete) {
    Life::reset();
    TrackingAllocator tracker;
    {
        Life* one = allocatorNew<Life>(tracker, 42L);
        REQUIRE(one != nullptr);
        CHECK_EQ(one->value(), 42L);
        CHECK_EQ(tracker.liveBlocks(), usize{1});
        CHECK_EQ(tracker.liveBytes, sizeof(Life));
        allocatorDelete(tracker, one);

        AllocatorRef ref(tracker);
        const Life* two = allocatorNew<Life>(ref, 7L);
        REQUIRE(two != nullptr);
        allocatorDelete(ref, two);
        allocatorDelete(ref, static_cast<Life*>(nullptr));
    }
    CHECK(tracker.clean());
    CHECK_EQ(tracker.allocations, usize{2});
    CHECK(Life::balanced());
}

CYSOKL_TEST(ContainersReturnEveryBlockWithItsSize) {
    Life::reset();
    TrackingAllocator tracker;
    {
        TrackedVector<Life> vector(tracker);
        for (long i = 0; i < 300; ++i) {
            vector.emplace_back(i);
        }
        vector.shrink_to_fit();
        CHECK_EQ(vector.capacity(), usize{300});

        SmallVector<Life, 4, AllocatorRef> small(tracker);
        for (long i = 0; i < 3; ++i) {
            small.emplace_back(i);
        }
        CHECK_EQ(tracker.liveBlocks(), usize{1}); // `small` is still inline
        small.emplace_back(3L);
        small.emplace_back(4L);
        CHECK_EQ(tracker.liveBlocks(), usize{2});

        RingBuffer<Life, AllocatorRef> ring(tracker);
        for (long i = 0; i < 100; ++i) {
            ring.emplaceBack(i);
            ring.emplaceFront(-i);
        }
        RingBuffer<Life, AllocatorRef> ringCopy(ring);
        CHECK(ringCopy.allocator() == ring.allocator());
        CHECK_EQ(ringCopy.size(), ring.size());

        SpscRingBuffer<Life, AllocatorRef> queue(64, tracker);
        CHECK(queue.tryEmplace(1L));
        CHECK(queue.tryEmplace(2L));

        BasicDynamicBitset<AllocatorRef> bits(1000, false, tracker);
        bits.set(999);
        CHECK_EQ(bits.findFirstSet(), usize{999});

        HandlePool<GenHandle<struct TrackedTag>, AllocatorRef> pool(tracker);
        for (int i = 0; i < 100; ++i) {
            CHECK(pool.allocate().isValid());
        }

        HashMap<u64, Life, Hasher, EqualTo, AllocatorRef> map(tracker);
        for (u64 i = 0; i < 500; ++i) {
            map.insert(i, Life(static_cast<long>(i)));
        }
        HashSet<u64, Hasher, EqualTo, AllocatorRef> set(tracker);
        for (u64 i = 0; i < 500; ++i) {
            set.insert(i * 3);
        }

        SlotMap<GenHandle<struct TrackedSlotTag>, Life, AllocatorRef> slots(tracker);
        for (long i = 0; i < 200; ++i) {
            CHECK(slots.emplace(i).isValid());
        }
        CHECK(tracker.liveBlocks() >= 10);
        CHECK_EQ(tracker.errors, usize{0});
    }
    CHECK(tracker.clean());
    CHECK(Life::balanced());
}

CYSOKL_TEST(MovesTransferTheAllocatorCopyAssignKeepsIt) {
    Life::reset();
    TrackingAllocator first;
    TrackingAllocator second;
    {
        TrackedVector<Life> a(first);
        for (long i = 0; i < 50; ++i) {
            a.emplace_back(i);
        }
        const Life* buffer = a.data();
        const usize firstBlocks = first.liveBlocks();

        // Move construction: same buffer, same allocator, nothing copied.
        TrackedVector<Life> b(std::move(a));
        CHECK(b.data() == buffer);
        CHECK(&b.allocator().get() == &first);
        CHECK(a.empty());
        CHECK_EQ(first.liveBlocks(), firstBlocks);

        // Move assignment into a vector of another allocator: the buffer travels with its
        // allocator, the destination's old buffer goes back to the allocator that served it.
        TrackedVector<Life> c(second);
        for (long i = 0; i < 20; ++i) {
            c.emplace_back(-i);
        }
        CHECK_EQ(second.liveBlocks(), usize{1});
        c = std::move(b);
        CHECK(c.data() == buffer);
        CHECK(&c.allocator().get() == &first);
        CHECK_EQ(second.liveBlocks(), usize{0});
        CHECK_EQ(c.size(), usize{50});
        CHECK_EQ(c[49].value(), 49L);

        // Copy assignment keeps the destination's allocator.
        TrackedVector<Life> d(second);
        d = c;
        CHECK(&d.allocator().get() == &second);
        CHECK(d == c);
        CHECK(d.data() != c.data());
        CHECK_EQ(second.liveBlocks(), usize{1});

        // Copy construction copies the allocator; the explicit form chooses another one.
        TrackedVector<Life> e(c);
        CHECK(&e.allocator().get() == &first);
        TrackedVector<Life> f(c, AllocatorRef(second));
        CHECK(&f.allocator().get() == &second);
        CHECK(f == c);

        // Swap exchanges buffers and allocators.
        const Life* dBuffer = d.data();
        c.swap(d);
        CHECK(c.data() == dBuffer && &c.allocator().get() == &second);
        CHECK(d.data() == buffer && &d.allocator().get() == &first);

        // Inline elements cross allocators element by element; the allocator still follows.
        SmallVector<Life, 8, AllocatorRef> inlineSource(first);
        inlineSource.emplace_back(1L);
        inlineSource.emplace_back(2L);
        SmallVector<Life, 8, AllocatorRef> heapDestination(second);
        for (long i = 0; i < 40; ++i) {
            heapDestination.emplace_back(i);
        }
        CHECK(!heapDestination.isInline());
        heapDestination = std::move(inlineSource);
        CHECK(heapDestination.isInline());
        CHECK(&heapDestination.allocator().get() == &first);
        CHECK_EQ(heapDestination.size(), usize{2});
        CHECK_EQ(heapDestination[1].value(), 2L);
        heapDestination.reserve(100); // grows from the adopted allocator
        CHECK(first.errors == 0 && second.errors == 0);

        // Hash map and ring buffer follow the same rules.
        HashMap<int, Life, Hasher, EqualTo, AllocatorRef> mapA(first);
        mapA.insert(1, Life(10L));
        HashMap<int, Life, Hasher, EqualTo, AllocatorRef> mapB(second);
        mapB.insert(2, Life(20L));
        mapB = std::move(mapA);
        CHECK(&mapB.allocator().get() == &first);
        CHECK(mapB.contains(1) && !mapB.contains(2));
        HashMap<int, Life, Hasher, EqualTo, AllocatorRef> mapC(second);
        mapC = mapB;
        CHECK(&mapC.allocator().get() == &second);
        CHECK(mapC == mapB);

        RingBuffer<Life, AllocatorRef> ringA(first);
        ringA.emplaceBack(1L);
        RingBuffer<Life, AllocatorRef> ringB(second);
        ringB.emplaceBack(2L);
        ringB = ringA;
        CHECK(&ringB.allocator().get() == &second);
        ringB = std::move(ringA);
        CHECK(&ringB.allocator().get() == &first);
        CHECK_EQ(ringB.front().value(), 1L);
    }
    CHECK(first.clean());
    CHECK(second.clean());
    CHECK(Life::balanced());
}

// ===================================================================================================
// Vector (SmallVector with no inline storage)
// ===================================================================================================
CYSOKL_TEST(VectorBasicsAndEmptyStates) {
    Life::reset();
    {
        Vector<Life> v;
        CHECK(v.empty() && v.capacity() == 0 && v.data() == nullptr);
        CHECK(v.isInline()); // no heap block yet
        v.shrink_to_fit();
        v.clear();
        CHECK(v.begin() == v.end());

        v.emplace_back(1L);
        CHECK(!v.isInline());
        CHECK_EQ(v.capacity(), usize{4});
        v.insert(v.begin(), Life(0L));
        v.push_back(Life(2L));
        CHECK_EQ(v.size(), usize{3});
        CHECK(v[0].value() == 0 && v[1].value() == 1 && v[2].value() == 2);

        v.clear();
        v.shrink_to_fit(); // back to the empty, block-free state
        CHECK(v.capacity() == 0 && v.data() == nullptr && v.isInline());

        Vector<Life> filled(5, Life(9L));
        Vector<Life> moved(std::move(filled));
        CHECK(filled.empty() && filled.data() == nullptr);
        CHECK_EQ(moved.size(), usize{5});
        Vector<Life> copy = moved;
        CHECK(copy == moved);
        copy.eraseUnordered(0);
        CHECK(!(copy == moved));
        const Vector<int> ints = {1, 2, 3};
        CHECK_EQ(ints.at(2), 3);
    }
    CHECK(Life::balanced());
}

CYSOKL_TEST(VectorDifferentialAgainstStdVector) {
    Life::reset();
    TrackingAllocator tracker;
    {
        TrackedVector<Life> mine(tracker);
        std::vector<long> reference;
        std::mt19937 rng(20261129u);
        const usize steps = 20000 * kStressScale;
        for (usize step = 0; step < steps; ++step) {
            const u32 op = static_cast<u32>(rng() % 100u);
            const long value = static_cast<long>(rng() % 100000u);
            if (op < 45) {
                mine.emplace_back(value);
                reference.push_back(value);
            } else if (op < 60 && !reference.empty()) {
                mine.pop_back();
                reference.pop_back();
            } else if (op < 72) {
                const usize at = reference.empty() ? 0 : rng() % (reference.size() + 1);
                mine.insert(mine.begin() + static_cast<isize>(at), Life(value));
                reference.insert(reference.begin() + static_cast<isize>(at), value);
            } else if (op < 84 && !reference.empty()) {
                const usize at = rng() % reference.size();
                mine.erase(mine.begin() + static_cast<isize>(at));
                reference.erase(reference.begin() + static_cast<isize>(at));
            } else if (op < 90 && !reference.empty()) {
                const usize at = rng() % reference.size();
                mine.eraseUnordered(at);
                reference[at] = reference.back();
                reference.pop_back();
            } else if (op < 94) {
                const usize count = rng() % 64u;
                mine.resize(count, Life(value));
                reference.resize(count, value);
            } else if (op < 97) {
                mine.shrink_to_fit();
                CHECK_EQ(mine.capacity(), mine.size());
            } else if (op < 99) {
                TrackedVector<Life> copy(mine);
                TrackedVector<Life> moved(std::move(mine));
                mine = std::move(copy);
                CHECK(mine == moved);
            } else if (rng() % 8u == 0) {
                mine.clear();
                reference.clear();
            }
            if (mine.size() != reference.size()) {
                CHECK_EQ(mine.size(), reference.size());
                break;
            }
            if (step % 512 == 0) {
                bool same = true;
                for (usize i = 0; i < reference.size(); ++i) {
                    same = same && mine[i].value() == reference[i];
                }
                CHECK(same);
                CHECK_EQ(Life::alive.load(), static_cast<long>(mine.size()));
            }
        }
        CHECK_EQ(tracker.errors, usize{0});
    }
    CHECK(tracker.clean());
    CHECK(Life::balanced());
}

// ===================================================================================================
// Hasher
// ===================================================================================================
CYSOKL_TEST(HashOfIsConsistentAcrossEquivalentKeys) {
    // Strings: every spelling of the same characters hashes alike (heterogeneous lookup).
    const std::string owned = "material/rock";
    const std::string_view view = owned;
    const char* cstr = owned.c_str();
    CHECK_EQ(hashOf(owned), hashOf(view));
    CHECK_EQ(hashOf(owned), hashOf(cstr));
    CHECK_EQ(hashOf(owned), hashOf("material/rock"));
    CHECK_EQ(hashOf(owned), xxh64(view));
    CHECK_EQ(hashOf(FixedString<31>("material/rock")), hashOf(view));
    static_assert(hashOf(std::string_view("abc")) == 0x44BC2CF5AD770999ull);

    // Numbers.
    static_assert(hashOf(42) == 42u);
    static_assert(hashOf(u8{7}) == hashOf(u64{7}));
    static_assert(hashOf(true) == 1u);
    static_assert(hashOf(typeid_test::Mode::Run) == 1u);
    static_assert(hashOf(0.0f) == hashOf(-0.0f));
    static_assert(hashOf(0.0) == hashOf(-0.0));
    static_assert(hashOf(1.5f) != hashOf(2.5f));
    CHECK_EQ(hashOf(i32{-1}), hashOf(i64{-1}));

    // Types with a hash() member, and pointers.
    const Name name("Hasher.Name");
    CHECK_EQ(hashOf(name), name.hash());
    const Uuid id = Uuid::generateV5(Uuid::kNamespaceUrl, "hasher");
    CHECK_EQ(hashOf(id), id.hash());
    const auto handle = GenHandle<struct HashTag>::make(5, 3);
    CHECK_EQ(hashOf(handle), handle.hash());
    CHECK_EQ(std::hash<GenHandle<struct HashTag>>()(handle), static_cast<std::size_t>(handle.hash()));
    CHECK(GenHandle<struct HashTag>::make(5, 3).hash() != GenHandle<struct HashTag>::make(6, 3).hash());
    int object = 0;
    int other = 0;
    CHECK_EQ(hashOf(&object), static_cast<u64>(reinterpret_cast<uptr>(&object)));
    CHECK(hashOf(&object) != hashOf(&other));

    // std::hash fallback.
    const std::thread::id self = std::this_thread::get_id();
    CHECK_EQ(hashOf(self), static_cast<u64>(std::hash<std::thread::id>()(self)));

    // Composite keys are order-dependent.
    static_assert(hashOfAll(1, 2, 3) != hashOfAll(3, 2, 1));
    static_assert(hashOfAll(1, 2) != hashOfAll(1, 2, 0));
    CHECK_EQ(hashOfAll(name, 4, "lod"), hashOfAll(name, 4, std::string_view("lod")));

    CHECK(Hasher()(owned) == hashOf(owned));
    CHECK(EqualTo()(owned, "material/rock"));
    CHECK(!EqualTo()(1, 2));

    // C strings are keys by text, like they hash: two buffers with the same characters are equal.
    const char bufferA[] = "same text";
    const char bufferB[] = "same text";
    const char* a = bufferA;
    const char* b = bufferB;
    CHECK(a != b);
    CHECK(EqualTo()(a, b));
    CHECK(!EqualTo()(a, "other text"));
    HashMap<const char*, int> byCString;
    byCString.insert(a, 1);
    CHECK(!byCString.insert(b, 2).inserted);
    CHECK_EQ(byCString.at(b), 1);
    CHECK(byCString.contains(std::string_view("same text")) && !byCString.contains("same"));
}

// ===================================================================================================
// HashMap / HashSet
// ===================================================================================================
CYSOKL_TEST(HashMapBasics) {
    Life::reset();
    {
        HashMap<int, Life> map;
        CHECK(map.empty() && map.capacity() == 0);
        CHECK(map.find(1) == nullptr);
        CHECK(!map.contains(1));
        CHECK(!map.erase(1));
        CHECK(map.begin() == map.end());

        auto first = map.insert(1, Life(10L));
        CHECK(first.inserted);
        CHECK_EQ(first.value.value(), 10L);
        CHECK_EQ(map.capacity(), usize{8});

        const auto again = map.insert(1, Life(99L)); // existing value is kept
        CHECK(!again.inserted);
        CHECK_EQ(again.value.value(), 10L);

        const auto replaced = map.insertOrAssign(1, Life(11L));
        CHECK(!replaced.inserted);
        CHECK_EQ(map.at(1).value(), 11L);
        CHECK(map.insertOrAssign(2, Life(20L)).inserted);

        const auto emplaced = map.tryEmplace(3, 30L);
        CHECK(emplaced.inserted && emplaced.value.value() == 30L);
        CHECK(!map.tryEmplace(3, 31L).inserted);

        map[4] = Life(40L); // default-constructs, then assigns
        CHECK_EQ(map[4].value(), 40L);
        CHECK_EQ(map[5].value(), 0L);
        CHECK_EQ(map.size(), usize{5});

        const HashMap<int, Life>& view = map;
        const Life* two = view.find(2);
        REQUIRE(two != nullptr);
        CHECK_EQ(two->value(), 20L);
        CHECK_EQ(view.at(3).value(), 30L);
        CHECK_EQ(view.valueOr(77, Life(-7L)).value(), -7L);
        CHECK_EQ(view.valueOr(2, Life(-7L)).value(), 20L);

        Life taken;
        CHECK(map.take(2, taken));
        CHECK_EQ(taken.value(), 20L);
        CHECK(!map.take(2, taken));
        CHECK(map.erase(1));
        CHECK(!map.contains(1));
        CHECK_EQ(map.size(), usize{3});

        // Iteration: mutable values through the proxy, const keys.
        long sum = 0;
        for (auto [key, value] : map) {
            static_assert(std::is_same_v<decltype(key), const int&>);
            static_assert(std::is_same_v<decltype(value), Life&>);
            sum += value.value();
            value = Life(value.value() + key);
        }
        CHECK_EQ(sum, 30L + 40L + 0L);
        long keys = 0;
        for (auto it = view.begin(); it != view.end(); ++it) {
            static_assert(std::is_same_v<decltype(it->value), const Life&>);
            keys += it->key;
            CHECK_EQ((*it).value.value(), it->value.value());
        }
        CHECK_EQ(keys, 3L + 4L + 5L);
        CHECK_EQ(map.at(3).value(), 33L);
        HashMap<int, Life>::const_iterator converted = map.begin();
        CHECK(converted == view.begin());

        // reserve() avoids rehash: pointers stay valid while inserting up to the reserved count.
        map.clear();
        CHECK(map.empty() && map.capacity() == 8);
        map.reserve(1000);
        const usize reserved = map.capacity();
        CHECK(reserved >= 1000 + 1000 / 3);
        const Life* anchor = &map.insert(-1, Life(1L)).value;
        for (int i = 0; i < 999; ++i) {
            map.insert(i, Life(static_cast<long>(i)));
        }
        CHECK_EQ(map.capacity(), reserved);
        CHECK(map.find(-1) == anchor);

        CHECK_EQ(map.eraseIf([](const int& key, Life&) { return key % 2 == 0; }), usize{500});
        CHECK_EQ(map.size(), usize{500});
        CHECK(!map.contains(10) && map.contains(11) && map.contains(-1));

        const HashMap<std::string, int> literal = {{"one", 1}, {"two", 2}, {"one", 3}};
        CHECK_EQ(literal.size(), usize{2});
        CHECK_EQ(literal.at("one"), 1);
    }
    CHECK(Life::balanced());
}

CYSOKL_TEST(HashMapHeterogeneousLookupAndMoveOnlyValues) {
    HashMap<std::string, std::unique_ptr<int>> map;
    map.insert("alpha", std::make_unique<int>(1));
    std::string key = "beta";
    map.tryEmplace(std::move(key), std::make_unique<int>(2));
    map.tryEmplace(std::string("gamma"), std::make_unique<int>(3));

    // No std::string is built for these lookups.
    const std::string_view view = "beta";
    const std::unique_ptr<int>* beta = map.find(view);
    REQUIRE(beta != nullptr);
    CHECK_EQ(**beta, 2);
    CHECK(map.contains("alpha"));
    CHECK(map.contains(FixedString<15>("gamma")));
    CHECK(!map.contains("delta"));
    CHECK_EQ(*map.at("gamma"), 3);

    // A rejected insertion leaves its arguments untouched.
    auto spare = std::make_unique<int>(99);
    CHECK(!map.insert("alpha", std::move(spare)).inserted);
    CHECK(spare != nullptr);
    std::string spareKey = "alpha";
    CHECK(!map.tryEmplace(std::move(spareKey), nullptr).inserted);
    CHECK(spareKey == "alpha");

    for (int i = 0; i < 200; ++i) {
        map.insert("key" + std::to_string(i), std::make_unique<int>(i)); // several rehashes
    }
    CHECK_EQ(*map.at("key150"), 150);
    CHECK_EQ(*map.at("alpha"), 1);
    CHECK(map.erase(view));
    CHECK(!map.contains("beta"));

    HashMap<std::string, std::unique_ptr<int>> moved = std::move(map);
    CHECK(map.empty());
    CHECK_EQ(moved.size(), usize{202});

    // Name and FixedString keys.
    HashMap<Name, int> byName;
    byName.insert(Name("Bone.Spine"), 3);
    CHECK_EQ(byName.at(Name("Bone.Spine")), 3);
    HashMap<FixedString<15>, int> byFixed;
    byFixed.insert("idle", 1);
    CHECK_EQ(byFixed.at(std::string_view("idle")), 1);
    CHECK(byFixed.contains("idle"));
}

CYSOKL_TEST(HashMapArgumentsMayAliasEntriesDuringGrowth) {
    // The table grows on the insertion below: the value reference points into the old block.
    HashMap<int, std::string> map;
    for (int i = 0; i < 6; ++i) {
        map.insert(i, "value-" + std::to_string(i) + "-long-enough-to-defeat-the-small-string-buffer");
    }
    REQUIRE(map.capacity() == 8); // 6 of 8 slots: the next insertion rehashes
    const std::string expected = map.at(0);
    map.insert(100, map.at(0));
    CHECK_EQ(map.capacity(), usize{16});
    CHECK(map.at(100) == expected);
    CHECK(map.at(0) == expected);

    HashSet<std::string> set;
    for (int i = 0; i < 6; ++i) {
        set.insert("member-" + std::to_string(i) + "-long-enough-to-defeat-the-small-string-buffer");
    }
    REQUIRE(set.capacity() == 8);
    const std::string* member = set.find("member-0-long-enough-to-defeat-the-small-string-buffer");
    REQUIRE(member != nullptr);
    CHECK(!set.insert(*member)); // already present: no growth, no copy
    CHECK_EQ(set.size(), usize{6});
}

namespace {
/// Worst case for an open-addressing table: every key lands on the same slot.
struct CollidingHash {
    u64 operator()(u64) const noexcept { return 42; }
};

template <typename Map>
void runMapDifferential(Map& map, u64 keySpace, usize steps, u32 seed) {
    std::unordered_map<u64, long> reference;
    std::mt19937_64 rng(seed);
    for (usize step = 0; step < steps; ++step) {
        const u64 op = rng() % 100u;
        const u64 key = rng() % keySpace;
        const long value = static_cast<long>(rng() % 1000000u);
        if (op < 40) {
            const auto mine = map.insert(key, Life(value));
            const auto theirs = reference.emplace(key, value);
            if (mine.inserted != theirs.second || mine.value.value() != theirs.first->second) {
                CHECK_EQ(mine.inserted, theirs.second);
                CHECK_EQ(mine.value.value(), theirs.first->second);
                return;
            }
        } else if (op < 52) {
            map.insertOrAssign(key, Life(value));
            reference[key] = value;
        } else if (op < 78) {
            if (map.erase(key) != (reference.erase(key) != 0)) {
                CHECK(false);
                return;
            }
        } else if (op < 96) {
            const Life* mine = map.find(key);
            const auto theirs = reference.find(key);
            if ((mine != nullptr) != (theirs != reference.end()) ||
                (mine != nullptr && mine->value() != theirs->second)) {
                CHECK(false);
                return;
            }
        } else if (op < 97) {
            const u64 residue = rng() % 5u;
            const usize erased = map.eraseIf([residue](const u64& k, Life&) { return k % 5u == residue; });
            usize expected = 0;
            for (auto it = reference.begin(); it != reference.end();) {
                if (it->first % 5u == residue) {
                    it = reference.erase(it);
                    ++expected;
                } else {
                    ++it;
                }
            }
            CHECK_EQ(erased, expected);
        } else if (op < 98) {
            Map copy(map);
            Map moved(std::move(map));
            CHECK(copy == moved);
            map = std::move(copy);
        } else if (op < 99) {
            Life out;
            const auto theirs = reference.find(key);
            const bool taken = map.take(key, out);
            CHECK_EQ(taken, theirs != reference.end());
            if (taken) {
                CHECK_EQ(out.value(), theirs->second);
                reference.erase(theirs);
            }
        } else if (rng() % 16u == 0) {
            map.clear();
            reference.clear();
        }
        if (map.size() != reference.size()) {
            CHECK_EQ(map.size(), reference.size());
            return;
        }
        if (step % 1024 == 0) {
            usize visited = 0;
            bool same = true;
            for (const auto entry : std::as_const(map)) {
                const auto theirs = reference.find(entry.key);
                same = same && theirs != reference.end() && theirs->second == entry.value.value();
                ++visited;
            }
            CHECK(same);
            CHECK_EQ(visited, reference.size());
            CHECK_EQ(Life::alive.load(), static_cast<long>(map.size()));
            CHECK(map.size() <= map.capacity() - map.capacity() / 4); // load factor <= 3/4
        }
    }
}
} // namespace

CYSOKL_TEST(HashMapDifferentialAgainstStdUnorderedMap) {
    Life::reset();
    TrackingAllocator tracker;
    {
        HashMap<u64, Life, Hasher, EqualTo, AllocatorRef> map(tracker);
        runMapDifferential(map, 4000, 60000 * kStressScale, 1u);
        CHECK_EQ(tracker.errors, usize{0});
    }
    CHECK(tracker.clean());
    CHECK(Life::balanced());
}

CYSOKL_TEST(HashMapSmallTablesWrapAround) {
    // 12 keys in a 16-slot table: probe sequences and backward shifts constantly wrap.
    Life::reset();
    {
        HashMap<u64, Life> map;
        runMapDifferential(map, 12, 40000 * kStressScale, 2u);
        CHECK(map.capacity() <= 16);
    }
    CHECK(Life::balanced());
}

CYSOKL_TEST(HashMapSurvivesTotalCollisions) {
    Life::reset();
    {
        HashMap<u64, Life, CollidingHash> map;
        runMapDifferential(map, 96, 12000 * kStressScale, 3u);
    }
    CHECK(Life::balanced());
}

CYSOKL_TEST(HashSetDifferentialAgainstStdUnorderedSet) {
    TrackingAllocator tracker;
    {
        HashSet<std::string, Hasher, EqualTo, AllocatorRef> set(tracker);
        std::unordered_set<std::string> reference;
        std::mt19937 rng(77u);
        const usize steps = 30000 * kStressScale;
        for (usize step = 0; step < steps; ++step) {
            const u32 op = static_cast<u32>(rng() % 100u);
            const std::string key = "entity/" + std::to_string(rng() % 3000u) + "/component";
            const std::string_view view = key;
            if (op < 45) {
                CHECK_EQ(set.insert(key), reference.insert(key).second);
            } else if (op < 55) {
                std::string movable = key;
                CHECK_EQ(set.insert(std::move(movable)), reference.insert(key).second);
            } else if (op < 78) {
                CHECK_EQ(set.erase(view), reference.erase(key) != 0);
            } else if (op < 98) {
                const std::string* found = set.find(view);
                CHECK_EQ(found != nullptr, reference.count(key) != 0);
                CHECK(found == nullptr || *found == key);
            } else if (op < 99) {
                const char digit = static_cast<char>('0' + rng() % 10u);
                const usize erased = set.eraseIf([digit](const std::string& k) { return k[7] == digit; });
                usize expected = 0;
                for (auto it = reference.begin(); it != reference.end();) {
                    if ((*it)[7] == digit) {
                        it = reference.erase(it);
                        ++expected;
                    } else {
                        ++it;
                    }
                }
                CHECK_EQ(erased, expected);
            } else {
                HashSet<std::string, Hasher, EqualTo, AllocatorRef> copy(set);
                CHECK(copy == set);
                set = std::move(copy);
            }
            if (set.size() != reference.size()) {
                CHECK_EQ(set.size(), reference.size());
                break;
            }
        }
        usize visited = 0;
        for (const std::string& key : set) {
            CHECK(reference.count(key) == 1);
            ++visited;
        }
        CHECK_EQ(visited, reference.size());

        const HashSet<int> numbers = {3, 1, 2, 3, 1};
        CHECK_EQ(numbers.size(), usize{3});
        CHECK(numbers.contains(2) && !numbers.contains(4));
        CHECK(numbers == (HashSet<int>{1, 2, 3}));
        CHECK(!(numbers == (HashSet<int>{1, 2, 4})));
    }
    CHECK(tracker.clean());
}

// ===================================================================================================
// TypeId
// ===================================================================================================
CYSOKL_TEST(TypeIdIsCompileTimeAndRttiFree) {
    using namespace typeid_test;
    constexpr TypeId position = typeId<Position>();
    constexpr TypeId velocity = typeId<Velocity>();
    static_assert(position != velocity);
    static_assert(position == typeId<Position>());
    static_assert(typeId<const Position&>() == position);
    static_assert(typeId<Position&&>() == position);
    static_assert(typeId<Position*>() != position);
    static_assert(typeId<Box<int>>() != typeId<Box<float>>());
    static_assert(typeId<int>() != typeId<unsigned>());
    static_assert(position.isValid() && !TypeId().isValid());
    static_assert(typeName<int>() == "int");
    static_assert(typeName<const int&>() == "int");

    // Compiler-provided spellings: the type's own name is always in there.
    CHECK(typeName<Position>().find("Position") != std::string_view::npos);
    CHECK(typeName<Position>().find("typeid_test") != std::string_view::npos);
    CHECK(typeName<Mode>().find("Mode") != std::string_view::npos);
    CHECK(typeName<Box<Position>>().find("Box") != std::string_view::npos);
    CHECK(typeName<Box<Position>>().find("Position") != std::string_view::npos);
    CHECK(!typeName<Position>().starts_with("struct ")); // MSVC class-key removed
    CHECK(!typeName<Mode>().starts_with("enum "));
    CHECK(typeName<Position>().find('[') == std::string_view::npos);
    CHECK(typeName<Position>().find('(') == std::string_view::npos);

    // Pinned names are identical on every compiler: the id can be rebuilt from text.
    static_assert(typeName<Stable>() == "Test.Stable");
    static_assert(typeId<Stable>() == TypeId::fromName("Test.Stable"));
    static_assert(typeId<Stable>().value() == xxh64(std::string_view("Test.Stable")));
    static_assert(typeId<const Stable&>() == typeId<Stable>());
    CHECK_EQ(typeId<Stable>().value(), 0x0ull + xxh64(std::string_view("Test.Stable")));
    CHECK(TypeId::fromValue(position.value()) == position);
    CHECK(TypeId::fromName("") != TypeId()); // never the invalid id

    constexpr TypeInfo info = typeInfo<Position>();
    static_assert(info.id == position && info.size == 12 && info.alignment == alignof(float));
    static_assert(info.trivialCopy && info.trivialDestroy);
    static_assert(typeInfo<void>().size == 0 && typeInfo<void>().id == typeId<void>());
    CHECK(!typeInfo<std::string>().trivialCopy);
    CHECK(typeInfo<const Position&>() == info);

    // Usable as a key: a component registry in three lines.
    HashMap<TypeId, usize> sizes;
    sizes.insert(typeId<Position>(), sizeof(Position));
    sizes.insert(typeId<Mode>(), sizeof(Mode));
    CHECK_EQ(sizes.at(typeId<Position>()), usize{12});
    CHECK_EQ(sizes.at(typeId<Mode>()), usize{1});
    CHECK(!sizes.contains(typeId<Velocity>()));
    CHECK(position < velocity || velocity < position);
}

// ===================================================================================================
// SlotMap
// ===================================================================================================
namespace {
using ActorHandle = GenHandle<struct ActorTag>;
using TinySlotHandle = GenHandle<struct TinySlotTag, 2, 2>; // 4 slots, generations 1..3
} // namespace

CYSOKL_TEST(SlotMapBasics) {
    Life::reset();
    {
        SlotMap<ActorHandle, Life> actors;
        CHECK(actors.empty());
        CHECK(actors.find(ActorHandle()) == nullptr);
        CHECK(!actors.erase(ActorHandle()));

        const ActorHandle a = actors.emplace(1L);
        const ActorHandle b = actors.insert(Life(2L));
        const ActorHandle c = actors.emplace(3L);
        CHECK(a.isValid() && b.isValid() && c.isValid());
        CHECK(a != b && b != c);
        CHECK_EQ(actors.size(), usize{3});
        CHECK_EQ(actors[b].value(), 2L);
        CHECK(actors.contains(a));

        // Erasing the first value moves the last one into its place; handles are unaffected.
        CHECK(actors.erase(a));
        CHECK(!actors.contains(a));
        CHECK(actors.find(a) == nullptr);
        CHECK(!actors.erase(a)); // stale
        CHECK_EQ(actors.size(), usize{2});
        CHECK_EQ(actors[b].value(), 2L);
        CHECK_EQ(actors[c].value(), 3L);
        CHECK(actors.handleOf(actors[c]) == c);
        CHECK(actors.handleAt(0) == c && actors.handleAt(1) == b);

        // The freed slot is reused with a new generation: the old handle stays stale.
        const ActorHandle d = actors.emplace(4L);
        CHECK_EQ(d.index(), a.index());
        CHECK(d.generation() != a.generation());
        CHECK(!actors.contains(a) && actors.contains(d));

        long sum = 0;
        for (const Life& life : actors) {
            sum += life.value();
        }
        CHECK_EQ(sum, 2L + 3L + 4L);
        CHECK_EQ(actors.values().size(), usize{3});
        actors.values()[0] = Life(30L);
        CHECK_EQ(actors[c].value(), 30L);

        Life out;
        CHECK(actors.take(b, out));
        CHECK_EQ(out.value(), 2L);
        CHECK(!actors.take(b, out));

        actors.clear();
        CHECK(actors.empty());
        CHECK(!actors.contains(c) && !actors.contains(d));
        const ActorHandle e = actors.emplace(5L);
        CHECK_EQ(e.index(), u32{0}); // lowest slot first after clear()
        CHECK(e != a && e != d);
        CHECK_EQ(actors.slotCount(), usize{3});
    }
    CHECK(Life::balanced());
}

CYSOKL_TEST(SlotMapRetiresExhaustedSlots) {
    SlotMap<TinySlotHandle, int> map;
    // Each of the 4 slots can serve generations 1, 2 and 3, then it is retired for good.
    usize served = 0;
    std::vector<TinySlotHandle> everIssued;
    for (;;) {
        const TinySlotHandle handle = map.emplace(static_cast<int>(served));
        if (!handle.isValid()) {
            break;
        }
        everIssued.push_back(handle);
        ++served;
        CHECK(map.erase(handle));
        REQUIRE(served <= 12);
    }
    CHECK_EQ(served, usize{12});
    CHECK_EQ(map.retiredCount(), usize{4});
    CHECK_EQ(map.slotCount(), usize{4});
    CHECK(map.empty());
    for (const TinySlotHandle handle : everIssued) {
        CHECK(!map.contains(handle)); // no stale handle ever becomes valid again
    }

    // A full map (every slot live) refuses politely too.
    SlotMap<TinySlotHandle, int> full;
    for (int i = 0; i < 4; ++i) {
        CHECK(full.emplace(i).isValid());
    }
    CHECK(!full.emplace(4).isValid());
    CHECK_EQ(full.size(), usize{4});
}

CYSOKL_TEST(SlotMapDifferentialAgainstStdMap) {
    Life::reset();
    TrackingAllocator tracker;
    {
        SlotMap<ActorHandle, Life, AllocatorRef> map(tracker);
        std::unordered_map<u32, long> reference; // raw handle -> value
        std::vector<ActorHandle> live;
        std::vector<ActorHandle> dead;
        std::mt19937 rng(4242u);
        const usize steps = 40000 * kStressScale;
        for (usize step = 0; step < steps; ++step) {
            const u32 op = static_cast<u32>(rng() % 100u);
            if (op < 45 || live.empty()) {
                const long value = static_cast<long>(rng() % 1000000u);
                const ActorHandle handle = map.emplace(value);
                REQUIRE(handle.isValid());
                REQUIRE(reference.emplace(handle.raw(), value).second); // never a handle seen before
                live.push_back(handle);
            } else if (op < 80) {
                const usize pick = rng() % live.size();
                const ActorHandle handle = live[pick];
                CHECK(map.erase(handle));
                reference.erase(handle.raw());
                live[pick] = live.back();
                live.pop_back();
                dead.push_back(handle);
            } else if (op < 95) {
                const ActorHandle handle = live[rng() % live.size()];
                const Life* found = map.find(handle);
                REQUIRE(found != nullptr);
                CHECK_EQ(found->value(), reference.at(handle.raw()));
            } else if (!dead.empty()) {
                const ActorHandle stale = dead[rng() % dead.size()];
                CHECK(!map.contains(stale));
                CHECK(map.find(stale) == nullptr);
                CHECK(!map.erase(stale));
            }
            if (map.size() != reference.size()) {
                CHECK_EQ(map.size(), reference.size());
                break;
            }
            if (step % 1024 == 0) {
                bool same = true;
                for (usize i = 0; i < map.size(); ++i) {
                    const ActorHandle handle = map.handleAt(i);
                    const auto theirs = reference.find(handle.raw());
                    same = same && theirs != reference.end() && theirs->second == map.values()[i].value() &&
                           map.find(handle) == &map.values()[i];
                }
                CHECK(same);
                CHECK_EQ(Life::alive.load(), static_cast<long>(map.size()));
            }
        }
        CHECK_EQ(tracker.errors, usize{0});
    }
    CHECK(tracker.clean());
    CHECK(Life::balanced());
}

// ===================================================================================================
// RefCounted / IntrusivePtr
// ===================================================================================================
namespace {
struct Node : RefCounted<Node> {
    static inline std::atomic<int> alive{0};
    int value;
    explicit Node(int v) : value(v) { alive.fetch_add(1); }
    Node(const Node& other) : RefCounted<Node>(other), value(other.value) { alive.fetch_add(1); }
    Node& operator=(const Node&) = default;
    ~Node() { alive.fetch_sub(1); }
};

struct Resource : RefCounted<Resource> {
    static inline int alive = 0;
    Resource() { ++alive; }
    virtual ~Resource() { --alive; }
    [[nodiscard]] virtual int kind() const { return 0; }
};
struct TextureResource final : Resource {
    static inline int destroyed = 0;
    std::string payload = "a payload long enough to live on the heap, so leaks are visible";
    ~TextureResource() override { ++destroyed; }
    [[nodiscard]] int kind() const override { return 1; }
};

struct Pooled;
struct ReturnToPool {
    static inline int returned = 0;
    void operator()(const Pooled*) const noexcept { ++returned; }
};
struct Pooled : LocalRefCounted<Pooled, ReturnToPool> {
    int slot = 0;
};
} // namespace

CYSOKL_TEST(IntrusivePtrOwnership) {
    static_assert(sizeof(IntrusivePtr<Node>) == sizeof(void*));
    static_assert(sizeof(RefCounted<Node>) == sizeof(u32));
    {
        IntrusivePtr<Node> empty;
        CHECK(!empty && empty == nullptr && empty.get() == nullptr);

        IntrusivePtr<Node> a = makeRef<Node>(7);
        REQUIRE(a);
        CHECK_EQ(a->value, 7);
        CHECK_EQ(a->refCount(), u32{1});
        CHECK_EQ(Node::alive.load(), 1);

        IntrusivePtr<Node> b = a;
        CHECK_EQ(a->refCount(), u32{2});
        CHECK(a == b && a.get() == b.get());
        CHECK(a == a.get());
        CHECK_EQ(hashOf(a), hashOf(b));

        IntrusivePtr<Node> c = std::move(b);
        CHECK(!b);
        CHECK_EQ(a->refCount(), u32{2});
        IntrusivePtr<Node>& alias = c;
        c = alias; // self-assignment keeps the object
        CHECK_EQ(a->refCount(), u32{2});
        c.reset();
        CHECK_EQ(a->refCount(), u32{1});

        // detach / adopt hand a reference over without touching the count.
        Node* raw = a.detach();
        CHECK(!a);
        CHECK_EQ(raw->refCount(), u32{1});
        IntrusivePtr<Node> adopted(raw, kAdoptRef);
        CHECK_EQ(adopted->refCount(), u32{1});

        // A copy of the object is a new object with its own count.
        IntrusivePtr<Node> clone = makeRef<Node>(*adopted);
        CHECK_EQ(clone->refCount(), u32{1});
        CHECK_EQ(clone->value, 7);
        CHECK(clone != adopted);
        *clone = *adopted; // assignment keeps each count
        CHECK_EQ(clone->refCount(), u32{1});
        CHECK_EQ(Node::alive.load(), 2);

        IntrusivePtr<const Node> readOnly = clone;
        CHECK_EQ(clone->refCount(), u32{2});
        IntrusivePtr<Node> other = makeRef<Node>(9);
        swap(other, adopted);
        CHECK_EQ(adopted->value, 9);
        adopted = nullptr;
        CHECK_EQ(Node::alive.load(), 2);
    }
    CHECK_EQ(Node::alive.load(), 0);
}

CYSOKL_TEST(IntrusivePtrHierarchiesAndCustomDeleters) {
    TextureResource::destroyed = 0;
    {
        IntrusivePtr<TextureResource> texture = makeRef<TextureResource>();
        IntrusivePtr<Resource> base = texture; // derived -> base conversion
        CHECK_EQ(base->kind(), 1);
        CHECK_EQ(texture->refCount(), u32{2});
        IntrusivePtr<Resource> movedBase = std::move(texture);
        CHECK(!texture);
        CHECK_EQ(base->refCount(), u32{2});
        const IntrusivePtr<TextureResource> back = staticPointerCast<TextureResource>(base);
        CHECK_EQ(back->refCount(), u32{3});
        CHECK(back == base);
        CHECK_EQ(Resource::alive, 1);
    }
    CHECK_EQ(Resource::alive, 0); // destroyed through the base, with the derived destructor
    CHECK_EQ(TextureResource::destroyed, 1);

    // A custom deleter returns the object to its pool instead of freeing it.
    ReturnToPool::returned = 0;
    Pooled pooled;
    {
        IntrusivePtr<Pooled> first(&pooled);
        IntrusivePtr<Pooled> second = first;
        CHECK_EQ(pooled.refCount(), u32{2});
    }
    CHECK_EQ(ReturnToPool::returned, 1);
    CHECK_EQ(pooled.refCount(), u32{0});
}

CYSOKL_TEST(RefCountedIsThreadSafe) {
    const u32 threadCount = 8;
    const usize rounds = 20000 * kStressScale;
    {
        const IntrusivePtr<Node> shared = makeRef<Node>(1);
        std::vector<std::thread> threads;
        std::atomic<long> sum{0};
        for (u32 t = 0; t < threadCount; ++t) {
            threads.emplace_back([&] {
                long local = 0;
                for (usize i = 0; i < rounds; ++i) {
                    IntrusivePtr<Node> copy = shared; // add
                    IntrusivePtr<Node> moved = std::move(copy);
                    local += moved->value;
                } // release
                sum.fetch_add(local);
            });
        }
        for (std::thread& thread : threads) {
            thread.join();
        }
        CHECK_EQ(sum.load(), static_cast<long>(threadCount * rounds));
        CHECK_EQ(shared->refCount(), u32{1});
        CHECK_EQ(Node::alive.load(), 1);
    }
    CHECK_EQ(Node::alive.load(), 0);
}

// ===================================================================================================
// SpinLock
// ===================================================================================================
CYSOKL_TEST(SpinLockSemantics) {
    static constinit SpinLock global; // constant-initialised: usable before main()
    CHECK(!global.isLocked());

    SpinLock lock;
    CHECK(lock.tryLock());
    CHECK(lock.isLocked());
    CHECK(!lock.tryLock());
    CHECK(!lock.try_lock());
    lock.unlock();
    CHECK(!lock.isLocked());
    {
        LockGuard guard(lock);
        CHECK(lock.isLocked());
        CHECK(!lock.tryLock());
    }
    CHECK(!lock.isLocked());
    lock.lock();
    lock.unlock();
}

CYSOKL_TEST(SpinLockProtectsSharedState) {
    const u32 threadCount = 8;
    const usize rounds = 20000 * kStressScale;
    SpinLock lock;
    u64 counter = 0;       // plain variables: only the lock makes this correct
    u64 inside = 0;
    u64 violations = 0;
    std::vector<std::thread> threads;
    for (u32 t = 0; t < threadCount; ++t) {
        threads.emplace_back([&] {
            for (usize i = 0; i < rounds; ++i) {
                LockGuard guard(lock);
                if (++inside != 1) {
                    ++violations;
                }
                ++counter;
                --inside;
            }
        });
    }
    for (std::thread& thread : threads) {
        thread.join();
    }
    CHECK_EQ(counter, static_cast<u64>(threadCount) * rounds);
    CHECK_EQ(violations, u64{0});
    CHECK(!lock.isLocked());
}

// ===================================================================================================
// UTF transcoding
// ===================================================================================================
CYSOKL_TEST(UtfDecodingIsStrict) {
    // Valid sequences of every length.
    static_assert(decodeUtf8("A").codePoint == U'A' && decodeUtf8("A").length == 1 && decodeUtf8("A").valid);
    static_assert(decodeUtf8("\xC3\xA9").codePoint == 0xE9 && decodeUtf8("\xC3\xA9").length == 2);
    static_assert(decodeUtf8("\xE2\x82\xAC").codePoint == 0x20AC && decodeUtf8("\xE2\x82\xAC").length == 3);
    static_assert(decodeUtf8("\xF0\x9F\x98\x80").codePoint == 0x1F600 && decodeUtf8("\xF0\x9F\x98\x80").length == 4);
    static_assert(decodeUtf8("\xF4\x8F\xBF\xBF").codePoint == 0x10FFFF);
    static_assert(decodeUtf8("").length == 0 && !decodeUtf8("").valid);

    // Everything else is rejected, consumes one byte and yields U+FFFD.
    const char* const invalid[] = {
        "\x80",             // stray continuation
        "\xBF",             // stray continuation
        "\xC0\x80",         // overlong U+0000
        "\xC1\xBF",         // overlong U+007F
        "\xE0\x80\x80",     // overlong
        "\xE0\x9F\xBF",     // overlong U+07FF
        "\xF0\x80\x80\x80", // overlong
        "\xF0\x8F\xBF\xBF", // overlong U+FFFF
        "\xED\xA0\x80",     // surrogate U+D800
        "\xED\xBF\xBF",     // surrogate U+DFFF
        "\xF4\x90\x80\x80", // above U+10FFFF
        "\xF8\x88\x80\x80", // 5-byte form
        "\xFF",             // never valid
        "\xC3",             // truncated 2-byte
        "\xE2\x82",         // truncated 3-byte
        "\xF0\x9F\x98",     // truncated 4-byte
        "\xC3\x28",         // bad continuation
        "\xE2\x28\xA1",     // bad continuation
    };
    for (const char* text : invalid) {
        const DecodedCodePoint d = decodeUtf8(text);
        CHECK(!d.valid);
        CHECK_EQ(d.length, u32{1});
        CHECK(d.codePoint == kReplacementCodePoint);
        CHECK(!isValidUtf8(text));
    }
    static_assert(isValidUtf8("plain ascii"));
    static_assert(isValidUtf8("h\xC3\xA9llo \xE2\x82\xAC \xF0\x9F\x98\x80"));
    static_assert(isValidUtf8(""));
    static_assert(utf8CodePointCount("h\xC3\xA9llo \xE2\x82\xAC \xF0\x9F\x98\x80") == 9);
    static_assert(utf8CodePointCount("\xFF\xFF") == 2);

    // UTF-16.
    static_assert(decodeUtf16(u"A").codePoint == U'A' && decodeUtf16(u"A").length == 1);
    static_assert(decodeUtf16(u"\xD83D\xDE00").codePoint == 0x1F600 && decodeUtf16(u"\xD83D\xDE00").length == 2);
    const char16_t loneHigh[] = {0xD83D, u'x', 0};
    const char16_t loneLow[] = {0xDE00, 0};
    const char16_t highAtEnd[] = {0xD83D, 0};
    CHECK(!decodeUtf16(loneHigh).valid && decodeUtf16(loneHigh).length == 1);
    CHECK(!decodeUtf16(loneLow).valid);
    CHECK(!decodeUtf16(highAtEnd).valid);

    static_assert(!isValidCodePoint(0xD800) && !isValidCodePoint(0x110000) && isValidCodePoint(0x10FFFF));
    static_assert(utf8Length(0x7F) == 1 && utf8Length(0x80) == 2 && utf8Length(0x7FF) == 2 && utf8Length(0x800) == 3);
    static_assert(utf8Length(0xFFFF) == 3 && utf8Length(0x10000) == 4 && utf8Length(0xD800) == 3);
    static_assert(utf16Length(0xFFFF) == 1 && utf16Length(0x10000) == 2 && utf16Length(0x110000) == 1);
}

CYSOKL_TEST(UtfRoundTripsEveryCodePoint) {
    bool utf8Ok = true;
    bool utf16Ok = true;
    for (char32_t cp = 0; cp <= kMaxCodePoint; ++cp) {
        char units8[4] = {};
        char16_t units16[2] = {};
        const u32 length8 = encodeUtf8(cp, units8);
        const u32 length16 = encodeUtf16(cp, units16);
        const DecodedCodePoint d8 = decodeUtf8(std::string_view(units8, length8));
        const DecodedCodePoint d16 = decodeUtf16(std::u16string_view(units16, length16));
        const char32_t expected = isValidCodePoint(cp) ? cp : kReplacementCodePoint;
        utf8Ok = utf8Ok && d8.valid && d8.codePoint == expected && d8.length == length8 && length8 == utf8Length(cp);
        utf16Ok = utf16Ok && d16.valid && d16.codePoint == expected && d16.length == length16 &&
                  length16 == utf16Length(cp);
    }
    CHECK(utf8Ok);
    CHECK(utf16Ok);
    char out[4] = {};
    CHECK_EQ(encodeUtf8(0x110000, out), u32{3}); // out of range -> U+FFFD
    CHECK(std::string_view(out, 3) == "\xEF\xBF\xBD");
}

CYSOKL_TEST(UtfConversionsRespectTheCapacity) {
    // h, e-acute, space, euro sign, space, emoji, !
    const std::string_view text = "h\xC3\xA9 \xE2\x82\xAC \xF0\x9F\x98\x80!";
    const std::u16string_view expected16 = u"h\xE9 \x20AC \xD83D\xDE00!";

    // Measure, then convert.
    const TranscodeResult measured = utf8ToUtf16(text, nullptr, 0);
    CHECK_EQ(measured.required, expected16.size());
    CHECK_EQ(measured.written, usize{0});
    CHECK(!measured.complete());

    char16_t wide[32] = {};
    const TranscodeResult full = utf8ToUtf16(text, wide, CY_ARRAY_COUNT(wide));
    CHECK(full.complete());
    CHECK(std::u16string_view(wide, full.written) == expected16);

    // A surrogate pair is written whole or not at all, and nothing follows a skipped code point.
    char16_t tight[6] = {};
    const TranscodeResult partial = utf8ToUtf16(text, tight, 6);
    CHECK_EQ(partial.written, usize{5}); // "h", e-acute, " ", euro, " " - the pair does not fit in 1 unit
    CHECK_EQ(partial.required, expected16.size());
    CHECK(std::u16string_view(tight, partial.written) == expected16.substr(0, 5));
    CHECK(tight[5] == 0);

    // And back.
    char narrow[32] = {};
    const TranscodeResult back = utf16ToUtf8(expected16, narrow, sizeof(narrow));
    CHECK(back.complete());
    CHECK(std::string_view(narrow, back.written) == text);
    char small[5] = {};
    const TranscodeResult cut = utf16ToUtf8(expected16, small, 5); // "h" + 2 + " " = 4 bytes, euro needs 3
    CHECK_EQ(cut.written, usize{4});
    CHECK_EQ(cut.required, text.size());
    CHECK(isValidUtf8(std::string_view(small, cut.written)));

    // UTF-32.
    char32_t points[16] = {};
    const TranscodeResult to32 = utf8ToUtf32(text, points, CY_ARRAY_COUNT(points));
    CHECK(to32.complete());
    CHECK_EQ(to32.written, usize{7});
    CHECK(points[1] == 0xE9 && points[3] == 0x20AC && points[5] == 0x1F600);
    const TranscodeResult from32 = utf32ToUtf8(std::u32string_view(points, to32.written), narrow, sizeof(narrow));
    CHECK(std::string_view(narrow, from32.written) == text);

    // wchar_t (UTF-16 on Windows, UTF-32 elsewhere).
    wchar_t os[32] = {};
    const TranscodeResult toWide = utf8ToWide(text, os, CY_ARRAY_COUNT(os) - 1);
    CHECK(toWide.complete());
    CHECK_EQ(toWide.written, kWideIsUtf16 ? usize{8} : usize{7});
    const TranscodeResult fromWide = wideToUtf8(std::wstring_view(os, toWide.written), narrow, sizeof(narrow));
    CHECK(fromWide.complete());
    CHECK(std::string_view(narrow, fromWide.written) == text);

    // Invalid input never fails: it becomes U+FFFD.
    const TranscodeResult repaired = utf8ToUtf16("a\xFFz", wide, CY_ARRAY_COUNT(wide));
    CHECK_EQ(repaired.written, usize{3});
    CHECK(wide[0] == u'a' && wide[1] == 0xFFFD && wide[2] == u'z');

    static_assert(utf8ToUtf16("abc", nullptr, 0).required == 3);
    static_assert(utf8TruncatedLength("a\xE2\x82\xAC", 3) == 1);
    static_assert(utf8TruncatedLength("a\xE2\x82\xAC", 4) == 4);
    static_assert(utf8TruncatedLength("abc", 2) == 2);
    static_assert(utf8TruncatedLength("abc", 10) == 3);
}

// ===================================================================================================
// FixedString
// ===================================================================================================
CYSOKL_TEST(FixedStringBasics) {
    static_assert(sizeof(FixedString<7>) == 9);
    static_assert(sizeof(FixedString<300>) == 301 + 2 + (301 % 2));
    constexpr FixedString<15> compileTime("hello");
    static_assert(compileTime.size() == 5 && compileTime.view() == "hello" && compileTime[1] == 'e');
    static_assert(FixedString<15>("ab") == "ab" && FixedString<15>("ab") != FixedString<15>("ac"));
    static_assert(FixedString<15>("ab") < FixedString<15>("b"));
    static_assert(FixedString<15>::capacity() == 15);

    FixedString<15> s;
    CHECK(s.empty() && s.size() == 0 && s.c_str()[0] == '\0');
    CHECK(s.append("Draw "));
    CHECK(s.append('#'));
    s += "12";
    s += '!';
    CHECK(s == "Draw #12!");
    CHECK_EQ(s.size(), usize{9});
    CHECK_EQ(std::strlen(s.c_str()), usize{9});
    CHECK_EQ(s.remaining(), usize{6});
    CHECK(s.front() == 'D' && s.back() == '!');
    CHECK(s.startsWith("Draw") && s.endsWith("!") && s.contains("#12") && !s.contains("mesh"));
    CHECK_EQ(s.find("#"), usize{5});
    CHECK_EQ(s.find("zz"), kNpos);
    s[0] = 'd';
    CHECK(s == std::string_view("draw #12!"));
    CHECK(s == std::string("draw #12!"));
    s.popBack();
    s.truncate(4);
    CHECK(s == "draw");
    s.truncate(100); // no-op
    CHECK_EQ(s.size(), usize{4});

    // Iteration and implicit view.
    std::string collected;
    for (const char c : s) {
        collected += c;
    }
    CHECK(collected == "draw");
    const std::string_view asView = s;
    CHECK(asView == "draw");

    // Writing through data().
    std::memcpy(s.data(), "ABCDEF", 6);
    s.setLength(6);
    CHECK(s == "ABCDEF" && s.c_str()[6] == '\0');
    s.clear();
    CHECK(s.empty() && s.c_str()[0] == '\0');

    // Different capacities interoperate.
    const FixedString<63> big("shared text");
    const FixedString<15> small(big);
    CHECK(small == big);
    CHECK(small == "shared text");
    CHECK(FixedString<15>(nullptr).empty());
    CHECK(FixedString<3>("abc").full());
}

CYSOKL_TEST(FixedStringTruncatesOnCodePointBoundaries) {
    // "ab" + euro sign (3 bytes) = 5 bytes into 4: the euro is dropped whole.
    FixedString<4> cut;
    CHECK(!cut.assign("ab\xE2\x82\xAC"));
    CHECK(cut == "ab");
    CHECK(isValidUtf8(cut));
    CHECK(cut.assign("a\xE2\x82\xAC")); // exactly 4 bytes fits
    CHECK_EQ(cut.size(), usize{4});
    CHECK(cut.full());
    CHECK(!cut.append('x'));
    CHECK(!cut.append("y"));
    CHECK_EQ(cut.size(), usize{4});

    FixedString<5> emoji;
    CHECK(emoji.append("ab"));
    CHECK(!emoji.appendCodePoint(0x1F600)); // needs 4, 3 left: nothing appended
    CHECK(emoji == "ab");
    CHECK(emoji.appendCodePoint(0xE9));
    CHECK(emoji == "ab\xC3\xA9");
    CHECK(!emoji.appendWhole("xy"));
    CHECK(emoji.appendWhole("x"));
    CHECK(emoji.full());

    // Plain ASCII truncation.
    const FixedString<3> ascii("abcdef");
    CHECK(ascii == "abc");
    CHECK_EQ(std::strlen(ascii.c_str()), usize{3});
    static_assert(FixedString<3>("abcdef").view() == "abc");
}

CYSOKL_TEST(FixedStringFormatting) {
    const auto label = FixedString<31>::format("%s #%d (%.1f)", "mesh", 42, 1.5);
    CHECK(label == "mesh #42 (1.5)");

    FixedString<15> s("lod");
    CHECK(s.appendFormat(" %u/%u", 2u, 4u));
    CHECK(s == "lod 2/4");
    CHECK(s.appendFormat("%s", "")); // empty output is complete
    CHECK(!s.appendFormat(" %s", "a text that cannot fit"));
    CHECK_EQ(s.size(), usize{15});
    CHECK(s == "lod 2/4 a text ");
    CHECK(!s.appendFormat("%d", 1)); // already full
    CHECK_EQ(std::strlen(s.c_str()), usize{15});

    // vsnprintf cuts on a byte: the string backs off to the code point boundary.
    const auto cut = FixedString<4>::format("ab%s", "\xE2\x82\xAC");
    CHECK(cut == "ab");
    const auto cutEmoji = FixedString<6>::format("abc%s", "\xF0\x9F\x98\x80");
    CHECK(cutEmoji == "abc");
    const auto exact = FixedString<5>::format("ab%s", "\xE2\x82\xAC");
    CHECK(exact == "ab\xE2\x82\xAC");
    CHECK(isValidUtf8(cut) && isValidUtf8(cutEmoji) && isValidUtf8(exact));
    CHECK_EQ(FixedString<8>::format("%d", 123456).size(), usize{6});
}

// ===================================================================================================
// Numeric
// ===================================================================================================
CYSOKL_TEST(FitsInMatchesWideArithmetic) {
    bool ok = true;
    for (int v = std::numeric_limits<i16>::min(); v <= std::numeric_limits<i16>::max(); ++v) {
        const auto s = static_cast<i16>(v);
        ok = ok && fitsIn<i8>(s) == (v >= -128 && v <= 127);
        ok = ok && fitsIn<u8>(s) == (v >= 0 && v <= 255);
        ok = ok && fitsIn<u16>(s) == (v >= 0);
        ok = ok && fitsIn<u64>(s) == (v >= 0);
        ok = ok && fitsIn<i32>(s) && fitsIn<i64>(s) && fitsIn<i16>(s);
    }
    for (int v = 0; v <= std::numeric_limits<u16>::max(); ++v) {
        const auto u = static_cast<u16>(v);
        ok = ok && fitsIn<i8>(u) == (v <= 127);
        ok = ok && fitsIn<u8>(u) == (v <= 255);
        ok = ok && fitsIn<i16>(u) == (v <= 32767);
        ok = ok && fitsIn<i32>(u) && fitsIn<u32>(u) && fitsIn<u64>(u) && fitsIn<i64>(u);
    }
    CHECK(ok);

    static_assert(fitsIn<i64>(std::numeric_limits<i64>::min()) && fitsIn<i64>(std::numeric_limits<i64>::max()));
    static_assert(!fitsIn<i64>(std::numeric_limits<u64>::max()));
    static_assert(fitsIn<i64>(static_cast<u64>(std::numeric_limits<i64>::max())));
    static_assert(!fitsIn<i64>(static_cast<u64>(std::numeric_limits<i64>::max()) + 1u));
    static_assert(!fitsIn<u64>(i64{-1}) && fitsIn<u64>(std::numeric_limits<i64>::max()));
    static_assert(!fitsIn<u32>(i64{1} << 32) && fitsIn<u32>((i64{1} << 32) - 1));
    static_assert(!fitsIn<i32>(u32{0x80000000u}) && fitsIn<i32>(u32{0x7FFFFFFFu}));
    static_assert(!fitsIn<i32>(std::numeric_limits<i64>::min()) && fitsIn<i32>(i64{-2147483647} - 1));
    static_assert(fitsIn<char>('a') && fitsIn<u8>(usize{255}) && !fitsIn<u8>(usize{256}));
}

CYSOKL_TEST(CastsPreserveOrReject) {
    static_assert(narrowCast<u8>(200) == 200);
    static_assert(narrowCast<i32>(usize{12345}) == 12345);
    static_assert(checkedCast<u16>(i64{65535}) == 65535);
    static_assert(saturateCast<u8>(300) == 255 && saturateCast<u8>(-5) == 0 && saturateCast<u8>(77) == 77);
    static_assert(saturateCast<i8>(-1000) == -128 && saturateCast<i8>(1000) == 127);
    static_assert(saturateCast<i32>(std::numeric_limits<u64>::max()) == std::numeric_limits<i32>::max());
    static_assert(saturateCast<u32>(std::numeric_limits<i64>::min()) == 0);

    // Floating point: exact values pass, anything lossy fails, NaN and infinities fail.
    static_assert(roundTrips<i32>(3.0f) && !roundTrips<i32>(3.5f) && !roundTrips<i32>(1e20f));
    static_assert(roundTrips<i32>(-2147483648.0) && !roundTrips<i32>(2147483648.0));
    static_assert(!roundTrips<u8>(-1.0) && roundTrips<u8>(255.0) && !roundTrips<u8>(256.0));
    static_assert(roundTrips<u64>(0.0) && !roundTrips<u64>(18446744073709551616.0));
    static_assert(roundTrips<f32>(16777216) && !roundTrips<f32>(16777217));
    static_assert(roundTrips<f64>(i64{1} << 62) && !roundTrips<f64>(std::numeric_limits<i64>::max()));
    static_assert(!roundTrips<f64>(std::numeric_limits<u64>::max()) && roundTrips<f64>(u64{1} << 63));
    static_assert(roundTrips<f32>(0.5) && !roundTrips<f32>(0.1));
    static_assert(roundTrips<f64>(0.1f));
    const f64 nan = std::numeric_limits<f64>::quiet_NaN();
    const f64 infinity = std::numeric_limits<f64>::infinity();
    CHECK(!roundTrips<i32>(nan) && !roundTrips<f32>(nan));
    CHECK(!roundTrips<i64>(infinity) && !roundTrips<i64>(-infinity));
    CHECK(roundTrips<f32>(infinity));

    u8 small = 9;
    CHECK(tryCast(255, small) && small == 255);
    CHECK(!tryCast(256, small) && small == 255); // untouched on failure
    CHECK(!tryCast(-1, small));
    i32 whole = 0;
    CHECK(tryCast(42.0, whole) && whole == 42);
    CHECK(!tryCast(42.5, whole) && whole == 42);
    f32 single = 0;
    CHECK(tryCast(i64{1} << 40, single) && single == 1099511627776.0f);

    CHECK(runSelf("--death-checked-cast") != 0);
}

CYSOKL_TEST(OverflowArithmeticMatchesWideArithmeticExhaustively) {
    bool signedOk = true;
    for (int a = -128; a <= 127; ++a) {
        for (int b = -128; b <= 127; ++b) {
            const auto x = static_cast<i8>(a);
            const auto y = static_cast<i8>(b);
            i8 out = 0;
            const int sum = a + b;
            const int difference = a - b;
            const int product = a * b;
            signedOk = signedOk && addOverflow(x, y, out) == (sum < -128 || sum > 127) && out == static_cast<i8>(sum);
            signedOk = signedOk && subOverflow(x, y, out) == (difference < -128 || difference > 127) &&
                       out == static_cast<i8>(difference);
            signedOk = signedOk && mulOverflow(x, y, out) == (product < -128 || product > 127) &&
                       out == static_cast<i8>(product);
            signedOk = signedOk && saturatingAdd(x, y) == static_cast<i8>(sum < -128 ? -128 : sum > 127 ? 127 : sum);
            const int clampedDifference = difference < -128 ? -128 : difference > 127 ? 127 : difference;
            signedOk = signedOk && saturatingSub(x, y) == static_cast<i8>(clampedDifference);
            signedOk = signedOk &&
                       saturatingMul(x, y) == static_cast<i8>(product < -128 ? -128 : product > 127 ? 127 : product);
        }
    }
    CHECK(signedOk);

    bool unsignedOk = true;
    for (int a = 0; a <= 255; ++a) {
        for (int b = 0; b <= 255; ++b) {
            const auto x = static_cast<u8>(a);
            const auto y = static_cast<u8>(b);
            u8 out = 0;
            const int sum = a + b;
            const int difference = a - b;
            const int product = a * b;
            unsignedOk = unsignedOk && addOverflow(x, y, out) == (sum > 255) && out == static_cast<u8>(sum);
            unsignedOk = unsignedOk && subOverflow(x, y, out) == (difference < 0) && out == static_cast<u8>(difference);
            unsignedOk = unsignedOk && mulOverflow(x, y, out) == (product > 255) && out == static_cast<u8>(product);
            unsignedOk = unsignedOk && saturatingAdd(x, y) == static_cast<u8>(sum > 255 ? 255 : sum);
            unsignedOk = unsignedOk && saturatingSub(x, y) == static_cast<u8>(difference < 0 ? 0 : difference);
            unsignedOk = unsignedOk && saturatingMul(x, y) == static_cast<u8>(product > 255 ? 255 : product);
        }
    }
    CHECK(unsignedOk);
}

CYSOKL_TEST(OverflowArithmeticAtWideBoundaries) {
    constexpr i64 i64Min = std::numeric_limits<i64>::min();
    constexpr i64 i64Max = std::numeric_limits<i64>::max();
    constexpr u64 u64Max = std::numeric_limits<u64>::max();
    constexpr i32 i32Min = std::numeric_limits<i32>::min();
    constexpr i32 i32Max = std::numeric_limits<i32>::max();

    i64 s = 0;
    CHECK(addOverflow(i64Max, 1, s) && s == i64Min);
    CHECK(!addOverflow(i64Max, 0, s) && s == i64Max);
    CHECK(addOverflow(i64Min, -1, s) && s == i64Max);
    CHECK(!addOverflow(i64Min, i64Max, s) && s == -1);
    CHECK(subOverflow(i64Min, 1, s) && s == i64Max);
    CHECK(subOverflow(0, i64Min, s) && s == i64Min);
    CHECK(!subOverflow(-1, i64Min, s) && s == i64Max);
    CHECK(mulOverflow(i64Min, -1, s));
    CHECK(mulOverflow(-1, i64Min, s));
    CHECK(mulOverflow(i64Max, 2, s) && s == -2);
    CHECK(!mulOverflow(i64{1} << 31, i64{1} << 31, s) && s == (i64{1} << 62));
    CHECK(mulOverflow(i64{1} << 32, i64{1} << 31, s));
    CHECK(!mulOverflow(i64Min, 1, s) && s == i64Min);
    CHECK(!mulOverflow(i64Min, 0, s) && s == 0);
    CHECK(!mulOverflow(-(i64{1} << 31), i64{1} << 32, s) && s == i64Min);

    u64 u = 0;
    CHECK(addOverflow(u64Max, 1, u) && u == 0);
    CHECK(!addOverflow(u64Max - 1, 1, u) && u == u64Max);
    CHECK(subOverflow(u64{0}, 1, u) && u == u64Max);
    CHECK(mulOverflow(u64{1} << 32, u64{1} << 32, u) && u == 0);
    CHECK(!mulOverflow((u64{1} << 32) - 1, (u64{1} << 32) + 1, u) && u == u64Max);
    CHECK(!mulOverflow(u64Max, 1, u) && u == u64Max);

    i32 t = 0;
    CHECK(addOverflow(i32Max, 1, t) && t == i32Min);
    CHECK(mulOverflow(i32{65536}, 32768, t) && t == i32Min);
    CHECK(!mulOverflow(i32{46340}, 46340, t) && t == 2147395600);
    CHECK(mulOverflow(i32{46341}, 46341, t));
    u16 w = 0;
    CHECK(mulOverflow(u16{256}, 256, w) && w == 0); // u16 * u16 promotes to int: no UB here
    CHECK(mulOverflow(u16{65535}, 65535, w) && w == 1);

    static_assert(saturatingAdd(i64Max, 5) == i64Max && saturatingAdd(i64Min, -5) == i64Min);
    static_assert(saturatingSub(i64Min, 5) == i64Min && saturatingSub(u64{3}, 5) == 0);
    static_assert(saturatingMul(i64Max, -2) == i64Min && saturatingMul(i64Min, -2) == i64Max);
    static_assert(saturatingMul(u64Max, 2) == u64Max && saturatingMul(usize{6}, 7) == 42);
    constexpr auto compileTime = [] {
        usize total = 0;
        return !mulOverflow(usize{1000}, usize{24}, total) && total == 24000;
    }();
    static_assert(compileTime);
}

// ===================================================================================================
// Random
// ===================================================================================================
namespace {
constexpr u32 firstPcg(u64 seed, u64 stream) {
    Pcg32 rng(seed, stream);
    return rng.nextU32();
}
} // namespace

CYSOKL_TEST(RandomGeneratorsMatchReferenceVectors) {
    // PCG32 reference demo (pcg32_srandom_r(42, 54)).
    Pcg32 pcg(42, 54);
    const u32 pcgExpected[] = {0xA15C02B7u, 0x7B47F409u, 0xBA1D3330u, 0x83D2F293u, 0xBFA4784Bu, 0xCBED606Eu};
    for (const u32 expected : pcgExpected) {
        CHECK_EQ(pcg.nextU32(), expected);
    }
    static_assert(firstPcg(42, 54) == 0xA15C02B7u); // usable at compile time

    // SplitMix64 reference values.
    SplitMix64 mixZero(0);
    CHECK_EQ(mixZero.next(), 0xE220A8397B1DCDAFull);
    CHECK_EQ(mixZero.next(), 0x6E789E6AA1B965F4ull);
    CHECK_EQ(mixZero.next(), 0x06C45D188009454Full);
    SplitMix64 mix(1234567);
    CHECK_EQ(mix.next(), 6457827717110365317ull);
    CHECK_EQ(mix.next(), 3203168211198807973ull);
    CHECK_EQ(mix.next(), 9817491932198370423ull);

    // xoshiro256++ from the state {1, 2, 3, 4}.
    Xoshiro256 xo;
    xo.setState(1, 2, 3, 4);
    CHECK_EQ(xo.nextU64(), 41943041ull);
    CHECK_EQ(xo.nextU64(), 58720359ull);
    CHECK_EQ(xo.nextU64(), 3588806011781223ull);
    CHECK_EQ(xo.nextU64(), 3591011842654386ull);
    CHECK_EQ(xo.nextU64(), 9228616714210784205ull);

    Xoshiro256 seeded(0); // state = four SplitMix64 outputs
    CHECK_EQ(seeded.nextU64(), 0x53175D61490B23DFull);
    CHECK_EQ(seeded.nextU64(), 0x61DA6F3DC380D507ull);
    CHECK_EQ(seeded.nextU64(), 0x5C0FDF91EC9A7BFCull);

    Xoshiro256 jumped;
    jumped.setState(1, 2, 3, 4);
    jumped.jump();
    CHECK_EQ(jumped.nextU64(), 0xEC879073673DF437ull);
    CHECK_EQ(jumped.nextU64(), 0x20D212A39ACA1EAAull);
}

CYSOKL_TEST(RandomIsDeterministicAndStreamsDiffer) {
    Pcg32 a(2026);
    Pcg32 b(2026);
    CHECK(a == b);
    bool same = true;
    for (int i = 0; i < 1000; ++i) {
        same = same && a.nextU32() == b.nextU32();
    }
    CHECK(same);
    CHECK(a == b);
    b.nextU32();
    CHECK(!(a == b));

    Pcg32 streamOne(7, 1);
    Pcg32 streamTwo(7, 2);
    Pcg32 otherSeed(8, 1);
    int equalStream = 0;
    int equalSeed = 0;
    Pcg32 base(7, 1);
    for (int i = 0; i < 64; ++i) {
        const u32 value = base.nextU32();
        CHECK_EQ(value, streamOne.nextU32());
        equalStream += value == streamTwo.nextU32() ? 1 : 0;
        equalSeed += value == otherSeed.nextU32() ? 1 : 0;
    }
    CHECK(equalStream < 4 && equalSeed < 4);

    Pcg32 reseeded(1);
    reseeded.reseed(42, 54);
    CHECK_EQ(reseeded.nextU32(), 0xA15C02B7u);
    Pcg32 wide(42, 54);
    CHECK_EQ(wide.nextU64(), (u64{0xA15C02B7u} << 32) | 0x7B47F409u);

    Xoshiro256 x(99);
    Xoshiro256 y(99);
    CHECK(x == y);
    y.jump();
    CHECK(!(x == y));
    Xoshiro256 upper(5);
    Xoshiro256 lower(5);
    CHECK_EQ(upper.nextU32(), static_cast<u32>(lower.nextU64() >> 32));

    // Works with the standard library machinery.
    static_assert(std::uniform_random_bit_generator<Pcg32> && std::uniform_random_bit_generator<Xoshiro256>);
    std::vector<int> deck = {1, 2, 3, 4, 5, 6, 7, 8};
    std::shuffle(deck.begin(), deck.end(), a);
    long total = 0;
    for (const int card : deck) {
        total += card;
    }
    CHECK_EQ(total, 36L);
}

CYSOKL_TEST(RandomDistributionsStayInRangeAndUnbiased) {
    Pcg32 rng(12345);
    const usize samples = 200000 * kStressScale;

    // nextBounded: every bucket near samples / bound (5 sigma is far beyond the tolerance used).
    constexpr u32 kBound = 6;
    usize buckets[kBound] = {};
    for (usize i = 0; i < samples; ++i) {
        const u32 value = rng.nextBounded(kBound);
        REQUIRE(value < kBound);
        ++buckets[value];
    }
    const f64 expected = static_cast<f64>(samples) / kBound;
    for (const usize count : buckets) {
        CHECK(std::abs(static_cast<f64>(count) - expected) < expected * 0.03);
    }
    CHECK_EQ(rng.nextBounded(0), u32{0});
    CHECK_EQ(rng.nextBounded(1), u32{0});
    CHECK_EQ(rng.nextBounded64(0), u64{0});
    CHECK_EQ(rng.nextBounded64(1), u64{0});

    bool inRange = true;
    bool sawMinimum = false;
    bool sawMaximum = false;
    f64 floatSum = 0;
    usize heads = 0;
    for (usize i = 0; i < samples; ++i) {
        const i32 roll = rng.rangeInt(-3, 3);
        inRange = inRange && roll >= -3 && roll <= 3;
        sawMinimum = sawMinimum || roll == -3;
        sawMaximum = sawMaximum || roll == 3;
        const f32 unit = rng.nextFloat();
        const f64 wideUnit = rng.nextDouble();
        inRange = inRange && unit >= 0.0f && unit < 1.0f && wideUnit >= 0.0 && wideUnit < 1.0;
        const f32 ranged = rng.rangeFloat(10.0f, 20.0f);
        inRange = inRange && ranged >= 10.0f && ranged < 20.0f;
        inRange = inRange && rng.nextBounded64(u64{1} << 40) < (u64{1} << 40);
        floatSum += static_cast<f64>(unit);
        heads += rng.nextBool() ? 1u : 0u;
    }
    CHECK(inRange && sawMinimum && sawMaximum);
    CHECK(std::abs(floatSum / static_cast<f64>(samples) - 0.5) < 0.01);
    CHECK(std::abs(static_cast<f64>(heads) / static_cast<f64>(samples) - 0.5) < 0.01);

    // Extreme ranges do not overflow.
    constexpr i32 lowest = std::numeric_limits<i32>::min();
    constexpr i32 highest = std::numeric_limits<i32>::max();
    bool negative = false;
    bool positive = false;
    for (int i = 0; i < 64; ++i) {
        const i32 value = rng.rangeInt(lowest, highest);
        negative = negative || value < 0;
        positive = positive || value > 0;
    }
    CHECK(negative && positive);
    CHECK_EQ(rng.rangeInt(5, 5), 5);
    CHECK_EQ(rng.rangeInt(highest, highest), highest);
    CHECK(!rng.chance(0.0f) && rng.chance(1.0f));

    Xoshiro256 big(1);
    bool bigInRange = true;
    for (int i = 0; i < 1000; ++i) {
        bigInRange = bigInRange && big.nextBounded(10) < 10 && big.nextFloat() < 1.0f && big.nextDouble() < 1.0;
    }
    CHECK(bigInRange);
}

// ===================================================================================================
int main(int argc, char** argv) {
    if (argc > 1 && std::strncmp(argv[1], "--death-", 8) == 0) {
#if CYSOKL_COMPILER_MSVC_ABI
        _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#endif
        setAssertHandler([](const AssertInfo&, void*) { return AssertAction::Continue; });
        if (std::strcmp(argv[1], "--death-checked-cast") == 0) {
            volatile int tooBig = 70000;
            const u16 v = checkedCast<u16>(static_cast<int>(tooBig)); // must abort
            CY_UNUSED(v);
        } else if (std::strcmp(argv[1], "--death-map-at") == 0) {
            HashMap<int, int> map;
            map.insert(1, 1);
            const int v = map.at(2); // must abort
            CY_UNUSED(v);
        }
        return 0; // reaching this line means the contract is broken
    }
    gSelfPath = argv[0];
    return cysokl::test::runAll("foundation", argc, argv);
}

CYSOKL_TEST(HashMapAtPanicsOnMissingKey) { CHECK(runSelf("--death-map-at") != 0); }
