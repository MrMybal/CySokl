# Validation

## How to run

```bash
python scripts/validate.py                    # policies + host matrix + install/consumer + quick bench
python scripts/validate.py --wsl --android    # Windows host: also Linux (WSL) and Android NDK
python scripts/validate.py --quick            # policies + one Release config + install
python scripts/build.py --trace --cyinsight-source <CyInsightLib>             # trace on, host
python scripts/build_android.py --trace --cyinsight-source <CyInsightLib> --run-tests  # trace on, device
ctest --preset <preset>                       # a single configuration
```

`validate.py` builds every configuration in `build/validate/<name>` with warnings as errors, runs
`ctest`, installs a Release build to `build/install` (`build/install-linux` for the WSL leg),
configures the out-of-tree consumer `tests/consumer` with `find_package(CySokl CONFIG REQUIRED)`
under `/W4 /WX` or `-Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror`, builds and runs it.

## Test inventory (CTest)

| Test | Jalon | Content |
|---|---|---|
| `cysokl_contracts` | 0 | allocation hooks (before first use), platform macros, primitive sizes, literals, macros, endianness (constexpr + runtime, unaligned), BitFlags, bit ops, Version header/library match, aligned allocation, scope guards, assert handler, `CY_PANIC` death test, CPU detection consistency, backend clamp, names round-trip |
| `cysokl_cpu_and_hash_regression` | 1 | XXH64 official sanity vectors + every length class, constexpr XXH64, unaligned inputs, streaming = one-shot (all splits 0..300 B), FNV-1a reference vectors, mixers, concurrent first `cpuInfo()`, `Name` basics, case-insensitive canonicalisation, **8-thread Name stress** (20 000 shared + 40 000 unique + 8 000 random-case strings) |
| `cysokl_types_and_diag_regression` | 1 | `Status`, `Result<T>` (lifetime accounting, 4 assignment transitions, move-only, `Result<void>`), `CY_TRY` / `CY_TRY_ASSIGN`, `value()`-on-error death test, `GenHandle` packing, **HandlePool ABA** + generation-exhaustion retirement, Uuid v4 (100 000 unique, bit balance, 8 threads), Uuid v5 reference vectors, parse/format, `FunctionRef`, `SmallFunction`, assert handler from 8 threads, `CY_DEFER` |
| `cysokl_containers_regression` | 2 | `SmallVector` (inline→heap, insert/erase/resize, self-aliasing growth, copy/move/swap across storage kinds, move-only, alignas(64), **strong exception guarantee**, 20 000-step randomized differential vs `std::vector` with exact live-object counts), `FixedVector` (+ overflow / `at()` death tests), `RingBuffer` (wrap + growth order, overwrite history, differential vs `std::deque`), `SpscRingBuffer` (cache-line layout, semantics, **1 M-item ordered 2-thread stress**, non-trivial-type stress), `FixedBitset`, `DynamicBitset` (differential vs `std::vector<bool>`) |
| `cysokl_foundation_regression` | 4 | allocator policies (sizes, propagation on copy / move / swap, every block returned with its exact size and alignment), `Vector` (differential vs `std::vector`), `hashOf`, `HashMap` (**differential vs `std::unordered_map`**, wrap-around on tiny tables, total-collision hasher, heterogeneous lookup, aliasing arguments during growth, `at()` death test), `HashSet` (differential vs `std::unordered_set`), `TypeId`, `SlotMap` (differential, slot retirement), `IntrusivePtr` (hierarchies, custom deleter, **8-thread stress**), `SpinLock` (8-thread mutual exclusion), UTF decoding table + **round trip of every code point**, `FixedString` truncation and formatting, `fitsIn` / overflow arithmetic (**exhaustive on 8-bit operands**), `checkedCast` death test, PRNG **published reference vectors** and distribution checks, build tier |
| `cysokl_string_regression` | Cyngine | `String` inline / heap storage, construction forms, copy / move, growth, **self-aliasing** `assign` / `append` / `insert`, insert / erase / resize / reserve, formatting and UTF-8, search and comparison, hash equal to `string_view`, allocator propagation with a size-checking allocator, use in containers |
| `cysokl_parse_regression` | Cyngine | ASCII helpers (also as `static_assert`), integers (sign, `0x`, limits, overflow), unsigned, floating point (nearest value, `inf` / `nan` refused), booleans |
| `cysokl_filesystem_regression` | Cyngine | `Path` tidying, roots (POSIX, drive, share), filename / stem / extension, parent, join, normalisation, compare and hash; real files in a scratch directory: well-known places, directories and `stat`, whole-file reads / writes, `writeFileAtomic`, sorted listing, remove / rename / copy, `File`, paths over 260 characters |
| `cysokl_thread_regression` | Cyngine | `Mutex` (constant-initialised before `main`, mutual exclusion, `tryLock`), `ConditionVariable` hand-over and timeout, `Thread` start / join / identity / move / joining destructor, `thisThread`, both clocks |
| `cysokl_no_exceptions_smoke` | 2 + 4 | whole API compiled with `-fno-exceptions` / `_HAS_EXCEPTIONS=0` |
| `cysokl_shared_state_across_modules` | shared build | executable + separate plugin shared library share one `Name` table, assert handler, `CpuInfo` / backend clamp and allocator state |
| `cysokl_example_*` | 3 | the three examples run as smoke tests |
| `cysokl_header_hygiene` | 0 | no OS header (`windows.h`, `unistd.h`, `pthread.h`, `sys/*`, intrinsics...) in `include/cysokl/` |
| `cysokl_header_check` (build) | 0 | every public header compiled alone, twice, warnings as errors |

