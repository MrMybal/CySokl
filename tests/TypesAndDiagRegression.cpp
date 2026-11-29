// CySokl - TypesAndDiagRegression.cpp
// Jalon 1: Status / Result<T> (lifetimes, CY_TRY), generational handles (ABA), Uuid v4/v5,
// FunctionRef / SmallFunction, assertion handler and CY_DEFER.
//
// Copyright (c) 2026 MrMybal CyberAlien - MIT License
#include "cysokl/diag/Assert.h"
#include "cysokl/memory/ScopeGuard.h"
#include "cysokl/types/Delegate.h"
#include "cysokl/types/Handle.h"
#include "cysokl/types/HandlePool.h"
#include "cysokl/types/Status.h"
#include "cysokl/types/Uuid.h"

#include "TestHarness.h"

#include <atomic>
#include <cstdlib>
#include <memory>
#include <set>
#include <string>
#include <thread>
#include <unordered_set>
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

/// Counts live instances, constructions and destructions.
struct Tracked {
    static inline int alive = 0;
    static inline int constructed = 0;
    static inline int destroyed = 0;
    int value;
    explicit Tracked(int v) noexcept : value(v) {
        ++alive;
        ++constructed;
    }
    Tracked(const Tracked& o) noexcept : value(o.value) {
        ++alive;
        ++constructed;
    }
    Tracked(Tracked&& o) noexcept : value(o.value) {
        o.value = -1;
        ++alive;
        ++constructed;
    }
    Tracked& operator=(const Tracked&) = default;
    Tracked& operator=(Tracked&& o) noexcept {
        value = o.value;
        o.value = -1;
        return *this;
    }
    ~Tracked() {
        --alive;
        ++destroyed;
    }
    static void reset() { alive = constructed = destroyed = 0; }
};

struct NoDefault {
    explicit NoDefault(int v) : value(v) {}
    int value;
};

struct AssertCounter {
    std::atomic<int> count{0};
};
AssertAction countingHandler(const AssertInfo&, void* user) {
    static_cast<AssertCounter*>(user)->count.fetch_add(1);
    return AssertAction::Continue;
}
} // namespace

// ===================================================================================================
// Status / Result
// ===================================================================================================
CYSOKL_TEST(Status_Basics) {
    constexpr Status ok;
    static_assert(ok.ok() && !ok.failed() && ok.code() == ErrorCode::Ok);
    constexpr Status err(ErrorCode::NotFound, "texture missing");
    static_assert(err.failed() && err == ErrorCode::NotFound && err.hasMessage());
    static_assert(Status::success() == ok && err != ok);
    static_assert(sizeof(Status) <= 2 * sizeof(void*));
    CHECK(std::strcmp(err.message(), "texture missing") == 0);
    CHECK(std::strcmp(Status(ErrorCode::Timeout).message(), "timeout") == 0);
    CHECK(std::strcmp(toString(ErrorCode::InvalidData), "invalid_data") == 0);
    CHECK(std::strcmp(toString(static_cast<ErrorCode>(0x8001)), "user") == 0);
    CHECK(static_cast<bool>(ok) && !static_cast<bool>(err));
    // Status equality ignores the message.
    CHECK(Status(ErrorCode::IoError, "a") == Status(ErrorCode::IoError, "b"));
    err.ignore();
}

