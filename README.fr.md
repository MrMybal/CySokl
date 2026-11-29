# CySokl

**CySokl** est la librairie socle de l'écosystème **Cyngine** : une bibliothèque statique
**C++20** autonome, **licence MIT, zéro dépendance externe**, légère et rapide à compiler,
utilisée par `CySkalyr`, `Cyngine Core`, les jeux, plugins et outils.

*English: see [README.md](README.md).*

| Domaine | Headers |
|---|---|
| Plateforme | `Platform.h` (macros OS / arch / compilateur), `Macros.h`, `Endian.h`, `Cpu.h` (détection SIMD runtime validée par l'OS) |
| Types | `Primitives.h`, `BitFlags.h`, `Numeric.h` (casts vérifiés, arithmétique avec détection de dépassement), `Version.h`, `Status.h` (`Result<T>`, `CY_TRY`), `Handle.h` + `HandlePool.h`, `Uuid.h`, `Delegate.h`, `TypeId.h` (identité de type sans RTTI), `Random.h` (PRNG déterministes) |
| Hachage | `Hash.h` (XXH64, FNV-1a, constexpr), `Hasher.h` (`hashOf`), `Name.h` (chaînes internées, 4 octets, recherches lock-free) |
| Texte | `FixedString.h` (chaînes inline, formatage printf), `Utf.h` (UTF-8 / UTF-16 / UTF-32 / `wchar_t`) |
| Conteneurs | `Vector`, `SmallVector`, `FixedVector`, `HashMap`, `HashSet`, `SlotMap`, `RingBuffer`, `SpscRingBuffer`, `FixedBitset`, `DynamicBitset`, `Span` |
| Mémoire | `Allocator.h` (interface d'allocateur + politiques des conteneurs), `AlignedAlloc.h` (+ hooks d'allocation), `RefCounted.h` (`IntrusivePtr`), `ScopeGuard.h` (`CY_DEFER`) |
| Threads / diag | `SpinLock.h`, `Assert.h` (handler injectable) |

## Démarrage rapide

```cpp
#include <cysokl/CySokl.h>
using namespace cysokl;

int main() {
    const CpuInfo& cpu = cpuInfo();                       // CPUID + XCR0 / HWCAP / sysctl
    SmallVector<Name, 8> os = {Name("Spine_01"), Name("Spine_02")}; // 0 allocation
    const Uuid id = Uuid::generateV5(Uuid::kNamespaceUrl, "/Game/Rock"); // déterministe
    std::printf("%s : backend %s, %s\n", cpu.brand, toString(cpu.bestBackend), id.toString().c_str());
}
```

## Compilation

Prérequis : CMake 3.24+, un compilateur C++20 (MSVC 19.3x+, clang-cl / Clang 15+, GCC 12+,
AppleClang 15+, NDK Android r25+). Aucun téléchargement, jamais.

```bash
cmake --preset windows-msvc-release        # ou linux-gcc-release, macos-release, android-arm64 ...
cmake --build --preset windows-msvc-release
ctest --preset windows-msvc-release
```

ou `python scripts/build.py` (trouve Visual Studio automatiquement sous Windows).

Options : `CYSOKL_BUILD_TESTS`, `CYSOKL_BUILD_EXAMPLES`, `CYSOKL_BUILD_MEASUREMENTS`,
`CYSOKL_SANITIZE_ADDRESS` (ASan + UBSan), `CYSOKL_SANITIZE_THREAD` (TSan),
`CYSOKL_WARNINGS_AS_ERRORS`, `CYSOKL_BUILD_SHARED` (bibliothèque partagée DLL / .so / .dylib :
une seule table `Name` et un seul handler d'assert pour l'exécutable, Core et les plugins) —
toutes OFF par défaut. `CYSOKL_BUILD_TIER=Shipping` sélectionne le niveau de build livré aux
joueurs (voir [docs/FoundationUtilities.md](docs/FoundationUtilities.md)).

## Utilisation depuis un autre projet

```cmake
find_package(CySokl 0.1 CONFIG REQUIRED)
target_link_libraries(MaCible PRIVATE CySokl::CySokl)
```

Installation : `cmake --install <build> --prefix <préfixe>`. Le contrat offert à CySkalyr et à
Cyngine Core est décrit dans [docs/ConsumerHandoff.md](docs/ConsumerHandoff.md).

## Validation

`python scripts/validate.py [--wsl] [--android]` : contrôles de politique (aucun header OS dans
`include/`, ni `-march=native`, ni fast-math, ni téléchargement), matrice complète avec
ASan/UBSan/TSan, installation + consommateur `find_package`, mesures rapides. Résultats :
[docs/Validation.md](docs/Validation.md).

## Documentation

[Architecture](docs/Architecture.md) · [Conventions & macros](docs/ConventionsAndMacros.md) ·
[Conteneurs & mémoire](docs/ContainersAndMemory.md) · [Name, Uuid & hachage](docs/NameUuidAndHashing.md) ·
[Utilitaires de fondation](docs/FoundationUtilities.md) ·
[Validation](docs/Validation.md) · [Handoff consommateurs](docs/ConsumerHandoff.md) ·
[Plan d'exécution](docs/ExecutionPlan.md)

## Licence

MIT — Copyright © 2026 MrMybal CyberAlien. Voir [LICENSE](LICENSE).
