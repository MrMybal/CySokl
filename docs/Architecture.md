# CySokl — Architecture

CySokl is the lowest layer of the Cyngine stack: a standalone C++20 library (static by default,
shared with `CYSOKL_BUILD_SHARED=ON`) with **zero external dependency** (standard library + compiler intrinsics only) that every other Cyngine
component builds on.

```text
CySokl        types, macros, CPU/SIMD detection, Name, Uuid, Result, low-level containers, Assert
   │
CySkalyr      SIMD 3D/4D maths (runtime dispatch on cysokl::activeCpuBackend())
   │
Cyngine Core  modules, plugins, hot-reload, job system, memory, profiling, logs, crash, CVars
```

## Scope

| CySokl does | CySokl does NOT |
|---|---|
| OS / architecture / compiler / DLL-export macros | 3D maths (CySkalyr) |
| Runtime CPU + OS SIMD detection, dispatch tier | Job system, logger, plugin manager (Cyngine Core) |
| Fixed-width primitives, `BitFlags`, bit operations | Serialisation (CyKive) |
| Generational handles + `HandlePool` | Windowing / OS abstraction (CySlyn) |
| `Status` / `Result<T>` without mandatory exceptions | General-purpose allocators (Cyngine Core plugs in via hooks) |
| `Uuid` v4 / v5, XXH64, FNV-1a, `Name` interning | |
| `SmallVector`, `FixedVector`, `RingBuffer`, `SpscRingBuffer`, bitsets, `FunctionRef`, `SmallFunction` | |
| `alignedAlloc` + allocation hooks, `CY_DEFER`, assertion macros with an injectable handler | |

## Layout

```text
include/cysokl/
  CySokl.h                  umbrella header
  platform/  Platform.h     CYSOKL_OS_* / CYSOKL_ARCH_* / CYSOKL_COMPILER_* / CYSOKL_DEBUG / SIMD baseline
             Macros.h       CY_FORCEINLINE, CY_LIKELY, CY_ASSUME, CY_DLL_EXPORT, CY_ALIGN, CY_NON_COPYABLE, ...
             Endian.h       bswap16/32/64, loadLE/BE, storeLE/BE (unaligned-safe)
             Cpu.h          CpuInfo, CpuFeature, CpuBackend, activeCpuBackend()
  types/     Primitives.h   i8..u64, f32, f64, usize, isize, byte, 4_KB / 16_MB / 2_GB
             BitFlags.h     CY_ENABLE_BITFLAGS, hasAny/hasAll, popcount/clz/ctz, alignUp, nextPow2, ...
             Version.h      CYSOKL_VERSION_*, Version, linkedVersion()
             Status.h       ErrorCode, Status, Result<T>, CY_TRY, CY_TRY_ASSIGN
             Handle.h       GenHandle<Tag, IndexBits, GenBits>, GenHandle64<Tag>
             HandlePool.h   O(1) generational slot allocator (ABA-proof, slot retirement)
             Uuid.h         Uuid (v4, v5, parse, format, constexpr literals)
             Delegate.h     FunctionRef<Sig>, SmallFunction<Sig, InlineBytes>
  hash/      Hash.h         xxh64 (one-shot, streaming, constexpr), fnv1a32/64, hashMix, hashCombine
             Name.h         interned strings, 4 bytes, O(1) compare, lock-free lookups
  containers/Span.h         Span, ByteSpan, StrView, subspanClamped
             SmallVector.h  SBO vector
             FixedVector.h  fixed-capacity inline vector
             RingBuffer.h   RingBuffer<T>, SpscRingBuffer<T>
             Bitset.h       FixedBitset<N>, DynamicBitset
             detail/        shared element-lifetime algorithms
  memory/    AlignedAlloc.h alignedAlloc/alignedFree, AllocatorHooks, alignedNew, AlignedUniquePtr
             ScopeGuard.h   ScopeGuard, makeScopeGuard, CY_DEFER
  diag/      Assert.h       CY_ASSERT, CY_ASSERT_MSG, CY_VERIFY, CY_ENSURE, CY_PANIC, setAssertHandler
src/                        OS-specific code (the ONLY place where <windows.h>, <unistd.h>, sysctl... appear)
tests/                      contracts, regressions, measurements, consumer project
examples/                   CpuDetectAndHandles, InternedNamesAndUuid, ZeroAllocContainers
scripts/                    build.py, validate.py, build_android.py
```

## Design rules

1. **Header hygiene.** Public headers include only the C++ standard library (and `<stdlib.h>` for
   MSVC byte-swap intrinsics). A CTest (`cysokl_header_hygiene`) and `scripts/validate.py` reject
   any OS header in `include/cysokl/`. Every public header is also compiled alone, twice, with
   warnings as errors (`cysokl_header_check`).
2. **Baseline code generation.** No `-march=native`, no `-ffast-math`, no `/fp:fast` (CMake fails
   when they appear in a top-level build). Wider SIMD is a *runtime* decision (`Cpu.h`).
3. **No mandatory exceptions.** Errors are values (`Status`, `Result<T>`); contract violations go
   through `Assert.h`. The library and every header compile with `-fno-exceptions` /
   `_HAS_EXCEPTIONS=0` (`cysokl_no_exceptions_smoke`). Containers still give the strong guarantee
   when element types *do* throw.
4. **Allocation is observable.** Every heap allocation made by CySokl goes through
   `cysokl::alignedAlloc`, which Cyngine Core can redirect with `setAllocatorHooks()` at startup.
5. **Thread safety is explicit.** `cpuInfo()`, `Name`, `Uuid::generateV4()`, the assert handler
   and the allocation hooks are thread-safe; containers are not (except `SpscRingBuffer`, which is
   single-producer / single-consumer by contract).
6. **Portable ABI.** Sizes are pinned by `static_assert` (`Name` = 4 bytes, `GenHandle` = 4,
   `GenHandle64` = 8, `Uuid` = 16, `Status` = 2 pointers). Hash values (XXH64, FNV-1a) and UUID v5
   values are identical on every platform and safe to persist; `Name` ids are per-process.

## Runtime components

| Component | Synchronisation | Notes |
|---|---|---|
| `cpuInfo()` | C++ magic static | Detected once; `activeCpuBackend()` is a relaxed atomic read |
| `Name` table | lock-free reads, per-shard mutex for inserts | 32 exact + 32 case-folded shards, 64 KiB pages never freed |
| Assert handler | spin lock around a `{handler, user}` pair | re-entrancy guarded per thread |
| Allocation hooks | atomic pointer, frozen after the first allocation | |
| `Uuid::generateV4` | OS CSPRNG (`rand_s` / `getrandom` / `arc4random_buf`) | |

## Platforms

Windows x64 (MSVC, clang-cl), Linux x64 (GCC, Clang), macOS (arm64 / x64, AppleClang), Android
arm64 (NDK). The Linux/Android ARM64 paths (HWCAP, `CTR_EL0`, `/proc/cpuinfo`, `ro.soc.*`) run on
real hardware in the validation; the Windows ARM64 path (`IsProcessorFeaturePresent`) is
syntax-checked with clang-cl; the Apple path (`sysctl hw.optional.*`) has not been built yet (no
macOS toolchain on the validation machine) — see [Validation.md](Validation.md).
