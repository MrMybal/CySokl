// CySokl - Contracts.cpp
// Jalon 0 contracts: primitive sizes, macros, endianness, alignment, allocation hooks, scope guards,
// assertion plumbing and runtime CPU/SIMD detection.
//
// Copyright (c) 2026 MrMybal CyberAlien - MIT License

// The umbrella header comes first so that the OS-header leak checks below are meaningful.
#include "cysokl/CySokl.h"

#if defined(_WINDOWS_) || defined(_INC_WINDOWS) || defined(_WINDEF_) || defined(_WINBASE_)
#error "CySokl public headers leaked <windows.h>"
#endif
// POSIX headers cannot be checked this way: libstdc++ itself pulls <pthread.h> through <memory> and
// glibc's <stdlib.h> pulls <sys/types.h>. The ctest `cysokl_header_hygiene` verifies instead that no
// CySokl header includes any OS header directly.

#include "TestHarness.h"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <string>
#include <type_traits>

using namespace cysokl;

namespace {
const char* gSelfPath = nullptr;
}

// ===================================================================================================
// Allocation hooks: MUST be the first test (hooks can only be installed before the first allocation).
// ===================================================================================================
namespace {
std::atomic<int> gHookAllocs{0};
std::atomic<int> gHookFrees{0};

/// malloc-based aligned allocation: the raw pointer is stored in front of the aligned block.
void* testHookAlloc(usize size, usize alignment, void* user) {
    CY_UNUSED(user);
    gHookAllocs.fetch_add(1, std::memory_order_relaxed);
    void* raw = std::malloc(size + alignment + sizeof(void*));
    if (raw == nullptr) {
        return nullptr;
    }
    void** aligned = reinterpret_cast<void**>(alignPtrUp(static_cast<unsigned char*>(raw) + sizeof(void*), alignment));
    aligned[-1] = raw;
    return aligned;
}
void testHookFree(void* ptr, void* user) {
    CY_UNUSED(user);
    gHookFrees.fetch_add(1, std::memory_order_relaxed);
    std::free(static_cast<void**>(ptr)[-1]);
}
} // namespace

CYSOKL_TEST(AllocatorHooks_InstallBeforeFirstUse) {
    CHECK(!allocatorInUse());
    AllocatorHooks incomplete;
    incomplete.allocate = &testHookAlloc;
    CHECK(!setAllocatorHooks(&incomplete)); // deallocate missing -> refused

    AllocatorHooks hooks;
    hooks.allocate = &testHookAlloc;
    hooks.deallocate = &testHookFree;
    REQUIRE(setAllocatorHooks(&hooks));

    void* p = alignedAlloc(100, 256);
    REQUIRE(p != nullptr);
    CHECK(isPtrAligned(p, 256));
    std::memset(p, 0xAB, 100);
    alignedFree(p);
    CHECK_EQ(gHookAllocs.load(), 1);
    CHECK_EQ(gHookFrees.load(), 1);
    CHECK(allocatorInUse());

    // Memory was handed out: the allocator can no longer be swapped or removed.
    CHECK(!setAllocatorHooks(nullptr));
    CHECK(!setAllocatorHooks(&hooks));
}