CYSOKL_TEST(Result_ValuesErrorsAndLifetimes) {
    Tracked::reset();
    {
        Result<Tracked> r(std::in_place, 7);
        CHECK(r.ok() && r->value == 7 && (*r).value == 7 && r.value().value == 7);
        Result<Tracked> copy = r;
        CHECK(copy.ok() && copy->value == 7);
        Result<Tracked> moved = std::move(r);
        CHECK(moved.ok() && moved->value == 7);
        Result<Tracked> failed = Status(ErrorCode::NotFound);
        CHECK(failed.failed() && failed.code() == ErrorCode::NotFound);
        CHECK_EQ(Tracked::alive, 3); // r (moved-from), copy, moved

        // All four assignment state transitions.
        failed = copy; // error <- value
        CHECK(failed.ok() && failed->value == 7);
        copy = Result<Tracked>(ErrorCode::Cancelled); // value <- error
        CHECK(copy.failed() && copy.code() == ErrorCode::Cancelled);
        moved = Result<Tracked>(std::in_place, 9); // value <- value
        CHECK(moved->value == 9);
        copy = Result<Tracked>(ErrorCode::Timeout); // error <- error
        CHECK(copy.code() == ErrorCode::Timeout);
        CHECK_EQ(Tracked::alive, 3); // r, failed, moved
        CHECK_EQ(std::move(moved).value().value, 9);
    }
    CHECK_EQ(Tracked::alive, 0);
    CHECK_EQ(Tracked::constructed, Tracked::destroyed);

    // Move-only, non-default-constructible and converting cases.
    Result<std::unique_ptr<int>> up = std::make_unique<int>(5);
    CHECK(up.ok() && **up == 5);
    std::unique_ptr<int> taken = std::move(up).value();
    CHECK(taken && *taken == 5);
    Result<NoDefault> nd(std::in_place, 3);
    CHECK_EQ(nd->value, 3);
    Result<std::string> text = "hello";
    CHECK_EQ(*text, std::string("hello"));
    CHECK_EQ(Result<std::string>(ErrorCode::NotFound).valueOr("fallback"), std::string("fallback"));
    CHECK_EQ(text.valueOr("fallback"), std::string("hello"));
    Result<int> number = 42;
    CHECK_EQ(number.valueOr(0), 42);
    CHECK_EQ(Result<int>(ErrorCode::Overflow, "too big").status().message(), std::string("too big"));

    Result<void> v;
    CHECK(v.ok());
    v.value();
    Result<void> verr = ErrorCode::Unavailable;
    CHECK(verr.failed() && verr.code() == ErrorCode::Unavailable);
}

CYSOKL_TEST(Result_FromOkStatusBecomesInternal) {
    AssertCounter counter;
    setAssertHandler(&countingHandler, &counter);
    const Result<int> r = Status::success();
    setAssertHandler(nullptr);
    CHECK(r.failed() && r.code() == ErrorCode::Internal);
    CHECK_EQ(counter.count.load(), CYSOKL_ENABLE_ASSERTS ? 1 : 0);
}

namespace tryns {
Result<int> parsePositive(int v) {
    if (v < 0) {
        return Status(ErrorCode::InvalidArgument, "negative");
    }
    return v;
}
Status validate(int v) { return v % 2 == 0 ? Status() : Status(ErrorCode::OutOfRange, "odd"); }
Result<int> doubled(int v) {
    CY_TRY(validate(v));
    CY_TRY_ASSIGN(const int checked, parsePositive(v));
    int again = 0;
    CY_TRY_ASSIGN(again, parsePositive(checked + 1));
    return checked + again - 1;
}
Status pipeline(int v) {
    CY_TRY(doubled(v));
    return Status();
}
} // namespace tryns

CYSOKL_TEST(Result_TryPropagation) {
    CHECK_EQ(tryns::doubled(4).value(), 8);
    CHECK(tryns::doubled(3).code() == ErrorCode::OutOfRange);
    CHECK(std::strcmp(tryns::doubled(3).status().message(), "odd") == 0);
    CHECK(tryns::doubled(-2).code() == ErrorCode::InvalidArgument);
    CHECK(tryns::pipeline(6).ok());
    CHECK(tryns::pipeline(-4).code() == ErrorCode::InvalidArgument);
}

CYSOKL_TEST(Result_ValueOnErrorPanics) {
    REQUIRE(gSelfPath != nullptr);
    CHECK(runSelf("--death-result") != 0);
}