The non-trivial element type used by the container tests owns heap memory, so ASan reports any
double destruction, leak or use-after-destroy; global constructor/destructor counters must balance.

## 0.3.1 — 2026-12-04

CyInsightLib pinned to tag `v0.1.1` (commit `bc84472`) and the `String` growth paths rewritten, on
the same machine. The trace rows fetch CyInsightLib from GitHub (`CYSOKL_TRACE_FETCH`, no
`--cyinsight-source`), except the Cyngine tiers, which use a checkout of the same commit:

| Scope | Result |
|---|---|
| `python scripts/validate.py --wsl --android` (Windows, WSL GCC 13 / Clang 18 with ASan, UBSan, TSan, shared, install + consumers, ARM64 syntax check, Quest 3) | every step passes; six prefixes installed as 0.3.1 |
| Android in that run (trace off, Quest 3, Android 14) | 15/15 executables, 139/139 test cases; shared 16/16, 143/143 |
| `python scripts/validate_cyngine.py --wsl`, four tiers, Windows and Linux | 12/12 in each of the 8 builds |
| same with `--cyinsight-source` (trace on except Shipping) | 13/13 in the 6 traced builds, 12/12 in Shipping |
| `python scripts/build.py --trace` on Windows (MSVC) | 17/17; shared 18/18 |
| same in WSL with GCC 13 and Clang 18 | 17/17; shared 18/18 (GCC 13 reported the `resize` false positive before the fix) |
| `python scripts/build_android.py --trace --run-tests` on the Quest 3 | 16/16 executables, capture written on the device; shared 17/17 |
| installed packages: CyInsightLib 0.1.1 shared, traced shared CySokl with `CYSOKL_TRACE_FETCH=OFF`, `tests/consumer` (Windows) | `find_dependency(CyInsightLib 0.1.1)` resolves, the consumer builds under `/W4 /WX` and runs |

Not re-run: measurements.

## Cyngine additions — 2026-12-04

After the additions requested by Cyngine (`String`, `Parse`, `Path`, `FileSystem`, `Mutex`,
`Thread`, `Clock`) and four new suites (42 test cases), on the same machine:

| Scope | Result |
|---|---|
| `python scripts/validate.py` (Windows: MSVC, clang-cl, ASan, shared, install, ARM64 syntax check) | every step passes, 16/16 tests (17/17 shared) |
| `python scripts/validate.py` in WSL (GCC 13 Debug / Release / ASan+UBSan / TSan, shared, Clang 18, install) | every step passes |
| `python scripts/validate_cyngine.py --wsl`: Clang 23.1.7, engine toolchain, Debug / Development / Test / Shipping, Windows and Linux | 12/12 in each of the 8 builds |
| same with `--cyinsight-source` (trace on in Debug / Development / Test, as in the engine) | 13/13 in each of the 6 builds |
| unity build of all sources (Clang 23.1.7, Windows and Linux) | builds, 12/12 |
| `python scripts/build_android.py --run-tests`, NDK r27c clang 18, API 28, arm64-v8a, executed on a Meta Quest 3 (Android 14) | 14/14 executables, 139/139 test cases; prefix `build/install-android-arm64-v8a` |
| same with `--shared` (`libcysokl.so`) | 15/15 executables (with `cysokl_shared_state_across_modules`), 143/143 test cases; prefix `build/install-android-arm64-v8a-shared` |