// ===================================================================================================
// Platform & primitives
// ===================================================================================================
CYSOKL_TEST(Platform_ExactlyOneOsArchCompiler) {
    constexpr int os = CYSOKL_OS_WINDOWS + CYSOKL_OS_LINUX + CYSOKL_OS_ANDROID + CYSOKL_OS_MACOS + CYSOKL_OS_IOS +
                       CYSOKL_OS_FREEBSD + CYSOKL_OS_EMSCRIPTEN;
    constexpr int arch = CYSOKL_ARCH_X64 + CYSOKL_ARCH_X86 + CYSOKL_ARCH_ARM64 + CYSOKL_ARCH_ARM32 +
                         CYSOKL_ARCH_WASM + CYSOKL_ARCH_RISCV64;
    constexpr int compiler = CYSOKL_COMPILER_MSVC + CYSOKL_COMPILER_CLANG + CYSOKL_COMPILER_GCC;
    static_assert(os == 1 && arch == 1 && compiler == 1);
    static_assert(CYSOKL_ARCH_64BIT == (sizeof(void*) == 8 ? 1 : 0));
    static_assert(!(CYSOKL_COMPILER_CLANG_CL && !CYSOKL_COMPILER_CLANG));
    static_assert(CYSOKL_OS_POSIX == !CYSOKL_OS_WINDOWS);
#if defined(NDEBUG)
    static_assert(CYSOKL_DEBUG == 0);
#else
    static_assert(CYSOKL_DEBUG == 1);
#endif
    CHECK(std::strlen(CYSOKL_OS_NAME) > 0);
    CHECK(std::strlen(CYSOKL_ARCH_NAME) > 0);
    CHECK(std::strlen(CYSOKL_COMPILER_NAME) > 0);
    std::printf("       target: %s / %s / %s %d, exceptions=%d rtti=%d asan=%d\n", CYSOKL_OS_NAME, CYSOKL_ARCH_NAME,
                CYSOKL_COMPILER_NAME, static_cast<int>(CYSOKL_COMPILER_VERSION), CYSOKL_HAS_EXCEPTIONS, CYSOKL_HAS_RTTI,
                CYSOKL_ASAN_ACTIVE);
}

CYSOKL_TEST(Primitives_SizesAndLiterals) {
    static_assert(sizeof(i8) == 1 && sizeof(i16) == 2 && sizeof(i32) == 4 && sizeof(i64) == 8);
    static_assert(sizeof(u8) == 1 && sizeof(u16) == 2 && sizeof(u32) == 4 && sizeof(u64) == 8);
    static_assert(sizeof(f32) == 4 && sizeof(f64) == 8);
    static_assert(sizeof(usize) == sizeof(void*) && sizeof(isize) == sizeof(void*));
    static_assert(std::is_signed_v<isize> && std::is_unsigned_v<usize>);
    static_assert(sizeof(byte) == 1);
    static_assert(4_KB == 4096 && 1_MB == 1048576 && 2_GB == 2147483648ull);
    static_assert(std::is_same_v<decltype(1_KB), u64>);
    static_assert(std::is_same_v<cysokl::primitives::u32, std::uint32_t>);
    CHECK(true);
}

// ===================================================================================================
// Macros
// ===================================================================================================
namespace {
struct NonCopyable {
    NonCopyable() = default;
    CY_NON_COPYABLE(NonCopyable);
    CY_DEFAULT_MOVABLE(NonCopyable);
};
struct Pinned {
    Pinned() = default;
    CY_NON_COPYABLE_NON_MOVABLE(Pinned);
};
CY_FORCEINLINE int forcedAdd(int a, int b) { return a + b; }
CY_NOINLINE int notInlined(int a) { return a * 3; }
struct alignas(CY_CACHELINE_SIZE) CacheAligned {
    int v;
};
struct EmptyTag {};
struct WithEmpty {
    int value;
    CY_NO_UNIQUE_ADDRESS EmptyTag tag;
};
} // namespace

CYSOKL_TEST(Macros_Basics) {
    static_assert(!std::is_copy_constructible_v<NonCopyable> && std::is_nothrow_move_constructible_v<NonCopyable>);
    static_assert(!std::is_copy_constructible_v<Pinned> && !std::is_move_constructible_v<Pinned>);
    CHECK(std::strcmp(CY_STRINGIFY(hello), "hello") == 0);
    CHECK(std::strcmp(CY_STRINGIFY(CYSOKL_VERSION_MAJOR), "0") == 0);
    const int CY_CONCAT(joined, Name) = 7;
    CHECK_EQ(joinedName, 7);
    int arr[17] = {};
    static_assert(CY_ARRAY_COUNT(arr) == 17);
    CY_UNUSED(arr);
    [[maybe_unused]] const int CY_ANON_VAR(anon_) = 1;
    [[maybe_unused]] const int CY_ANON_VAR(anon_) = 2; // distinct generated names
    CHECK_EQ(forcedAdd(2, 3), 5);
    CHECK_EQ(notInlined(4), 12);
    CHECK(CY_LIKELY(forcedAdd(1, 1) == 2));
    CHECK(!CY_UNLIKELY(forcedAdd(1, 1) == 3));
    static_assert(alignof(CacheAligned) == CY_CACHELINE_SIZE && CY_CACHELINE_SIZE >= 64);
    static_assert(sizeof(WithEmpty) == sizeof(int)); // CY_NO_UNIQUE_ADDRESS works on every compiler
    CacheAligned values[3] = {};
    for (const CacheAligned& v : values) {
        CHECK(isPtrAligned(&v, CY_CACHELINE_SIZE));
    }
    int x = 41;
    int* px = static_cast<int*>(CY_ASSUME_ALIGNED(&x, alignof(int)));
    CY_PREFETCH(px);
    CHECK_EQ(*px + 1, 42);
}