// ===================================================================================================
// Generational handles
// ===================================================================================================
namespace {
struct MeshTag;
struct TextureTag;
using MeshHandle = GenHandle<MeshTag>;
using TextureHandle = GenHandle<TextureTag>;
using EntityId = GenHandle64<struct EntityTag>;
using TinyHandle = GenHandle<struct TinyTag, 2, 2>; // 4 slots, generations 1..3
} // namespace

CYSOKL_TEST(GenHandle_Packing) {
    static_assert(sizeof(MeshHandle) == 4 && sizeof(EntityId) == 8);
    static_assert(MeshHandle::kMaxIndex == (1u << 20) - 1 && MeshHandle::kMaxGeneration == (1u << 12) - 1);
    static_assert(EntityId::kMaxIndex == 0xFFFFFFFFull && EntityId::kMaxGeneration == 0xFFFFFFFFull);
    static_assert(!MeshHandle().isValid() && MeshHandle().raw() == 0 && MeshHandle::invalid() == MeshHandle());
    static_assert(!std::is_convertible_v<MeshHandle, TextureHandle>);
    constexpr MeshHandle h = MeshHandle::make(12345, 77);
    static_assert(h.index() == 12345 && h.generation() == 77 && h.isValid());
    static_assert(MeshHandle::fromRaw(h.raw()) == h);
    static_assert(MeshHandle::make(1, 1) < MeshHandle::make(1, 2));
    constexpr EntityId e = EntityId::make(0xFFFFFFFFu, 0xFFFFFFFFu);
    static_assert(e.index() == 0xFFFFFFFFull && e.generation() == 0xFFFFFFFFull);
    std::unordered_set<MeshHandle> set;
    for (u32 i = 0; i < 1000; ++i) {
        set.insert(MeshHandle::make(i, 1));
    }
    CHECK_EQ(set.size(), usize{1000});
}

CYSOKL_TEST(HandlePool_AbaDetection) {
    HandlePool<MeshHandle> pool;
    const MeshHandle a = pool.allocate();
    const MeshHandle b = pool.allocate();
    CHECK(a.isValid() && b.isValid() && a != b);
    CHECK(pool.isAlive(a) && pool.isAlive(b) && pool.size() == 2);

    CHECK(pool.release(a));
    CHECK(!pool.isAlive(a));
    CHECK(!pool.release(a)); // double release detected

    const MeshHandle c = pool.allocate(); // reuses a's slot...
    CHECK_EQ(c.index(), a.index());
    CHECK(c.generation() != a.generation()); // ...with a new generation
    CHECK(pool.isAlive(c) && !pool.isAlive(a)); // the stale handle stays dead (ABA)
    CHECK(!pool.release(MeshHandle()));
    CHECK(!pool.isAlive(MeshHandle::make(999, 1))); // never allocated

    pool.releaseAll();
    CHECK(pool.empty() && !pool.isAlive(b) && !pool.isAlive(c));
    const MeshHandle d = pool.allocate();
    CHECK(pool.isAlive(d) && d.index() == 0);
}

CYSOKL_TEST(HandlePool_GenerationExhaustionRetiresSlot) {
    HandlePool<TinyHandle> pool;
    std::vector<TinyHandle> history;
    // Slot 0 cycles through generations 1, 2, 3 and is then retired, never wrapping to 1.
    for (int i = 0; i < 3; ++i) {
        const TinyHandle h = pool.allocate();
        CHECK_EQ(h.index(), 0u);
        history.push_back(h);
        CHECK(pool.release(h));
    }
    CHECK_EQ(pool.retiredCount(), usize{1});
    const TinyHandle next = pool.allocate();
    CHECK_EQ(next.index(), 1u); // slot 0 is retired
    for (const TinyHandle& old : history) {
        CHECK(!pool.isAlive(old));
    }
    // Index exhaustion: 4 slots total (1 retired, 1 live) -> 2 more, then invalid.
    CHECK(pool.allocate().isValid());
    CHECK(pool.allocate().isValid());
    CHECK(!pool.allocate().isValid());
    CHECK_EQ(pool.size(), usize{3});
}

