# Consumer handoff — CySkalyr & Cyngine Core

Contract offered by **CySokl 0.3.0** to the layers built on top of it. Everything listed here is
implemented, tested (see [Validation.md](Validation.md)) and installed by
`cmake --install <build> --prefix <prefix>`.

## 1. Getting CySokl

### Installed package (recommended)

```cmake
find_package(CySokl 0.3 CONFIG REQUIRED)       # SameMajorVersion compatibility
target_link_libraries(CySkalyr PUBLIC CySokl::CySokl)
```

```bash
cmake -S CySokl -B CySokl/build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build CySokl/build
cmake --install CySokl/build --prefix CySokl/build/install
cmake -S CySkalyr -B CySkalyr/build -DCMAKE_PREFIX_PATH=<abs>/CySokl/build/install
```

Installed tree:

```text
<prefix>/include/cysokl/...                       public headers (no sources, no OS headers)
<prefix>/lib/cysokl.lib | libcysokl.a             (cysokld.lib / libcysokld.a in Debug)
<prefix>/bin/cysokl.dll | lib/libcysokl.so.0.3     shared build only (import library in lib/ on Windows)
<prefix>/lib/cmake/CySokl/CySoklConfig.cmake      + CySoklConfigVersion.cmake, CySoklTargets*.cmake
<prefix>/share/doc/CySokl/LICENSE, README.md
<prefix>/share/doc/CySokl/README.fr.md, VERSION.md, VERSION.fr.md
<prefix>/share/doc/CySokl/Documentation/Documentation.html + DocData/ + DocAI.md
```