// ===================================================================================================
// Endianness
// ===================================================================================================
CYSOKL_TEST(Endian_SwapsAndLoads) {
    static_assert(bswap16(0x1234u) == 0x3412u);
    static_assert(bswap32(0x12345678u) == 0x78563412u);
    static_assert(bswap64(0x0102030405060708ull) == 0x0807060504030201ull);
    static_assert(byteSwap(byteSwap(0x1122334455667788ull)) == 0x1122334455667788ull);
    static_assert(byteSwap(static_cast<i16>(0x0102)) == static_cast<i16>(0x0201));
    static_assert(kLittleEndian != kBigEndian);
    static_assert(toLittleEndian(fromLittleEndian(0xDEADBEEFu)) == 0xDEADBEEFu);

    // Runtime path (non-constexpr) must agree with the constexpr path.
    volatile u32 runtime32 = 0x12345678u;
    volatile u64 runtime64 = 0x0102030405060708ull;
    volatile u16 runtime16 = 0xA1B2u;
    CHECK_EQ(bswap32(runtime32), 0x78563412u);
    CHECK_EQ(bswap64(runtime64), 0x0807060504030201ull);
    CHECK_EQ(bswap16(runtime16), static_cast<u16>(0xB2A1u));

    // Unaligned loads in both orders from a fixed byte image.
    alignas(8) const unsigned char raw[17] = {0xFF, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08,
                                              0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x10};
    const unsigned char* odd = raw + 1; // deliberately misaligned
    CHECK_EQ(loadLE16(odd), static_cast<u16>(0x0201u));
    CHECK_EQ(loadBE16(odd), static_cast<u16>(0x0102u));
    CHECK_EQ(loadLE32(odd), 0x04030201u);
    CHECK_EQ(loadBE32(odd), 0x01020304u);
    CHECK_EQ(loadLE64(odd), 0x0807060504030201ull);
    CHECK_EQ(loadBE64(odd), 0x0102030405060708ull);

    unsigned char out[9] = {};
    storeLE32(out + 1, 0xAABBCCDDu);
    CHECK(out[1] == 0xDD && out[2] == 0xCC && out[3] == 0xBB && out[4] == 0xAA);
    storeBE64(out + 1, 0x1122334455667788ull);
    CHECK(out[1] == 0x11 && out[8] == 0x88);
    CHECK_EQ(loadBE64(out + 1), 0x1122334455667788ull);
    storeLE16(out, 0xBEEF);
    CHECK_EQ(loadLE16(out), static_cast<u16>(0xBEEF));
    storeBE16(out, 0xBEEF);
    CHECK(out[0] == 0xBE && out[1] == 0xEF);

    // IEEE floats travel bit-exactly.
    unsigned char fbuf[8];
    storeLE<f64>(fbuf, -1234.5678);
    CHECK_EQ(loadLE<f64>(fbuf), -1234.5678);
    storeBE<f32>(fbuf, 3.5f);
    CHECK(fbuf[0] == 0x40 && fbuf[1] == 0x60 && fbuf[2] == 0x00 && fbuf[3] == 0x00); // 3.5f = 0x40600000
    CHECK_EQ(loadBE<f32>(fbuf), 3.5f);
}

// ===================================================================================================
// BitFlags & bit manipulation
// ===================================================================================================
namespace flagsns {
enum class Access : u8 { None = 0, Read = 1u << 0, Write = 1u << 1, Exec = 1u << 2, All = 7 };
CY_ENABLE_BITFLAGS(Access);
} // namespace flagsns