// ===================================================================================================
// Uuid
// ===================================================================================================
CYSOKL_TEST(Uuid_V4) {
    std::unordered_set<Uuid> seen;
    int bitCounts[128] = {};
    constexpr int kCount = 100000;
    for (int i = 0; i < kCount; ++i) {
        const Uuid u = Uuid::generateV4();
        if (i < 10) {
            CHECK_EQ(u.version(), 4u);
            CHECK(u.isRfcVariant() && !u.isNil());
        }
        seen.insert(u);
        for (int bit = 0; bit < 128; ++bit) {
            bitCounts[bit] += (u.bytes[static_cast<usize>(bit / 8)] >> (7 - bit % 8)) & 1;
        }
    }
    CHECK_EQ(seen.size(), static_cast<usize>(kCount));
    // The 6 fixed bits are constant, the 122 random bits are balanced (|bias| < 2%).
    int unbalanced = 0;
    for (int bit = 0; bit < 128; ++bit) {
        const bool fixed = (bit >= 48 && bit < 52) || bit == 64 || bit == 65;
        if (fixed) {
            continue;
        }
        const double ratio = static_cast<double>(bitCounts[bit]) / kCount;
        unbalanced += (ratio < 0.48 || ratio > 0.52) ? 1 : 0;
    }
    CHECK_EQ(unbalanced, 0);
    CHECK_EQ(bitCounts[48], 0);     // version nibble 0100
    CHECK_EQ(bitCounts[49], kCount);
    CHECK_EQ(bitCounts[64], kCount); // variant 10
    CHECK_EQ(bitCounts[65], 0);

    // Concurrent generation from 8 threads stays unique.
    std::vector<std::vector<Uuid>> perThread(8);
    std::vector<std::thread> threads;
    for (usize t = 0; t < 8; ++t) {
        threads.emplace_back([&perThread, t] {
            for (int i = 0; i < 5000; ++i) {
                perThread[t].push_back(Uuid::generateV4());
            }
        });
    }
    for (std::thread& th : threads) {
        th.join();
    }
    std::unordered_set<Uuid> all;
    for (const auto& v : perThread) {
        all.insert(v.begin(), v.end());
    }
    CHECK_EQ(all.size(), usize{40000});

    unsigned char random[64] = {};
    CHECK(secureRandomBytes(random, sizeof(random)));
}

CYSOKL_TEST(Uuid_V5ReferenceVectors) {
    // Reference values from Python's uuid.uuid5 (RFC 4122 algorithm).
    CHECK_EQ(Uuid::generateV5(Uuid::kNamespaceDns, "python.org").toString(),
             std::string("886313e1-3b8a-5372-9b90-0c9aee199e5d"));
    CHECK_EQ(Uuid::generateV5(Uuid::kNamespaceUrl, "https://cyngine.dev/asset/rock_01").toString(),
             std::string("dd30b379-2fe1-51d1-98b0-219a1cdd63c1"));
    CHECK_EQ(Uuid::generateV5(Uuid::kNamespaceOid, "").toString(), std::string("0a68eb57-c88a-5f34-9e9d-27f85e68af4f"));
    CHECK_EQ(Uuid::generateV5(Uuid::kNamespaceX500, "cn=CySokl").toString(),
             std::string("a19bb7dc-6c67-5745-93aa-07f69bcd3b19"));
    const Uuid v5 = Uuid::generateV5(Uuid::kNamespaceDns, "python.org");
    CHECK(v5.version() == 5 && v5.isRfcVariant());
    CHECK(Uuid::generateV5(Uuid::kNamespaceDns, "python.org") == v5); // deterministic
    CHECK(Uuid::generateV5(Uuid::kNamespaceUrl, "python.org") != v5);
    // Long names cross several SHA-1 blocks.
    const std::string longName(1000, 'n');
    CHECK(Uuid::generateV5(Uuid::kNamespaceDns, longName) != Uuid::generateV5(Uuid::kNamespaceDns, longName + "n"));
}

