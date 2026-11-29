# CySokl — Version history

The version is defined once in `include/cysokl/types/Version.h` (`CYSOKL_VERSION_MAJOR/MINOR/PATCH`)
and read by `CMakeLists.txt`. The installed package uses `SameMajorVersion` compatibility.

## 0.1.0 — 2026-11-29

First complete implementation of the architecture plan (Jalons 0 → 3).

- **Jalon 0** — CMake 3.24 package (`CySokl::CySokl`), presets (MSVC, clang-cl, GCC, Clang,
  AppleClang, Android NDK), `Platform.h`, `Macros.h`, `Endian.h`, `Cpu.h` (CPUID + XCR0, HWCAP,
  sysctl, `IsProcessorFeaturePresent`, cores and caches), `Primitives.h`, `BitFlags.h`,
  `Version.h`, `AlignedAlloc.h` (+ allocation hooks), `ScopeGuard.h`, `Assert.h`.
- **Jalon 1** — `Status` / `Result<T>` / `CY_TRY`, `GenHandle` / `GenHandle64` / `HandlePool`,
  `Uuid` v4 / v5, `FunctionRef` / `SmallFunction`, XXH64 (one-shot, streaming, constexpr),
  FNV-1a, `Name` (sharded interning table, lock-free lookups, case-insensitive mode).
- **Jalon 2** — `Span`, `SmallVector`, `FixedVector`, `RingBuffer`, `SpscRingBuffer`,
  `FixedBitset`, `DynamicBitset`.
- **Jalon 3** — `cysokl_measurements`, three examples, `scripts/build.py`, `scripts/validate.py`,
  `scripts/build_android.py`, documentation and consumer handoff, install verification.
- **Shared build** — `CYSOKL_BUILD_SHARED=ON` produces a DLL / .so / .dylib (hidden visibility,
  `CYSOKL_API` exports, `CYSOKL_SHARED` propagated to consumers, SOVERSION 0.1) so that the
  executable, Cyngine Core and plugins share one process-wide state; covered by
  `cysokl_shared_state_across_modules` and the shared install check.