CYSOKL_TEST(BitFlags_Operators) {
    using flagsns::Access;
    constexpr Access rw = Access::Read | Access::Write;
    static_assert(toUnderlying(rw) == 3);
    static_assert(hasAny(rw, Access::Read) && hasAll(rw, Access::Read | Access::Write));
    static_assert(!hasAll(rw, Access::All) && hasNone(rw, Access::Exec));
    static_assert((rw & Access::Write) == Access::Write);
    static_assert((rw ^ Access::Read) == Access::Write);
    static_assert((~Access::None & Access::All) == Access::All);
    static_assert(isEmpty(Access::None) && !isEmpty(rw));
    static_assert(withFlags(rw, Access::Write, false) == Access::Read);
    static_assert(withFlags(Access::None, Access::Exec, true) == Access::Exec);
    static_assert(ScopedEnum<Access>);
    Access a = Access::None;
    a |= Access::Exec;
    a |= Access::Read;
    CHECK(hasAll(a, Access::Exec | Access::Read));
    a &= ~Access::Exec;
    CHECK(a == Access::Read);
    a ^= Access::All;
    CHECK(a == (Access::Write | Access::Exec));
}

CYSOKL_TEST(BitOps_Constexpr) {
    static_assert(popcount(0xF0F0u) == 8 && popcount(u64{0}) == 0 && popcount(~u64{0}) == 64);
    static_assert(countLeadingZeros(u32{1}) == 31 && countLeadingZeros(u32{0}) == 32);
    static_assert(countTrailingZeros(u64{0x100}) == 8 && countTrailingZeros(u8{0}) == 8);
    static_assert(isPow2(64u) && !isPow2(0u) && !isPow2(96u));
    static_assert(nextPow2(0u) == 1u && nextPow2(1u) == 1u && nextPow2(17u) == 32u && nextPow2(64u) == 64u);
    static_assert(log2Floor(1u) == 0 && log2Floor(1023u) == 9 && log2Floor(1024u) == 10);
    static_assert(log2Ceil(1u) == 0 && log2Ceil(1023u) == 10 && log2Ceil(1025u) == 11);
    static_assert(rotateLeft(0x80000001u, 1) == 0x00000003u && rotateRight(u8{0x01}, 1) == u8{0x80});
    static_assert(lowBitsMask<u32>(0) == 0 && lowBitsMask<u32>(5) == 31 && lowBitsMask<u64>(64) == ~u64{0});
    static_assert(alignUp(13, 8) == 16 && alignUp(16, 8) == 16 && alignUp(u64{1}, 4096) == 4096);
    static_assert(alignDown(13, 8) == 8 && alignDown(u16{4095}, 4096) == 0);
    static_assert(isAligned(64u, 64u) && !isAligned(65u, 64u));
    alignas(64) char buffer[256];
    char* misaligned = buffer + 3;
    CHECK(alignPtrUp(misaligned, 64) == buffer + 64);
    CHECK(alignPtrDown(misaligned, 64) == buffer);
    CHECK(isPtrAligned(buffer, 64) && !isPtrAligned(misaligned, 2));
}

// ===================================================================================================
// Version
// ===================================================================================================
CYSOKL_TEST(Version_HeaderMatchesLibrary) {
    CHECK(linkedVersion() == kCySoklVersion);
    CHECK(std::strcmp(versionString(), CYSOKL_VERSION_STRING) == 0);
    static_assert(Version{1, 2, 3} < Version{1, 3, 0} && Version{2, 0, 0} > Version{1, 99, 99});
    static_assert(Version::fromPacked(Version{7, 8, 9}.packed()) == Version{7, 8, 9});
    static_assert(Version{1, 4, 0}.isCompatibleWith(Version{1, 2, 5}));
    static_assert(!Version{2, 0, 0}.isCompatibleWith(Version{1, 0, 0}));
    static_assert(!Version{1, 1, 0}.isCompatibleWith(Version{1, 2, 0}));
    static_assert(CYSOKL_VERSION == CYSOKL_VERSION_MAJOR * 1000000 + CYSOKL_VERSION_MINOR * 10000 + CYSOKL_VERSION_PATCH);
}

// ===================================================================================================
// Aligned allocation (the counting hooks of the first test stay active for the whole process)
// ===================================================================================================
namespace {
struct alignas(64) Wide {
    float lanes[16];
    explicit Wide(float v) noexcept {
        for (float& l : lanes) {
            l = v;
        }
    }
};
} // namespace