CYSOKL_TEST(Uuid_ParseFormatCompare) {
    constexpr Uuid dns = Uuid::fromString("6ba7b810-9dad-11d1-80b4-00c04fd430c8");
    static_assert(dns == Uuid::kNamespaceDns);
    static_assert(dns.version() == 1 && dns.isRfcVariant());
    static_assert(dns.high() == 0x6ba7b8109dad11d1ull && dns.low() == 0x80b400c04fd430c8ull);
    static_assert(Uuid::nil().isNil() && Uuid::nil().version() == 0);
    static_assert(Uuid::tryParse("{6BA7B810-9DAD-11D1-80B4-00C04FD430C8}").value() == dns);
    static_assert(Uuid::tryParse("urn:uuid:6ba7b810-9dad-11d1-80b4-00c04fd430c8").value() == dns);
    static_assert(Uuid::tryParse("6ba7b8109dad11d180b400c04fd430c8").value() == dns);
    static_assert(!Uuid::tryParse("6ba7b810-9dad-11d1-80b4-00c04fd430c").has_value());  // short
    static_assert(!Uuid::tryParse("6ba7b810-9dad-11d1-80b4_00c04fd430c8").has_value()); // bad dash
    static_assert(!Uuid::tryParse("6ba7b810-9dad-11d1-80b4-00c04fd430cg").has_value()); // bad hex
    static_assert(!Uuid::tryParse("").has_value());
    static_assert(Uuid::kNamespaceDns < Uuid::kNamespaceUrl);
    static_assert(dns.toChars().view() == "6ba7b810-9dad-11d1-80b4-00c04fd430c8");

    for (int i = 0; i < 100; ++i) {
        const Uuid u = Uuid::generateV4();
        const Result<Uuid> back = Uuid::parse(u.toString());
        CHECK(back.ok() && *back == u);
        CHECK_EQ(std::string(u.toChars().c_str()), u.toString());
    }
    CHECK(Uuid::parse("not-a-uuid").code() == ErrorCode::InvalidArgument);
    CHECK(std::hash<Uuid>{}(dns) == static_cast<usize>(dns.hash()));
    std::set<Uuid> ordered = {Uuid::kNamespaceX500, Uuid::kNamespaceDns, Uuid::kNamespaceOid};
    CHECK(*ordered.begin() == Uuid::kNamespaceDns);
}

// ===================================================================================================
// Delegates
// ===================================================================================================
namespace {
int timesTwo(int v) { return v * 2; }
int sumAll(FunctionRef<int(int)> fn, int count) {
    int total = 0;
    for (int i = 0; i < count; ++i) {
        total += fn(i);
    }
    return total;
}
struct Functor {
    int bias;
    int operator()(int v) const { return v + bias; }
};
} // namespace

CYSOKL_TEST(FunctionRef_AllCallableKinds) {
    static_assert(sizeof(FunctionRef<void()>) == 2 * sizeof(void*));
    CHECK_EQ(sumAll(timesTwo, 4), 12);   // free function
    CHECK_EQ(sumAll(&timesTwo, 4), 12);  // function pointer
    CHECK_EQ(sumAll([](int v) { return v * v; }, 4), 14);
    int calls = 0;
    auto mutableLambda = [&calls](int v) mutable {
        ++calls;
        return v;
    };
    CHECK_EQ(sumAll(mutableLambda, 3), 3);
    CHECK_EQ(calls, 3);
    const Functor f{10};
    CHECK_EQ(sumAll(f, 2), 21);
    FunctionRef<void(std::string&)> appender = [](std::string& s) { s += "!"; };
    std::string text = "hi";
    appender(text);
    CHECK_EQ(text, std::string("hi!"));
    FunctionRef<long(int)> widening = timesTwo; // return type conversion
    CHECK_EQ(widening(21), 42L);
    FunctionRef<void()> empty;
    CHECK(!empty);
    CHECK(static_cast<bool>(appender));
}