Not re-run: measurements.

## Jalon 4 re-validation — 2026-11-29

`python scripts/validate.py --wsl` was run again on the same machine after the Jalon 4 additions
(allocator-aware containers, `HashMap`, `SlotMap`, `TypeId`, ...): **every configuration passes**,
with one more test per configuration (`cysokl_foundation_regression`, 39 test cases).

| Scope | Result |
|---|---|
| `msvc-debug`, `msvc-release`, `msvc-asan`, `clangcl-release`, `clangcl-asan-ubsan` | 10/10 tests pass |
| `msvc-shared-debug`, `clangcl-shared-asan-ubsan` | 11/11 pass |
| `g++-debug`, `g++-release`, `g++-asan-ubsan`, `g++-tsan` | 10/10 pass (no data race in `RefCounted`, `SpinLock`) |
| `g++-shared-asan-ubsan`, `g++-shared-tsan` | 11/11 pass |
| install + `find_package` consumer (static and shared, MSVC and GCC) | pass |
| Windows ARM64 syntax check, policies | pass |

**Not re-run for Jalon 4**: the Android / Meta Quest 3 legs (`--android`) and the measurements.
The Android rows and the benchmark table below describe the 0.1.0 code; macOS and Linux Clang
remain unvalidated.

## Matrix — 0.1.0, 2026-11-29 (AMD Ryzen 9 7900X, Windows 10 LTSC 21H2 + WSL2 Ubuntu 24.04)

| Configuration | Compiler | Result |
|---|---|---|
| `msvc-debug` | MSVC 19.40 (VS 2022 17.10), `/W4 /WX` | 9/9 tests pass |
| `msvc-release` | MSVC 19.40 | 9/9 pass + measurements |
| `msvc-asan` | MSVC 19.40 `/fsanitize=address` | 9/9 pass |
| `clangcl-release` | clang-cl 19.1.5 | 9/9 pass |
| `clangcl-asan-ubsan` | clang-cl 19.1.5 ASan + UBSan (`-fno-sanitize-recover=all`) | 9/9 pass |
| `g++-debug` | GCC 13.3, `-Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Wold-style-cast -Wnull-dereference ... -Werror` | 9/9 pass |
| `g++-release` | GCC 13.3 `-O3` | 9/9 pass + measurements |
| `g++-asan-ubsan` | GCC 13.3 ASan + UBSan (LeakSanitizer on) | 9/9 pass |
| `g++-tsan` | GCC 13.3 ThreadSanitizer | 9/9 pass — no data race in Name, SpscRingBuffer, assert handler, CPU detection |
| `msvc-shared-debug` | MSVC 19.40, `cysokld.dll` | 10/10 pass |
| `clangcl-shared-asan-ubsan` | clang-cl 19.1.5, DLL + ASan + UBSan | 9/10 pass — `cysokl_example_CpuDetectAndHandles.exe` is deleted by the machine's security software 1–3 s after linking (reproducible, this configuration only; the same example passes in all other configurations) |
| `g++-shared-asan-ubsan` | GCC 13.3, `libcysokl.so` + ASan + UBSan | 10/10 pass |
| `g++-shared-tsan` | GCC 13.3, `libcysokl.so` + TSan | 10/10 pass |
| `android-arm64` | NDK r27c clang 18, API 28, `-Werror` | builds + installs; **executed on a Meta Quest 3** (Qualcomm SXR2230P / XR2 Gen 2, Android 14): 9/9 executables pass (59 test cases + 3 examples) |
| `android-arm64-shared` | same, `libcysokl.so` | executed on the Quest 3: 9/9 pass, including `cysokl_shared_state_across_modules` |
| Windows ARM64 (syntax) | clang-cl 19 `--target=aarch64-pc-windows-msvc /Zs /W4 /WX -Wconversion` | every source, test and example compiles (no ARM64 MSVC libraries installed, so nothing is linked or run) |
| install + consumer (static) | MSVC (`build/install`) and GCC (`build/install-linux`) | `find_package(CySokl 0.1 CONFIG REQUIRED)` → `CySokl::CySokl` OK, consumer runs |
| install + consumer (shared) | MSVC (`build/install-shared`) and GCC (`build/install-linux-shared`) | DLL / .so installed, `CYSOKL_SHARED` propagated to the consumer, consumer runs |
| policies | — | no OS header in public API, no `-march=native`, no fast-math, no download, empty `third_party/manifest.json` |