CYSOKL_TEST(AlignedAlloc_AlignmentAndTypedHelpers) {
    CHECK(alignedAlloc(0, 64) == nullptr);
    CHECK(alignedAlloc(64, 48) == nullptr); // not a power of two
    alignedFree(nullptr);                   // no-op

    void* p = alignedAlloc(1000);
    REQUIRE(p != nullptr);
    CHECK(isPtrAligned(p, kDefaultAlignment));
    std::memset(p, 0x5A, 1000);
    alignedFree(p);

    Wide* w = alignedNew<Wide>(2.5f);
    REQUIRE(w != nullptr);
    CHECK(isPtrAligned(w, 64));
    CHECK_EQ(w->lanes[15], 2.5f);
    alignedDelete(w);

    AlignedUniquePtr<Wide> u = makeAlignedUnique<Wide>(1.0f);
    REQUIRE(u != nullptr);
    CHECK(isPtrAligned(u.get(), 64));
    CHECK_EQ(u->lanes[0], 1.0f);
}

// ===================================================================================================
// Scope guards
// ===================================================================================================
CYSOKL_TEST(ScopeGuard_DeferOrderAndDismiss) {
    std::string trace;
    {
        CY_DEFER { trace += 'a'; };
        CY_DEFER { trace += 'b'; };
        trace += '0';
    }
    CHECK_EQ(trace, std::string("0ba")); // LIFO

    int calls = 0;
    {
        auto guard = makeScopeGuard([&] { ++calls; });
        CHECK(guard.active());
        guard.dismiss();
        CHECK(!guard.active());
    }
    CHECK_EQ(calls, 0);

    {
        auto first = makeScopeGuard([&] { ++calls; });
        auto moved = std::move(first);
        CHECK(!first.active() && moved.active());
    }
    CHECK_EQ(calls, 1); // ran exactly once, from the moved-to guard
}

// ===================================================================================================
// Assertions
// ===================================================================================================
namespace {
struct AssertLog {
    int count = 0;
    AssertKind lastKind = AssertKind::Assert;
    std::string lastMessage;
    std::string lastExpression;
    int lastLine = 0;
};
AssertAction recordingHandler(const AssertInfo& info, void* user) {
    auto* log = static_cast<AssertLog*>(user);
    ++log->count;
    log->lastKind = info.kind;
    log->lastMessage = info.message;
    log->lastExpression = info.expression;
    log->lastLine = info.line;
    return AssertAction::Continue;
}
int sideEffect(int& counter) { return ++counter; }
} // namespace

CYSOKL_TEST(Assert_InjectableHandler) {
    AssertLog log;
    const AssertHandler previous = setAssertHandler(&recordingHandler, &log);
    CHECK(previous == &defaultAssertHandler);
    CHECK(assertHandler() == &recordingHandler);

    int counter = 0;
#if CYSOKL_ENABLE_ASSERTS
    CY_ASSERT(sideEffect(counter) == 0);
    CHECK_EQ(log.count, 1);
    CHECK(log.lastKind == AssertKind::Assert);
    CHECK(log.lastExpression.find("sideEffect") != std::string::npos);
    CY_ASSERT_MSG(counter == 5, "counter=%d expected=%d", counter, 5);
    CHECK_EQ(log.lastMessage, std::string("counter=1 expected=5"));
    CHECK_EQ(counter, 1);
#else
    CY_ASSERT(sideEffect(counter) == 0); // not evaluated
    CHECK_EQ(counter, 0);
    counter = 1;
#endif
    // CY_VERIFY always evaluates its expression.
    const bool verified = CY_VERIFY(sideEffect(counter) == 2);
    CHECK(verified);
    CHECK_EQ(counter, 2);
    const int before = log.count;
    const bool failedVerify = CY_VERIFY(counter == 3);
    CHECK(!failedVerify);
    CHECK_EQ(log.count, before + (CYSOKL_ENABLE_ASSERTS ? 1 : 0));

    // CY_ENSURE: all builds, reported once per call site, yields the condition.
    const int beforeEnsure = log.count;
    int ensureFailures = 0;
    for (int i = 0; i < 5; ++i) {
        if (!CY_ENSURE_MSG(i < 0, "iteration %d", i)) {
            ++ensureFailures;
        }
    }
    CHECK_EQ(ensureFailures, 5);
    // A Shipping build keeps the condition and reports nothing (CYSOKL_ENABLE_ENSURES is 0).
#if CYSOKL_ENABLE_ENSURES
    CHECK_EQ(log.count, beforeEnsure + 1);
    CHECK(log.lastKind == AssertKind::Ensure);
    CHECK_EQ(log.lastMessage, std::string("iteration 0"));
#else
    CHECK_EQ(log.count, beforeEnsure);
#endif
    CHECK(CY_ENSURE(counter == 2));

    setAssertHandler(nullptr);
    CHECK(assertHandler() == &defaultAssertHandler);
}

