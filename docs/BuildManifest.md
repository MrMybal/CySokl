# Build manifest

What a project that compiles CySokl's sources with its own build system (Cyngine does) must
know. `CMakeLists.txt` is the reference; this file says the same thing in words and must be kept
in step with it.

## Sources

Every file below is C++20 and compiles with the same options. None needs an option of its own:
no SIMD kernel, no C file, no file excluded on a platform (each file selects its platform code
with the `CYSOKL_OS_*` / `CYSOKL_ARCH_*` macros of `platform/Platform.h`).

```text
src/platform/Cpu.cpp        CPU and OS SIMD detection (cpuid / xgetbv, sysctl, getauxval)
src/memory/AlignedAlloc.cpp
src/memory/Allocator.cpp
src/thread/SpinLock.cpp
src/thread/Thread.cpp       Mutex, ConditionVariable, Thread, thisThread, clocks
src/diag/Assert.cpp
src/types/Version.cpp
src/types/Status.cpp
src/types/Uuid.cpp          defines _CRT_RAND_S itself, before any include
src/hash/Hash.cpp
src/hash/Name.cpp
src/text/Parse.cpp
src/io/Path.cpp
src/io/FileSystem.cpp
```

Include directory: `include/`. Public headers never include an operating-system header.

Grouping sources (unity build): supported. All of `src/` compiles as one translation unit
(checked with CMake's `UNITY_BUILD` on Windows and Linux, tests passing).

## Definitions

| Definition | Where | Value |
|---|---|---|
| `CYSOKL_BUILDING=1` | CySokl's sources only, never its users | Needed for the shared build (exports); harmless in the static one. |
| `CYSOKL_SHARED=1` | CySokl and every user | Only when CySokl is a shared library. |
| `CYSOKL_TRACE_ENABLED` | CySokl and every user | When not defined: follows `CYINSIGHTLIB_ENABLED`, else 0. Set to 1, CySokl includes `<cyinsight/...>` and must be linked with the shared CyInsightLib runtime. |
| `CYSOKL_BUILD_SHIPPING` | CySokl and every user | When not defined: follows `CYNGINE_BUILD_SHIPPING`, else 0. Shipping needs `NDEBUG`. |
| `CYSOKL_DEBUG`, `CYSOKL_ENABLE_ASSERTS`, `CYSOKL_ENABLE_ENSURES` | optional | Derived from `NDEBUG` and the tier; define them only to force a value. |

The build sets no `CYSOKL_HAS_...` macro: CPU features are detected at run time
(`platform/Cpu.h`), never chosen by compiler options.

## Shader programs

None.

## System libraries

| Platform | Libraries |
|---|---|
| Windows | `kernel32` only (default libraries of the C runtime). |
| Linux, Android | `pthread` (CMake: `Threads::Threads`). |
| macOS, iOS | none beyond the system library. |

## Dependencies

None. Optional: CyInsightLib 0.1.1 (tag `v0.1.1`, commit `bc844721f2c1be0d037cc506be4f7d0d921329a4`), only
when `CYSOKL_TRACE_ENABLED` is 1, as one shared runtime for the whole process.

## Compiler warnings

The sources compile without warning under `/W4 /WX` (clang-cl) and
`-Wall -Wextra -Wpedantic -Werror` (Clang, GCC), plus `-Wconversion -Wsign-conversion -Wshadow
-Wold-style-cast -Wcast-qual`. One exception: `CY_ANON_VAR` (`platform/Macros.h`, used by
`CY_DEFER`, `CY_TRY`, `CY_TRY_ASSIGN`) relies on `__COUNTER__`, which Clang 23 reports under
`-Wpedantic` as a C2y extension. Add `-Wno-c2y-extensions` when the compiler knows the option,
for CySokl and for any code that uses those macros.

## Threads, allocations, process

- CySokl creates no thread of its own. `Thread` creates one only when its user asks.
- Nothing is allocated before `main`. One allocation outlives `main`: the `Name` table is built
  on first use and never destroyed, so that names stay valid while other translation units run
  their static destructors. Its pages come from `alignedAlloc` and stay allocated until the
  process exits.
- No process is started, nothing is downloaded at configuration or at run time.

## Tests

One executable per suite. Several suites change process state (assert handler, allocation
hooks): run each suite in its own process.

| Suite | Source |
|---|---|
| `cysokl_contracts` | `tests/Contracts.cpp` |
| `cysokl_cpu_and_hash_regression` | `tests/CpuAndHashRegression.cpp` |
| `cysokl_types_and_diag_regression` | `tests/TypesAndDiagRegression.cpp` |
| `cysokl_containers_regression` | `tests/ContainersRegression.cpp` |
| `cysokl_foundation_regression` | `tests/FoundationRegression.cpp` |
| `cysokl_string_regression` | `tests/StringRegression.cpp` |
| `cysokl_parse_regression` | `tests/ParseRegression.cpp` |
| `cysokl_filesystem_regression` | `tests/FileSystemRegression.cpp` (writes in the temporary directory) |
| `cysokl_thread_regression` | `tests/ThreadRegression.cpp` |
| `cysokl_no_exceptions_smoke` | `tests/NoExceptionsSmoke.cpp`, compiled without exceptions |
| `cysokl_trace_disabled` | `tests/TraceDisabled.cpp`, include path only, `CYSOKL_TRACE_ENABLED=0` |

## Building under Cyngine's conditions

`CYSOKL_CYNGINE_STRICT=ON` applies the engine's options to every CySokl target (Clang only):
`/W4 /WX /Zi /clang:-ffp-contract=off /clang:-fno-fast-math`, `/MD`,
`_ITERATOR_DEBUG_LEVEL=0` with clang-cl; `-Werror -g -fno-omit-frame-pointer -ffp-contract=off
-fno-fast-math -fuse-ld=lld` and a static libstdc++ in executables with Clang.
`CYSOKL_CYNGINE_TIER=Debug|Development|Test|Shipping` adds the tier's optimisation and
definitions (`CYNGINE_BUILD_<TIER>`, `CYNGINE_ASSERTS`, `NDEBUG` in Test and Shipping, ThinLTO in
Shipping) and implies the strict options.

`scripts/validate_cyngine.py` configures, builds and tests the four tiers with the engine's
toolchain file, on Windows and (with `--wsl`) on Linux. The engine must have been prepared on the
machine (`CyngineCore/Scripts/Setup.ps1`).