`CySokl::CySokl` propagates: the include directory, `cxx_std_20`, and `Threads::Threads`
(found again by the package config through `find_dependency(Threads)`). Shared builds also
propagate `CYSOKL_SHARED=1`, and Shipping builds propagate `CYSOKL_BUILD_SHIPPING=1`.
Private warning and sanitizer flags are not exported to consumers.
`CYSOKL_TRACE_ENABLED` is also propagated. Instrumented packages resolve their common
shared CyInsightLib dependency through `find_dependency`; OFF packages have no SDK
dependency. Keep the exported target's mode in every consumer of instrumented templates.
The application owns the session and deploys its one tracing DLL/so; see the
[CyInsightLib integration](../Documentation/Documentation.html#/en/tracing).

### As a subdirectory

```cmake
set(CYSOKL_INSTALL OFF)          # defaults to ON only when CySokl is the top-level project
add_subdirectory(external/CySokl)
target_link_libraries(MyLib PUBLIC CySokl::CySokl)
```

Build policies enforced in a top-level CySokl build (and recommended for consumers): no
`-march=native`, no `-ffast-math` / `-Ofast` / `/fp:fast`, nothing downloaded at configure time.
When CySokl is a subproject of a build that uses such flags, CMake only warns.

### ⚠ One copy per process — static or shared build

CySokl has process-wide state: the `Name` table, the assert handler, the allocation hooks and
the CPU-info cache / backend clamp. Every module that links its **own** copy gets its own state
(ids of `Name` would not match across modules). Two supported setups:

| Setup | Build | When |
|---|---|---|
| **Static** (default) | `CYSOKL_BUILD_SHARED=OFF` → `cysokl.lib` / `libcysokl.a` | monolithic executables, tools, or when CySokl is linked into exactly one module (e.g. only the Core DLL) |
| **Shared** | `CYSOKL_BUILD_SHARED=ON` → `cysokl.dll` + import lib / `libcysokl.so.0.3` / `libcysokl.0.3.dylib` | Cyngine Core as a DLL + plugins / hot-reloadable modules that all link `CySokl::CySokl` |

With the shared build, `CySokl::CySokl` propagates `CYSOKL_SHARED=1`, so `CYSOKL_API` becomes
`dllimport` in consumers (default visibility on ELF / Mach-O; the library itself is built with
hidden visibility and exports only the `CYSOKL_API` surface). The test
`cysokl_shared_state_across_modules` loads a separate plugin shared library and verifies that the
executable and the plugin observe the same `Name` ids, the same assert handler (a `CY_ENSURE`
raised in the plugin reaches the executable's handler), the same `CpuInfo` object and backend
clamp, and the same allocator state.

Shared-build rules:

- Every module of a process must use the same CySokl build (one DLL / .so); never mix a static
  copy and the shared library in one process.
- Install the allocation hooks from the first module that runs (usually the executable or the
  Core bootstrap), before any `Name` / container allocation.
- Unloading a plugin is safe: `Name` strings live in the CySokl library, not in the plugin. Do not
  keep a function pointer from an unloaded plugin installed as the assert handler.
- Windows: ship `cysokl.dll` next to the executable (or on `PATH`); it is installed to `<prefix>/bin`.
- The SOVERSION is `MAJOR.MINOR` while the major version is 0 (every 0.x minor may change the ABI).

## 2. Contract for **CySkalyr** (SIMD maths)

### CPU dispatch

```cpp
#include <cysokl/platform/Cpu.h>

const cysokl::CpuBackend backend = cysokl::activeCpuBackend();   // cheap: relaxed atomic read
```

| `CpuBackend` | Guaranteed usable features (CPU **and** OS) | Compile the kernel TU with |
|---|---|---|
| `Scalar` | nothing | baseline |
| `Sse2` | SSE2 | baseline on x64 |
| `Sse42` | SSE2, SSE3, SSSE3, SSE4.1, SSE4.2, POPCNT | `-msse4.2 -mpopcnt` / (MSVC: baseline) |
| `Avx2` | Sse42 tier + AVX, AVX2, **FMA**, F16C, BMI1, BMI2, LZCNT (x86-64-v3) | `-mavx2 -mfma -mf16c -mbmi -mbmi2 -mlzcnt` / `/arch:AVX2` |
| `Avx512` | Avx2 tier + AVX-512 F, CD, BW, DQ, VL (x86-64-v4) | `-mavx512f -mavx512cd -mavx512bw -mavx512dq -mavx512vl` + Avx2 flags / `/arch:AVX512` |
| `Neon` | AdvSIMD (always on AArch64) | baseline on arm64 |
| `Sve` | Neon + SVE | `-march=armv8-a+sve` (kernel TU only) |

- `requiredFeatures(backend)` returns the exact `CpuFeature` mask of a tier; `cpuInfo().has(f)` /
  `hasCpuFeature(f)` test individual extensions (e.g. `ArmDotProd`, `ArmFp16`, `AesNi`, `Sve2`).
- AVX / AVX-512 are reported only when `XGETBV` shows the OS saves YMM / ZMM+opmask state
  (`cpuInfo().osSupportsAvx`, `osSupportsAvx512`); macOS lazy AVX-512 enabling is handled.
- Recommended pattern: one translation unit per ISA compiled with
  `set_source_files_properties(... COMPILE_OPTIONS ...)`, a function-pointer table filled once at
  initialisation from `activeCpuBackend()`, never `-march=native` globally.
- Testing fallbacks: `cysokl::setMaxCpuBackend(CpuBackend::Scalar)` (or `Sse2`, `Avx2`...) at
  run time, or the environment variable `CYSOKL_MAX_CPU_BACKEND=scalar|sse2|sse42|avx2|avx512|neon|sve`.
  A limit from the other ISA family is ignored (except `scalar`). Re-select your kernels after
  changing the limit.
- Compile-time knowledge of the *current TU* is available through `CYSOKL_SIMD_SSE2/SSE42/AVX2/AVX512/NEON/SVE`.
- `cpuInfo()`: `cacheLineSize`, `l1DataCacheBytes`, `l2CacheBytes`, `l3CacheBytes`,
  `logicalCores`, `physicalCores` for blocking / tiling decisions.
- Deterministic random numbers: `Pcg32` / `Xoshiro256` (`types/Random.h`) give the same integer
  sequence on every platform; build CySkalyr's vector / shape distributions on top of them.
- Safe conversions: `narrowCast`, `checkedCast`, `saturateCast` and the overflow-checked
  `add/sub/mulOverflow` (`types/Numeric.h`).

### Building blocks

| Need | CySokl |
|---|---|
| Fixed-width / IEEE-754 types | `f32`, `f64` (static_assert `is_iec559`), `i8..u64`, `usize` |
| SIMD-aligned storage | `CY_ALIGN(CY_SIMD_ALIGN)` (64), `alignedAlloc(bytes, 64)`, `alignedNew<T>`, `SmallVector<T,N>` honours `alignof(T)` |
| Inlining / calling convention | `CY_FORCEINLINE`, `CY_VECTORCALL` (MSVC/clang-cl x86), `CY_RESTRICT`, `CY_ASSUME_ALIGNED` |
| Optimiser facts | `CY_ASSUME`, `CY_LIKELY`, `CY_UNREACHABLE` |
| Byte order (file formats, GPU uploads) | `Endian.h`: `loadLE<f32>`, `storeBE<u32>`... |
| Flags (matrix properties, LWC options) | `CY_ENABLE_BITFLAGS`, `hasAny/hasAll` |
| Contracts | `CY_ASSERT_MSG` (debug), `CY_ENSURE` (always, non-fatal) |

Floating-point policy: CySokl is built with strict IEEE semantics (`/fp:precise`,
`-fno-fast-math`); CySkalyr should keep the same policy for its scalar reference paths so that
results are reproducible across machines.

## 3. Contract for **Cyngine Core**

### Crash handler / logger → `setAssertHandler`

```cpp
cysokl::AssertAction coreAssertHandler(const cysokl::AssertInfo& info, void* user) {
    auto& core = *static_cast<Core*>(user);
    core.log().write(level(info.kind), "{} failed: '{}' {} ({}:{}, {})", kind(info.kind),
                     info.expression, info.message, info.file, info.line, info.function);
    switch (info.kind) {
    case cysokl::AssertKind::Ensure: return cysokl::AssertAction::Continue;      // reported once per site
    case cysokl::AssertKind::Panic:  core.crash().writeMiniDump(); return cysokl::AssertAction::Abort;
    default: return cysokl::isDebuggerAttached() ? cysokl::AssertAction::Break : cysokl::AssertAction::Abort;
    }
}
cysokl::setAssertHandler(&coreAssertHandler, &core);   // thread-safe, returns the previous handler
```

- Called on the failing thread; may run concurrently on several threads.
- `AssertKind::Panic` (from `CY_PANIC`, `Result<T>::value()` on error, out-of-range `at()`,
  `FixedVector` overflow, out of memory in containers, `Name` table exhaustion) **always** aborts
  after the handler returns: write the crash report inside the handler.
- An assertion fired inside the handler is not re-dispatched (prints and aborts).
- `info.message` is already formatted (printf-style, up to 1023 characters).

### Memory tracker → `setAllocatorHooks`

```cpp
cysokl::AllocatorHooks hooks;
hooks.allocate   = [](cysokl::usize size, cysokl::usize align, void* u) { return static_cast<Heap*>(u)->alloc(size, align, "CySokl"); };
hooks.deallocate = [](void* p, void* u) { static_cast<Heap*>(u)->free(p); };
hooks.user = &coreHeap;
const bool installed = cysokl::setAllocatorHooks(&hooks);  // false if CySokl already allocated
```

- Must be installed before CySokl's first allocation (first `Name`, first heap-spilling
  container, first `RingBuffer`/`SpscRingBuffer`/`DynamicBitset` > 128 bits). Static initialisers
  that create `Name`s run before `main` — install the hooks from the earliest initialisation code
  or avoid `Name` in static initialisers.
- After the first allocation the hooks are frozen (`allocatorInUse()`); frees always reach the
  allocator that served the block. `deallocate` receives no size: keep a header if you need it.
- Alignments passed to `allocate` are powers of two ≥ `alignof(std::max_align_t)`.

### Allocators → `cysokl::Allocator`

```cpp
class FrameArena final : public cysokl::Allocator {
    void* allocate(cysokl::usize size, cysokl::usize alignment) noexcept override;
    void  deallocate(void* p, cysokl::usize size, cysokl::usize alignment) noexcept override;
    const char* name() const noexcept override { return "Frame"; }
};
cysokl::Vector<DrawCall, cysokl::AllocatorRef> calls(frameArena);
```

- Implement `Allocator` for Core's arenas, pools and tracked heaps (one instance per memory
  category). `deallocate` receives the size and alignment of the block; `reallocate` is
  overridable for allocators that can grow in place.