namespace {
AssertAction continuingPanicHandler(const AssertInfo& info, void*) {
    std::fprintf(stderr, "[death-test] handler saw kind=%d message='%s'\n", static_cast<int>(info.kind), info.message);
    return AssertAction::Continue; // must NOT prevent the abort
}
int runPanicChild() {
#if CYSOKL_COMPILER_MSVC_ABI
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT); // no CRT dialog in CI
#endif
    setAssertHandler(&continuingPanicHandler);
    CY_PANIC("fatal %s", "error");
    // Unreachable: CY_PANIC is [[noreturn]]. Returning 0 would signal a broken contract.
}
} // namespace

CYSOKL_TEST(Assert_PanicAlwaysAborts) {
    REQUIRE(gSelfPath != nullptr);
#if CYSOKL_OS_WINDOWS
    const std::string cmd = std::string("\"\"") + gSelfPath + "\" --death-panic\"";
#else
    const std::string cmd = std::string("\"") + gSelfPath + "\" --death-panic";
#endif
    std::fflush(stdout);
    const int rc = std::system(cmd.c_str());
    CHECK(rc != 0);
}

// ===================================================================================================
// CPU / SIMD detection
// ===================================================================================================
CYSOKL_TEST(Cpu_DetectionIsConsistent) {
    const CpuInfo& info = cpuInfo();
    CHECK(&info == &cpuInfo()); // cached
    CHECK(info.logicalCores >= 1);
    CHECK(info.physicalCores >= 1 && info.physicalCores <= info.logicalCores);
    CHECK(info.cacheLineSize >= 16 && info.cacheLineSize <= 256 && isPow2(info.cacheLineSize));
    CHECK(info.supports(CpuBackend::Scalar));
    CHECK(info.supports(info.bestBackend));
    CHECK(hasAll(info.features, requiredFeatures(info.bestBackend)));
    CHECK(info.vendor[0] != '\0');

#if CYSOKL_ARCH_X64
    CHECK(info.architecture == Architecture::X64);
    CHECK(info.has(CpuFeature::Sse2)); // architectural baseline
    CHECK(info.bestBackend != CpuBackend::Scalar);
    CHECK(!info.supports(CpuBackend::Neon));
#elif CYSOKL_ARCH_ARM64
    CHECK(info.architecture == Architecture::Arm64);
    CHECK(info.has(CpuFeature::Neon));
    CHECK(info.bestBackend == CpuBackend::Neon || info.bestBackend == CpuBackend::Sve);
    CHECK(!info.supports(CpuBackend::Avx2));
#endif

    // Feature implications: OS state support gates every AVX feature.
    if (info.has(CpuFeature::Avx)) {
        CHECK(info.osSupportsAvx);
    }
    if (info.has(CpuFeature::Avx2) || info.has(CpuFeature::Fma) || info.has(CpuFeature::F16c)) {
        CHECK(info.has(CpuFeature::Avx));
    }
    if (info.has(CpuFeature::Avx512F)) {
        CHECK(info.osSupportsAvx512 && info.has(CpuFeature::Avx));
    }
    if (info.has(CpuFeature::Avx512BW) || info.has(CpuFeature::Avx512VL) || info.has(CpuFeature::Avx512DQ)) {
        CHECK(info.has(CpuFeature::Avx512F));
    }
    if (info.has(CpuFeature::Sve)) {
        CHECK(info.has(CpuFeature::Neon));
    }
    // Tier nesting.
    if (info.supports(CpuBackend::Avx512)) {
        CHECK(info.supports(CpuBackend::Avx2));
    }
    if (info.supports(CpuBackend::Avx2)) {
        CHECK(info.supports(CpuBackend::Sse42));
    }
    if (info.supports(CpuBackend::Sse42)) {
        CHECK(info.supports(CpuBackend::Sse2));
    }

    // Whatever the compiler was allowed to emit must be supported by the running CPU.
#if CYSOKL_SIMD_AVX2
    CHECK(info.has(CpuFeature::Avx2));
#endif
#if CYSOKL_SIMD_AVX512
    CHECK(info.has(CpuFeature::Avx512F));
#endif

    std::printf("       cpu: %s | %s | %s | best=%s | %u logical / %u physical | line=%u L1d=%u L2=%u L3=%u\n",
                toString(info.architecture), info.vendor, info.brand, toString(info.bestBackend), info.logicalCores,
                info.physicalCores, info.cacheLineSize, info.l1DataCacheBytes, info.l2CacheBytes, info.l3CacheBytes);
    std::printf("       features:");
    for (u32 b = 0; b < 64; ++b) {
        const auto f = static_cast<CpuFeature>(1ull << b);
        if (info.has(f)) {
            std::printf(" %s", toString(f));
        }
    }
    std::printf("\n");
}

