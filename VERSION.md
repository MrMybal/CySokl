# CySokl — Version history

The version is defined once in `include/cysokl/types/Version.h` (`CYSOKL_VERSION_MAJOR/MINOR/PATCH`)
and read by `CMakeLists.txt`. The installed package uses `SameMajorVersion` compatibility.

[Français](VERSION.fr.md)

## Documentation and distribution

Optional CyInsightLib integration is available through `CYSOKL_TRACE` (OFF by
default). Instrumented builds share the application's runtime and report allocation
requests, container growth, name interning, UUID generation, initial CPU detection
and diagnostics. The example application owns the session and writes `.cytrace`.
The [tracing guide](Documentation/Documentation.html#/en/tracing) documents setup,
installed consumers and lifecycle rules. The default library remains dependency-free.

The 0.2.0 API is documented in the complete English/French
[local manual](Documentation/Documentation.html#/en/overview), generated with CyDoc 0.2.0.
CMake installs the complete manual, both READMEs and version histories. The C++ API
and library version remain unchanged by these documentation additions.

No Alpha/Beta/Stable maturity designation has been assigned in this project's notes.
For reproducible bugs, use the [issue tracker](https://github.com/MrMybal/CySokl/issues).
The documented limitations below are not a list of confirmed bug tickets.

### Compatibility and known limitations

- Name IDs and pointer-derived hashes are process-local. Persist names as text.
- Static copies in separate DLLs do not share global state; use one shared CySokl.
- Name case folding is ASCII-only; interned memory is append-only.
- Version 0.2 changes container template signatures and the shared SOVERSION to 0.2.
- Windows x64 and Linux x64 have recorded 0.2.0 validation. Android hardware runs
  describe 0.1.0; the 0.2.0 additions have not been re-run on Android.
- Windows ARM64 has syntax checks only. macOS execution and Linux Clang execution
  are not covered by the recorded validation.
- Containers require external synchronization except for the explicit SPSC queue contract.
- Allocation failure and contract panics are fatal, including in exception-free builds.

## 0.2.0 — 2026-11-29

Jalon 4: foundation additions. The minor version changes because template signatures change (the
containers gain an allocator parameter) and exported symbols are added; the shared library is now
SOVERSION 0.2. `find_package(CySokl 0.1 ...)` still resolves to this release (`SameMajorVersion`),
but code that needs the types below must request 0.2.

- **Allocators** — `Allocator` interface (`allocate` / sized `deallocate` / `reallocate` /
  `name`), `defaultAllocator()`, container policies `GlobalAllocator` (zero bytes) and
  `AllocatorRef` (one pointer), `allocatorNew` / `allocatorDelete`. `SmallVector`, `RingBuffer`,
  `SpscRingBuffer`, `DynamicBitset` (now `BasicDynamicBitset<A>`) and `HandlePool` take the policy
  as last template parameter; moves and swaps transfer the allocator with the buffer.
  `HandlePool` no longer uses `std::vector`.
- **Containers** — `Vector<T>`, `HashMap<K, V>`, `HashSet<K>`, `SlotMap<Handle, T>`.
- **Identity** — `hashOf` / `hashOfAll` / `Hasher` / `EqualTo`, `GenHandle::hash()`, `TypeId` /
  `typeName` / `TypeInfo` / `CY_STABLE_TYPE_NAME`.
- **Ownership** — `RefCounted`, `LocalRefCounted`, `IntrusivePtr`, `makeRef`.
- **Text** — `FixedString<N>`, UTF-8 / UTF-16 / UTF-32 / `wchar_t` transcoding (`Utf.h`).
- **Numerics** — `narrowCast`, `checkedCast`, `tryCast`, `saturateCast`, `fitsIn`, `roundTrips`,
  `addOverflow` / `subOverflow` / `mulOverflow`, `saturatingAdd` / `Sub` / `Mul`; `Pcg32`,
  `Xoshiro256`, `SplitMix64`.
- **Threading** — `SpinLock`, `LockGuard`.
- **Build tiers** — `CYSOKL_BUILD_DEBUG / DEVELOPMENT / SHIPPING`, `CYSOKL_BUILD_TIER_NAME`, CMake
  option `CYSOKL_BUILD_TIER`; `CY_ENSURE` reports are compiled out in Shipping
  (`CYSOKL_ENABLE_ENSURES`).
- **Tests** — `cysokl_foundation_regression`; the no-exceptions smoke test covers the new types.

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
