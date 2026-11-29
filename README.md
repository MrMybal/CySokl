# CySokl

**CySokl** is the foundation library of the **Cyngine** ecosystem: a standalone **C++20** static
library, **MIT licensed, zero external dependency**, small and fast to compile, used by
`CySkalyr`, `Cyngine Core`, games, plugins and tools.

*Français : voir [README.fr.md](README.fr.md).*

| Area | Headers |
|---|---|
| Platform | `Platform.h` (OS / arch / compiler macros), `Macros.h`, `Endian.h`, `Cpu.h` (runtime SIMD detection validated against the OS) |
| Types | `Primitives.h`, `BitFlags.h`, `Numeric.h` (checked casts, overflow arithmetic), `Version.h`, `Status.h` (`Result<T>`, `CY_TRY`), `Handle.h` + `HandlePool.h`, `Uuid.h`, `Delegate.h`, `TypeId.h` (type identity without RTTI), `Random.h` (deterministic PRNGs) |
| Hashing | `Hash.h` (XXH64, FNV-1a, constexpr), `Hasher.h` (`hashOf`), `Name.h` (interned strings, 4 bytes, lock-free lookups) |
| Text | `FixedString.h` (inline strings, printf formatting), `Utf.h` (UTF-8 / UTF-16 / UTF-32 / `wchar_t`) |
| Containers | `Vector`, `SmallVector`, `FixedVector`, `HashMap`, `HashSet`, `SlotMap`, `RingBuffer`, `SpscRingBuffer`, `FixedBitset`, `DynamicBitset`, `Span` |
| Memory | `Allocator.h` (allocator interface + container policies), `AlignedAlloc.h` (+ allocation hooks), `RefCounted.h` (`IntrusivePtr`), `ScopeGuard.h` (`CY_DEFER`) |
| Threading / diag | `SpinLock.h`, `Assert.h` (injectable handler) |

## Quick start

```cpp
#include <cysokl/CySokl.h>
using namespace cysokl;

Result<Uuid> assetId(std::string_view path) {
    if (path.empty()) return Status(ErrorCode::InvalidArgument, "empty path");
    return Uuid::generateV5(Uuid::kNamespaceUrl, path);
}

int main() {
    const CpuInfo& cpu = cpuInfo();                 // CPUID + XCR0 / HWCAP / sysctl
    SmallVector<Name, 8> bones = {Name("Spine_01"), Name("Spine_02")};
    CY_DEFER { std::puts("bye"); };
    std::printf("%s, best SIMD backend: %s, %zu bones\n", cpu.brand, toString(cpu.bestBackend), bones.size());
    return assetId("/Game/Rock").ok() ? 0 : 1;
}
```

## Build

Requirements: CMake 3.24+, a C++20 compiler (MSVC 19.3x+, clang-cl / Clang 15+, GCC 12+,
AppleClang 15+, Android NDK r25+). Nothing is ever downloaded.

```bash
cmake --preset windows-msvc-release        # or linux-gcc-release, macos-release, android-arm64 ...
cmake --build --preset windows-msvc-release
ctest --preset windows-msvc-release
```

or `python scripts/build.py` (finds Visual Studio automatically on Windows).

| Option | Default | Effect |
|---|---|---|
| `CYSOKL_BUILD_TESTS` | OFF | contract / regression tests, header checks |
| `CYSOKL_BUILD_EXAMPLES` | OFF | `examples/*` (also run as smoke tests) |
| `CYSOKL_BUILD_MEASUREMENTS` | OFF | `cysokl_measurements` benchmark |
| `CYSOKL_SANITIZE_ADDRESS` | OFF | ASan (+ UBSan on GCC / Clang / clang-cl) |
| `CYSOKL_SANITIZE_THREAD` | OFF | TSan (Linux / macOS) |
| `CYSOKL_WARNINGS_AS_ERRORS` | OFF | `/WX` / `-Werror` (ON in presets) |
| `CYSOKL_BUILD_SHARED` | OFF | shared library (DLL / .so / .dylib): one `Name` table and assert handler shared by the executable, Core and plugins |
| `CYSOKL_BUILD_TIER` | empty | `Shipping` defines `CYSOKL_BUILD_SHIPPING=1` for CySokl and its consumers (see [docs/FoundationUtilities.md](docs/FoundationUtilities.md)) |

## Use from another project

```cmake
find_package(CySokl 0.1 CONFIG REQUIRED)
target_link_libraries(MyTarget PRIVATE CySokl::CySokl)
```

Install with `cmake --install <build> --prefix <prefix>`; see
[docs/ConsumerHandoff.md](docs/ConsumerHandoff.md) for the contract offered to CySkalyr and
Cyngine Core.

## Validation

`python scripts/validate.py [--wsl] [--android]` runs the policy checks (no OS header in
`include/`, no `-march=native`, no fast-math, no download), the full build/test matrix with
ASan/UBSan/TSan, the install + `find_package` consumer check and a quick benchmark. Details and
latest results: [docs/Validation.md](docs/Validation.md).

## Documentation

[Architecture](docs/Architecture.md) · [Conventions & macros](docs/ConventionsAndMacros.md) ·
[Containers & memory](docs/ContainersAndMemory.md) · [Name, Uuid & hashing](docs/NameUuidAndHashing.md) ·
[Foundation utilities](docs/FoundationUtilities.md) ·
[Validation](docs/Validation.md) · [Consumer handoff](docs/ConsumerHandoff.md) ·
[Execution plan](docs/ExecutionPlan.md)

## License

MIT — Copyright © 2026 MrMybal CyberAlien. See [LICENSE](LICENSE).