- Every CySokl container takes an allocator policy as last template parameter: `GlobalAllocator`
  (default, zero bytes, the hookable global heap) or `AllocatorRef` (one pointer to an
  `Allocator`). Moves and swaps transfer the allocator with the buffer; copy assignment keeps the
  destination's. An allocator must outlive the containers that use it.
- The hooks above still redirect the global heap; the two mechanisms compose.

### Type identity → `TypeId`

- `typeId<T>()` / `typeName<T>()` / `typeInfo<T>()` work without RTTI and give the same value in
  the executable, the Core DLL and every plugin **built with the same compiler** (the id is a
  hash of the name, not the address of a static).
- For anything serialised, replicated or shared between modules built with different compilers,
  pin the name: `CY_STABLE_TYPE_NAME(game::Transform, "Game.Transform");`.
- A registry should keep `TypeInfo::name` next to the id and compare names when two ids match.

### Identifiers

| Use | Type | Notes |
|---|---|---|
| CVar names, console commands | `Name(text, NameCase::Insensitive)` | canonical first spelling, `equalsIgnoreCase` O(1) |
| Module, log category, profiler zone, material slot, bone names | `Name` | 4 bytes, `==` is one compare, lock-free lookups |
| Compile-time IDs (messages, events, switch on strings) | `"Msg.Spawn"_hash64` (FNV-1a), `"x"_xxh64` | stable across builds and platforms |
| Assets, persistent objects | `Uuid` v5 from a path (deterministic) or v4 (random) | `Uuid::parse` → `Result<Uuid>` |
| Runtime resources, entities | `GenHandle<Tag>` (4 B) / `GenHandle64<Tag>` (8 B) + `HandlePool` or `SlotMap` | stale handles detected, slots retired at max generation |
| Shared ownership (assets, GPU resources) | `RefCounted<T>` + `IntrusivePtr<T>` | deterministic, no garbage collector; non-owning links use handles |
| Component / system / event types | `TypeId` | see above |
| Lookup tables | `HashMap<K, V>` / `HashSet<K>` | keys: `Name`, `Uuid`, handles, `TypeId`, strings, integers |
| Content hashing (DDC, shader cache) | `xxh64`, `Xxh64Stream` | persistable |