CYSOKL_TEST(SmallFunction_OwnershipNoAlloc) {
    Tracked::reset();
    {
        SmallFunction<int(int)> fn = [t = Tracked(5)](int v) { return v + t.value; };
        CHECK(static_cast<bool>(fn));
        CHECK_EQ(fn(1), 6);
        SmallFunction<int(int)> moved = std::move(fn);
        CHECK(!fn && static_cast<bool>(moved));
        CHECK_EQ(moved(2), 7);
        CHECK_EQ(Tracked::alive, 1);
        moved = nullptr;
        CHECK(!moved);
        CHECK_EQ(Tracked::alive, 0);
    }
    CHECK_EQ(Tracked::constructed, Tracked::destroyed);

    // Move-only captures and mutable state.
    SmallFunction<int()> counter = [p = std::make_unique<int>(0)]() mutable { return ++*p; };
    CHECK_EQ(counter(), 1);
    CHECK_EQ(counter(), 2);
    SmallFunction<int()> other;
    other = std::move(counter);
    CHECK_EQ(other(), 3);

    SmallFunction<int(int)> fromPtr = &timesTwo;
    CHECK_EQ(fromPtr(4), 8);
    int (*nullFn)(int) = nullptr;
    SmallFunction<int(int)> fromNull = nullFn;
    CHECK(!fromNull);

    SmallFunction<void(), 64> wide = [a = 1.0, b = 2.0, c = 3.0, d = 4.0, e = 5.0, f = 6.0] {
        CY_UNUSED(a + b + c + d + e + f);
    };
    wide();
    static_assert(sizeof(SmallFunction<void()>) <= 32 + 2 * sizeof(void*));
    static_assert(!std::is_copy_constructible_v<SmallFunction<void()>>);
    static_assert(std::is_nothrow_move_constructible_v<SmallFunction<void()>>);
}

// ===================================================================================================
// Assertion handler (multi-threaded) and CY_DEFER
// ===================================================================================================
CYSOKL_TEST(Assert_HandlerFromManyThreads) {
    AssertCounter counter;
    setAssertHandler(&countingHandler, &counter);
    std::vector<std::thread> threads;
    for (int t = 0; t < 8; ++t) {
        threads.emplace_back([] {
            for (int i = 0; i < 100; ++i) {
                const bool ok = CY_VERIFY_MSG(i < 0, "thread iteration %d", i);
                CY_UNUSED(ok);
            }
        });
    }
    for (std::thread& th : threads) {
        th.join();
    }
    setAssertHandler(nullptr);
    CHECK_EQ(counter.count.load(), CYSOKL_ENABLE_ASSERTS ? 800 : 0);
}

namespace {
int deferEarlyReturn(std::string& log, bool early) {
    CY_DEFER { log += "[outer]"; };
    {
        CY_DEFER { log += "[inner]"; };
        if (early) {
            return 1;
        }
    }
    log += "[body]";
    return 2;
}
} // namespace

CYSOKL_TEST(Defer_EarlyReturnAndNesting) {
    std::string log;
    CHECK_EQ(deferEarlyReturn(log, true), 1);
    CHECK_EQ(log, std::string("[inner][outer]"));
    log.clear();
    CHECK_EQ(deferEarlyReturn(log, false), 2);
    CHECK_EQ(log, std::string("[inner][body][outer]"));
}

int main(int argc, char** argv) {
    if (argc > 1 && std::strcmp(argv[1], "--death-result") == 0) {
#if CYSOKL_COMPILER_MSVC_ABI
        _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#endif
        setAssertHandler([](const AssertInfo&, void*) { return AssertAction::Continue; });
        const Result<int> r = Status(ErrorCode::NotFound, "missing");
        const int v = r.value(); // must abort
        CY_UNUSED(v);
        return 0; // reaching this line means the contract is broken
    }
    gSelfPath = argv[0];
    return cysokl::test::runAll("types_and_diag", argc, argv);
}