CYSOKL_TEST(Cpu_BackendClamp) {
    const CpuBackend best = cpuInfo().bestBackend;
    resetMaxCpuBackend();
    CHECK(activeCpuBackend() == best);
    CHECK(setMaxCpuBackend(CpuBackend::Scalar) == CpuBackend::Scalar);
    CHECK(activeCpuBackend() == CpuBackend::Scalar);
#if CYSOKL_ARCH_X86_FAMILY
    CHECK(setMaxCpuBackend(CpuBackend::Sse2) == CpuBackend::Sse2);
    CHECK(setMaxCpuBackend(CpuBackend::Avx512) == best); // limit above best -> best
    CHECK(setMaxCpuBackend(CpuBackend::Neon) == best);   // foreign family ignored
#elif CYSOKL_ARCH_ARM64
    CHECK(setMaxCpuBackend(CpuBackend::Neon) == CpuBackend::Neon);
    CHECK(setMaxCpuBackend(CpuBackend::Avx2) == best);
#endif
    resetMaxCpuBackend();
    CHECK(activeCpuBackend() == best);
}

CYSOKL_TEST(Cpu_NamesRoundTrip) {
    constexpr CpuBackend all[] = {CpuBackend::Scalar, CpuBackend::Sse2, CpuBackend::Sse42, CpuBackend::Avx2,
                                  CpuBackend::Avx512, CpuBackend::Neon, CpuBackend::Sve};
    for (const CpuBackend b : all) {
        CpuBackend parsed = CpuBackend::Scalar;
        CHECK(parseCpuBackend(toString(b), parsed));
        CHECK(parsed == b);
    }
    CpuBackend parsed = CpuBackend::Scalar;
    CHECK(parseCpuBackend("AVX2", parsed) && parsed == CpuBackend::Avx2);
    CHECK(parseCpuBackend("sse4.2", parsed) && parsed == CpuBackend::Sse42);
    CHECK(!parseCpuBackend("avx3000", parsed));
    CHECK(!parseCpuBackend(nullptr, parsed));
    CHECK(std::strcmp(toString(CpuFeature::Avx512BW), "avx512bw") == 0);
    CHECK(std::strcmp(toString(CpuFeature::Sse2 | CpuFeature::Avx), "multiple") == 0);
    CHECK(std::strcmp(toString(Architecture::Arm64), "arm64") == 0);
    cpuRelax(); // must be harmless
    CHECK(requiredFeatures(CpuBackend::Scalar) == CpuFeature::None);
    CHECK(hasAll(requiredFeatures(CpuBackend::Avx512), requiredFeatures(CpuBackend::Avx2)));
}

int main(int argc, char** argv) {
    if (argc > 1 && std::strcmp(argv[1], "--death-panic") == 0) {
        return runPanicChild();
    }
    gSelfPath = argv[0];
    return cysokl::test::runAll("contracts", argc, argv);
}