Never persist `Name::id()` or `Name::hash()` (process-local). Persist the string or its XXH64.

### Errors

- Functions that can fail return `cysokl::Status` or `cysokl::Result<T>`; propagate with
  `CY_TRY` / `CY_TRY_ASSIGN`. Messages must be string literals (no allocation).
- Module-specific codes start at `ErrorCode::UserBase` (0x8000). Proposed allocation, 256 codes
  per component: CySkalyr `0x8100`, Cyngine Core `0x8200`, CyKive `0x8300`, CySlyn `0x8400`,
  game code `0xF000+`.
- Everything works with exceptions disabled.

### Concurrency primitives

- `SpscRingBuffer<T>` for one-producer/one-consumer channels (audio thread → mixer, game thread →
  log writer, IO completion queues). It is **not** MPMC; the job system belongs to Core.
- `SmallFunction<void(), N>` for job payloads and deferred calls without allocation (pick `N` so
  the captures fit; overflow is a compile error), `FunctionRef` for callback parameters.
- `cpuRelax()` in spin loops; `cpuInfo().logicalCores` / `physicalCores` to size worker pools.
- `SpinLock` + `LockGuard` for critical sections of a few instructions (free lists, counters).
  Core provides the real mutexes, condition variables and MPMC queues.

### Text and build tier

