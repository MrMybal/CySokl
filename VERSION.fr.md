# CySokl — Historique des versions

La version est définie dans `include/cysokl/types/Version.h`
(`CYSOKL_VERSION_MAJOR/MINOR/PATCH`) et lue par `CMakeLists.txt`.
Le paquet installé utilise la compatibilité `SameMajorVersion`.

[English](VERSION.md)

## Documentation et distribution

L'intégration CyInsightLib optionnelle utilise `CYSOKL_TRACE` (OFF par défaut).
Les compilations instrumentées partagent le runtime de l'application et signalent
les demandes d'allocation, croissances de conteneurs, internements de noms,
générations d'UUID, détection CPU initiale et diagnostics. L'exemple possède la
session et écrit une capture `.cytrace`. Le
[guide de traçage](Documentation/Documentation.html#/fr/tracing) décrit la préparation,
les consommateurs installés et les durées de vie. La bibliothèque par défaut reste sans dépendance.

L'API 0.2.0 est décrite dans le [manuel local](Documentation/Documentation.html#/fr/overview)
anglais/français complet, généré avec CyDoc 0.2.0. CMake installe le manuel complet,
les deux README et historiques. Ces ajouts documentaires ne changent ni l'API C++
ni la version de la bibliothèque.

Aucune désignation de maturité Alpha/Beta/Stable n'a été attribuée dans les notes
du projet. Signaler les bugs reproductibles dans le
[suivi des problèmes](https://github.com/MrMybal/CySokl/issues).
Les limites ci-dessous ne constituent pas une liste de tickets de bugs confirmés.

### Compatibilité et limites connues

- Les identifiants Name et hachages de pointeurs sont locaux au processus. Persister les noms en texte.
- Les copies statiques de DLL distinctes ne partagent pas l'état global ; utiliser une seule CySokl partagée.
- La conversion de casse Name est limitée à l'ASCII ; la mémoire internée ne fait que croître.
- La version 0.2 change les signatures des templates de conteneurs et le SOVERSION partagé en 0.2.
- Windows x64 et Linux x64 ont une validation 0.2.0 consignée. Les exécutions matérielles
  Android concernent la 0.1.0 ; les ajouts 0.2.0 n'ont pas été réexécutés sur Android.
- Windows ARM64 a seulement des contrôles syntaxiques. L'exécution macOS et Linux Clang
  n'est pas couverte par la validation consignée.
- Les conteneurs nécessitent une synchronisation externe, sauf le contrat explicite de la file SPSC.
- Un échec d'allocation ou un panic de contrat est fatal, même sans exceptions.

## 0.2.0 — 2026-11-29

Jalon 4 : ajouts fondamentaux. La version mineure change car les signatures de
templates changent (paramètre d'allocateur des conteneurs) et des symboles exportés
sont ajoutés ; la bibliothèque partagée utilise désormais SOVERSION 0.2.
`find_package(CySokl 0.1 ...)` accepte toujours cette version (`SameMajorVersion`),
mais le code qui nécessite les types suivants doit demander 0.2.

- **Allocateurs** — interface `Allocator` (`allocate`, `deallocate` avec taille,
  `reallocate`, `name`), `defaultAllocator()`, politiques `GlobalAllocator` sans
  surcoût et `AllocatorRef` d'un pointeur, `allocatorNew` / `allocatorDelete`.
  `SmallVector`, `RingBuffer`, `SpscRingBuffer`, `DynamicBitset` (désormais
  `BasicDynamicBitset<A>`) et `HandlePool` acceptent la politique en dernier paramètre.
  Déplacements et échanges transfèrent allocateur et tampon. `HandlePool`
  n'utilise plus `std::vector`.
- **Conteneurs** — `Vector<T>`, `HashMap<K, V>`, `HashSet<K>`, `SlotMap<Handle, T>`.
- **Identité** — `hashOf`, `hashOfAll`, `Hasher`, `EqualTo`, `GenHandle::hash()`,
  `TypeId`, `typeName`, `TypeInfo`, `CY_STABLE_TYPE_NAME`.
- **Propriété** — `RefCounted`, `LocalRefCounted`, `IntrusivePtr`, `makeRef`.
- **Texte** — `FixedString<N>`, conversions UTF-8 / UTF-16 / UTF-32 / `wchar_t` (`Utf.h`).
- **Calcul** — `narrowCast`, `checkedCast`, `tryCast`, `saturateCast`, `fitsIn`,
  `roundTrips`, `addOverflow` / `subOverflow` / `mulOverflow`, `saturatingAdd` /
  `Sub` / `Mul` ; `Pcg32`, `Xoshiro256`, `SplitMix64`.
- **Threads** — `SpinLock`, `LockGuard`.
- **Niveaux de compilation** — `CYSOKL_BUILD_DEBUG / DEVELOPMENT / SHIPPING`,
  `CYSOKL_BUILD_TIER_NAME`, option CMake `CYSOKL_BUILD_TIER` ; les rapports
  `CY_ENSURE` sont supprimés en Shipping (`CYSOKL_ENABLE_ENSURES`).
- **Tests** — `cysokl_foundation_regression` ; le test sans exceptions couvre les nouveaux types.

## 0.1.0 — 2026-11-29

Première implémentation complète du plan d'architecture (jalons 0 à 3).

- **Jalon 0** — paquet CMake 3.24 (`CySokl::CySokl`), préréglages MSVC, clang-cl,
  GCC, Clang, AppleClang et NDK Android, `Platform.h`, `Macros.h`, `Endian.h`,
  `Cpu.h` (CPUID + XCR0, HWCAP, sysctl, `IsProcessorFeaturePresent`, cœurs et caches),
  `Primitives.h`, `BitFlags.h`, `Version.h`, `AlignedAlloc.h` avec hooks,
  `ScopeGuard.h`, `Assert.h`.
- **Jalon 1** — `Status`, `Result<T>`, `CY_TRY`, `GenHandle`, `GenHandle64`,
  `HandlePool`, `Uuid` v4/v5, `FunctionRef`, `SmallFunction`, XXH64 en un appel,
  par flux et constexpr, FNV-1a, `Name` avec table partitionnée, recherches sans
  verrou et mode insensible à la casse.
- **Jalon 2** — `Span`, `SmallVector`, `FixedVector`, `RingBuffer`,
  `SpscRingBuffer`, `FixedBitset`, `DynamicBitset`.
- **Jalon 3** — `cysokl_measurements`, trois exemples, scripts `build.py`,
  `validate.py`, `build_android.py`, documentation, contrat pour CySkalyr et
  Cyngine Core et vérification de l'installation.
- **Compilation partagée** — `CYSOKL_BUILD_SHARED=ON` produit une DLL / .so / .dylib
  avec visibilité cachée, exports `CYSOKL_API`, `CYSOKL_SHARED` transmis aux
  consommateurs et SOVERSION 0.1. L'exécutable, Cyngine Core et les plugins
  partagent un état unique ; couvert par `cysokl_shared_state_across_modules`
  et le contrôle d'installation partagée.