On the Quest 3 the ARM64 detection reports `arm64`, vendor `ARM` (Arm-designed cores), brand
`Qualcomm SXR2230P` (from `ro.soc.manufacturer` / `ro.soc.model`), 6 logical / 6 physical cores,
features `neon fp16 dotprod crc32 aes sha2` (HWCAP) and backend `neon`. Cache sizes are reported
as 0 (unknown): SELinux denies `/sys/devices/system/cpu/*/cache` to unprivileged processes on
this device; the cache line size (64) comes from the default / `CTR_EL0` path.

Not covered on this machine: macOS (AppleClang, `sysctl` paths) and *running* on Windows ARM64
(its `IsProcessorFeaturePresent` path is only syntax-checked).

On-device runs: `python scripts/build_android.py [--shared] --run-tests [--measure] [--serial ID]`
pushes the executables (and `lib*.so` for the shared build) to `/data/local/tmp/cysokl`, runs them
with `LD_LIBRARY_PATH` set, then deletes the directory (`--keep` to leave it).

### Environment note

On the validation machine, an endpoint-security tool removes the freshly linked
`cysokl_example_CpuDetectAndHandles.exe` of the `clangcl-shared-asan-ubsan` configuration (the
file exists right after `lld-link`, then disappears; CTest reports `Not Run`). This is a false
positive outside CySokl's control: exclude the `build/` directory from real-time scanning if it
happens on your machine.

### Sanitizer notes

- clang-cl ASan needs the release CRT: the `windows-clangcl-asan` preset uses `RelWithDebInfo`;
  the ASan DLL directory is prepended to `PATH` for CTest automatically.
- Recent Linux kernels use 32 bits of mmap ASLR entropy, which the GCC 13 TSan runtime rejects;
  TSan tests are therefore launched through `setarch <arch> -R` when `setarch` is available.

## Measurements (`cysokl_measurements`, Release)

| Benchmark | Windows MSVC 19.40 | Linux GCC 13.3 (WSL2) | Quest 3, NDK clang 18 |
|---|---|---|---|
| XXH64 16 B / 1 KiB / 64 KiB | 4.0 ns · 14.6 GB/s · 15.9 GB/s | 3.2 ns · 18.5 GB/s · 20.9 GB/s | 15.7 ns · 10.7 GB/s · 12.5 GB/s |
| XXH64 16 MiB | 18.3 GB/s | 18.8 GB/s | 11.4 GB/s |
| XXH64 streaming (4 KiB chunks) | 15.6 GB/s | 20.3 GB/s | 15.0 GB/s |
| FNV-1a 64 | 1.3 GB/s | 1.3 GB/s | 0.7 GB/s |
| `Name(existing)` / `Name::find` | 46 ns / 44 ns | 20 ns / 17 ns | 64 ns / 67 ns |
| `Name(existing, Insensitive)` | 65 ns | 45 ns | 109 ns |
| new string interning | 127 ns | 115 ns | 194 ns |
| `Name::view()` / `Name == Name` | 6.5 ns / 0.4 ns | 2.3 ns / 0.1 ns | 4.8 ns / 0.5 ns |
| Name lookups, all threads (aggregate) | 162 M/s (8 thr.) | 328 M/s (8 thr.) | 65 M/s (6 thr.) |
| `SpscRingBuffer<u64>` cap 256 / 4096 | 222 / 269 M items/s | 73 / 92 M items/s (WSL2 VM scheduling) | 48 / 45 M items/s |
| `SmallVector<int,16>` vs `std::vector`, 16 push_back | 9.5 ns vs 215 ns | 8.5 ns vs 64 ns | 39 ns vs 139 ns |
| `Uuid::generateV4` / `V5` | 78 ns / 208 ns | 380 ns (getrandom syscall in WSL2) / 283 ns | 84 ns / 460 ns |

Numbers are from one machine and vary with load; they are indicative, not contractual. CySokl is
compiled for the baseline ISA (SSE2 on x64): no wider SIMD is used by the library itself.