- Text is UTF-8. `FixedString<N>` builds labels, paths and messages without allocating;
  `utf8ToWide` / `wideToUtf8` (`text/Utf.h`) are the bridge to the Windows `W` APIs.
- Define the tier once for the whole process: `-DCYSOKL_BUILD_TIER=Shipping` propagates
  `CYSOKL_BUILD_SHIPPING=1` through `CySokl::CySokl`. Guard development-only code (cheats,
  editor hooks, verbose diagnostics) with `#if !CYSOKL_BUILD_SHIPPING`.

### Thread-safety summary

| Thread-safe | Not thread-safe (external synchronisation) |
|---|---|
| `cpuInfo`, `activeCpuBackend`, `setMaxCpuBackend` | `SmallVector`, `FixedVector`, `RingBuffer`, bitsets |
| `Name` (all operations), `nameTableStats` | `HandlePool`, `SlotMap`, `HashMap`, `HashSet`, `Vector` |
| `RefCounted` counts (`IntrusivePtr` copies of one object from several threads) | one `IntrusivePtr` instance shared between threads; `LocalRefCounted`; PRNG instances |
| `SpinLock`, `defaultAllocator()` | `FixedString` |
| `Uuid::generateV4/V5`, `secureRandomBytes` | `Xxh64Stream` instances |
| `setAssertHandler`, assertion reporting | `SpscRingBuffer`: 1 producer + 1 consumer only |
| `alignedAlloc` / `alignedFree` (if the hooks are) | |

## 4. ABI and stability guarantees (0.x)

- Pinned sizes: `Name` 4, `GenHandle<T>` 4, `GenHandle64<T>` 8, `Uuid` 16, `TypeId` 8, `Status`
  2 pointers, `FunctionRef` 2 pointers, `IntrusivePtr` 1 pointer, `SpinLock` 1 byte, `Vector`
  3 pointers (4 with `AllocatorRef`), `SpscRingBuffer` aligned to `CY_CACHELINE_SIZE` (64).
- Stable values: XXH64, FNV-1a, `hashMix*`, `hashCombine`, UUID v5 and text formats, `Pcg32` /
  `Xoshiro256` / `SplitMix64` sequences, `TypeId` of types named with `CY_STABLE_TYPE_NAME`.
- Header/library mismatch detection: `cysokl::linkedVersion() == cysokl::kCySoklVersion`.
- `CY_CACHELINE_SIZE` can be overridden project-wide (e.g. 128 for Apple M-series); it changes
  the layout of `SpscRingBuffer`, so every module of a process must use the same value.

## 5. Limits

- `Name`: 16 777 215 distinct strings per process; memory is never returned (by design: views
  stay valid). ASCII-only case folding.
- `Uuid::generateV4` performs an OS call per UUID (≈ 80 ns Windows, ≈ 400 ns under WSL2).
- ARM64 / Android was executed on a Meta Quest 3 (static and shared builds). On Android, cache
  sizes are usually reported as 0 (SELinux blocks `/sys/.../cache`): treat 0 as "unknown".
  Windows ARM64 is syntax-checked only; macOS was not built on this machine.

## 6. Proposed follow-ups

1. Run the test suite on macOS and Windows ARM64.
2. CI pipeline calling `scripts/validate.py` on Windows, Linux and macOS runners.
