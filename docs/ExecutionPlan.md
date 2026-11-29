# CySokl — Plan d'Architecture & Spécification Complète

> **Document de référence & brief d'implémentation** destiné à guider le développement complet de **CySokl** (Librairie Socle : Types de Base, Macros, Utilitaires Fondamentaux & Détection CPU/SIMD de tout l'écosystème **Cyngine**), **100 % standalone et zéro dépendance**.

---

## 1. Vision & Positionnement dans l'écosystème Cyngine

**CySokl** est la brique la plus basse de toute la pyramide **`Cyngine`** — une librairie **C++20 standalone (licence MIT, zéro dépendance externe)** ultra-légère, rapide à compiler et réutilisable partout (`CySkalyr`, `Cyngine Core`, jeux, plugins, outils externes) :

```text
CySokl (0 dépendance : Types, Macros, Cpu SIMD, Name, Uuid, Result, Conteneurs bas niveau, Assert)
   │
CySkalyr (Maths 3D/4D Ultra-Perf SIMD + LWC + LH Z-Up 1.0=1cm)
   │
Cyngine Core (Modules, Plugins, DLL/Hot-Reload, JobSystem, Mémoire, Profiling, Logs, Crash, CVars, Lifecycle)
```

* **Responsabilité stricte** :
  * **Fait** : macros OS/compilateur/export DLL, détection CPU/SIMD runtime, primitifs fixes, `BitFlags`, handles générationnels, `Status`/`Result<T>`, `Uuid` 128-bit, `Hash` (XXH64 + FNV `constexpr`), `Name` *(strings internées O(1) façon `FName`)*, conteneurs bas niveau (`SmallVector`, `FixedVector`, `RingBuffer`, `SpscRingBuffer`, `Bitset`, `FunctionRef`, `SmallFunction`), `AlignedAlloc`, `ScopeGuard`/`CY_DEFER`, et macros d'assertion avec handler injectable.
  * **Fait aussi (Jalon 4)** : interface `Allocator` + politiques d'allocateur des conteneurs, `Vector`, `HashMap`/`HashSet`, `SlotMap`, `TypeId` sans RTTI, `RefCounted`/`IntrusivePtr`, `SpinLock`, `FixedString` + transcodage UTF, casts vérifiés et arithmétique avec détection de dépassement, PRNG déterministes, niveaux de build (Debug / Development / Shipping).
  * **Ne fait PAS** : pas de maths 3D (`CySkalyr`), pas de JobSystem ni de Logger complet ni de PluginManager (`Cyngine Core`), pas de sérialisation (`CyKive`), pas d'OS windowing (`CySlyn`), pas d'implémentations d'allocateurs (arènes, pools : `Cyngine Core`), pas de garbage collector (gestion mémoire déterministe : RAII, handles générationnels, comptage de références).

---

## 2. Standards d'ingénierie (alignés sur `CyDSP` & l'écosystème **Cy-***)

* **Langage & Build** : CMake **3.24+**, **C++20**, bibliothèque statique portable exportée via `find_package(CySokl CONFIG REQUIRED)` → **`CySokl::CySokl`**.
* **Plateformes cibles** : Windows x64 (MSVC / Clang-cl), Linux x64 (GCC / Clang), macOS (ARM64 / x64), Android ARM64 (NDK).
* **Zéro dépendance externe** (STL C++20 + intrinsics CPU uniquement, zéro téléchargement réseau au configure CMake).
* **Zéro fuite de headers OS** : aucun `<windows.h>` ni header POSIX dans `include/cysokl/`.
* **Temps de compilation minimal** : headers propres, granulaires et sans templates lourds inutiles (car `CySokl` sera inclus partout !).
* **Validation opt-in** : `CYSOKL_BUILD_TESTS`, `CYSOKL_BUILD_MEASUREMENTS`, `CYSOKL_SANITIZE_ADDRESS` (OFF par défaut).
* **Licence** : MIT, Copyright © 2026 MrMybal CyberAlien.

---

## 3. Arborescence du Dépôt

```text
CySokl/
├── CMakeLists.txt
├── CMakePresets.json
├── LICENSE
├── README.md
├── README.fr.md
├── VERSION.md
├── .clang-format
├── .gitignore
├── cmake/
│   ├── CySoklConfig.cmake.in
│   └── toolchains/
├── docs/
│   ├── Architecture.md
│   ├── ConventionsAndMacros.md
│   ├── ContainersAndMemory.md
│   ├── NameUuidAndHashing.md
│   ├── ConsumerHandoff.md             # Contrat prêt pour CySkalyr & Cyngine Core
│   └── Validation.md
├── include/
│   └── cysokl/
│       ├── CySokl.h                   # Umbrella header
│       ├── platform/
│       │   ├── Cpu.h                  # Architecture, CpuBackend (scalar/sse2/sse42/avx2/fma/avx512/neon/sve), caches/cores
│       │   ├── Endian.h               # bswap16/32/64, load/store LE/BE stricts
│       │   ├── Macros.h               # CY_FORCEINLINE, CY_NOINLINE, CY_RESTRICT, CY_LIKELY, CY_ASSUME, CY_EXPORT, CY_ALIGN, CY_NON_COPYABLE
│       │   └── Platform.h             # CYSOKL_OS_*, CYSOKL_ARCH_*, CYSOKL_COMPILER_*, CYSOKL_DEBUG
│       ├── types/
│       │   ├── BitFlags.h             # CY_ENABLE_BITFLAGS(Enum), popcount/clz/ctz/alignUp/alignDown/nextPow2
│       │   ├── Delegate.h             # FunctionRef<Sig> (0 alloc), SmallFunction<Sig, InlineBytes>
│       │   ├── Handle.h               # GenHandle<Tag, IdxBits, GenBits> & GenHandle64<Tag>
│       │   ├── Primitives.h           # i8..i64, u8..u64, f32, f64, usize, isize, byte, _KB/_MB/_GB
│       │   ├── Status.h               # ErrorCode, Status, Result<T> (sans exceptions obligatoires)
│       │   ├── HandlePool.h           # Allocateur de handles générationnels (retrait des slots épuisés)
│       │   ├── Numeric.h              # [J4] narrowCast, checkedCast, saturateCast, add/sub/mulOverflow
│       │   ├── Random.h               # [J4] Pcg32, Xoshiro256, SplitMix64 (déterministes)
│       │   ├── TypeId.h               # [J4] typeId<T>(), typeName<T>(), TypeInfo, CY_STABLE_TYPE_NAME (sans RTTI)
│       │   ├── Uuid.h                 # Uuid 128-bit (v4 aléatoire, v5 déterministe, parse/format)
│       │   └── Version.h
│       ├── hash/
│       │   ├── Hash.h                 # XXH64 (vecteurs officiels), FNV-1a 32/64 constexpr ("id"_hash64), hashCombine
│       │   ├── Hasher.h               # [J4] hashOf, hashOfAll, Hasher / EqualTo (défauts des tables de hachage)
│       │   └── Name.h                 # Interned string O(1) thread-safe façon FName (case-insensitive optionnel)
│       ├── text/
│       │   ├── FixedString.h          # [J4] FixedString<N> inline, toujours terminée, formatage printf
│       │   └── Utf.h                  # [J4] Transcodage UTF-8 / UTF-16 / UTF-32 / wchar_t (constexpr, 0 alloc)
│       ├── containers/
│       │   ├── Bitset.h               # FixedBitset<N> & DynamicBitset avec itération rapide via ctz
│       │   ├── FixedVector.h          # Vecteur capacité statique fixe (0 heap alloc)
│       │   ├── HashMap.h              # [J4] HashMap<K, V> & HashSet<K> plates (adressage ouvert)
│       │   ├── RingBuffer.h           # RingBuffer<T> & SpscRingBuffer<T> lock-free (acquire/release)
│       │   ├── SlotMap.h              # [J4] SlotMap<Handle, T> : stockage dense derrière des handles générationnels
│       │   ├── SmallVector.h          # Vecteur SBO inline (0 heap alloc sous N éléments)
│       │   ├── Span.h                 # Span<T>, ByteSpan, StrView utilitaires
│       │   └── Vector.h               # [J4] Tableau dynamique sur le tas (SmallVector<T, 0>)
│       ├── memory/
│       │   ├── AlignedAlloc.h         # alignedAlloc(size, align) / alignedFree (64B cache-line & AVX-512)
│       │   ├── Allocator.h            # [J4] Interface Allocator, politiques GlobalAllocator / AllocatorRef
│       │   ├── RefCounted.h           # [J4] RefCounted<T>, LocalRefCounted<T>, IntrusivePtr<T>, makeRef
│       │   └── ScopeGuard.h           # ScopeGuard & macro CY_DEFER
│       ├── thread/
│       │   └── SpinLock.h             # [J4] SpinLock, LockGuard<L>
│       └── diag/
│           └── Assert.h               # Handler injectable, CY_ASSERT, CY_ASSERT_MSG, CY_VERIFY, CY_ENSURE
├── src/
│   ├── platform/
│   ├── types/
│   ├── hash/
│   └── memory/
├── examples/
│   ├── CpuDetectAndHandles.cpp
│   ├── InternedNamesAndUuid.cpp
│   └── ZeroAllocContainers.cpp
├── tests/
│   ├── Contracts.cpp                  # Tailles primitifs, macros, endianness, alignment 64B, ABI
│   ├── CpuAndHashRegression.cpp       # Détection CPU/SIMD, vecteurs XXH64 officiels, FNV constexpr, Name multi-thread
│   ├── ContainersRegression.cpp       # SmallVector/FixedVector non-trivials (ASan), Bitset, SpscRingBuffer multi-thread
│   ├── TypesAndDiagRegression.cpp     # Result<T>, GenHandle ABA, Uuid v4/v5, Assert handler custom, CY_DEFER
│   ├── FoundationRegression.cpp       # [J4] Allocateurs, Vector, HashMap/HashSet, SlotMap, TypeId, IntrusivePtr, SpinLock, FixedString/UTF, numériques, PRNG
│   └── Measurements.cpp               # Débit XXH64 GB/s, lookup Name ns, push/pop SpscRingBuffer Mops/s
├── scripts/
│   ├── build.py
│   ├── validate.py
│   └── build_android.py
└── third_party/
    └── manifest.json                  # Vide (zéro dépendance)
```

---

## 4. Spécifications Techniques Clés

* **`Cpu.h` (Détection matérielle fiable)** : vérifie à la fois les bits CPUID **et** le support OS (`XGETBV` XCR0 pour AVX2/AVX-512 sur x64 ; `HWCAP` / `sysctl` sur ARM64) + expose `logicalCores`, `physicalCores`, `cacheLineSize` (64B). Consommé directement par **`CySkalyr`** et **`Cyngine Core`**.
* **`Name` (façon `FName` d'Unreal)** : table globale sharded/lock-friendly stockant chaque chaîne unique une seule fois en mémoire paginée (jamais réallouée → `std::string_view` toujours valide !). Un `Name` ne pèse que **4 ou 8 octets** → comparaison en **1 instruction CPU**, hash trivial, parfait pour noms d'os, CVars, modules, catégories de logs et slots matériaux.
* **`Result<T>` & `Status`** : gestion d'erreurs explicite zéro-exception (compatible builds `-fno-exceptions` / Android / consoles), avec `CY_TRY(expr)` pour propager proprement les erreurs.
* **`SmallVector<T, N>` & `FixedVector<T, N>`** : conformes aux types C++ non-trivials (`std::construct_at` / `std::destroy_at`, exception-safe/move-safe, testés sous ASan/UBSan).
* **`SpscRingBuffer<T>`** : lock-free avec alignement `CY_CACHELINE_SIZE` (64B) entre `head_` et `tail_` pour éliminer tout *false sharing*.
* **`Assert.h`** : permet à **`Cyngine Core`** d'injecter son Crash Handler / Logger via `cysokl::setAssertHandler(...)` sans aucune dépendance circulaire.

---

## 5. Feuille de Route par Jalons (Exécution Séquentielle)

### Jalon 0 — Socle CMake, Plateforme, Macros, Primitifs & Détection CPU/SIMD
* [x] Initialiser le dépôt (`LICENSE` MIT © 2026 MrMybal CyberAlien, `CMakeLists.txt`, `CMakePresets.json`, export `CySoklConfig.cmake`).
* [x] Implémenter `platform/` (`Platform.h`, `Macros.h`, `Endian.h`, `Cpu.h`), `types/Primitives.h`, `types/BitFlags.h`, `types/Version.h`, `memory/AlignedAlloc.h`, `memory/ScopeGuard.h`, `diag/Assert.h`.
* **Validation** : `Contracts.cpp` (tailles, endianness, alignement 64B, détection CPU).

### Jalon 1 — `Status`/`Result<T>`, `GenHandle`, `Uuid`, `Hash` (XXH64/FNV) & `Name`
* [x] Implémenter `types/Status.h`, `types/Handle.h`, `types/Uuid.h`, `types/Delegate.h`, `hash/Hash.h` (XXH64 vérifié sur vecteurs officiels + FNV `constexpr`), `hash/Name.h` (table thread-safe multi-thread).
* **Validation** : `CpuAndHashRegression.cpp` + `TypesAndDiagRegression.cpp` (stress-test `Name` sur 8 threads concurrents sans race).

### Jalon 2 — Conteneurs Bas Niveau (`SmallVector`, `FixedVector`, `RingBuffer`, `SpscRingBuffer`, `Bitset`)
* [x] Implémenter `containers/` (`Span.h`, `SmallVector.h`, `FixedVector.h`, `RingBuffer.h`, `Bitset.h`).
* **Validation** : `ContainersRegression.cpp` (comptage strict constructeurs/destructeurs sur types non-trivials sous ASan/UBSan + stress-test producteur/consommateur `SpscRingBuffer`).

### Jalon 3 — Benchmarks, Multiplateforme, Installation & Handoff **`CySkalyr` / `Cyngine`**
* [x] Implémenter `tests/Measurements.cpp`, les 3 exemples dans `examples/`, `scripts/build.py`, `scripts/validate.py`, `scripts/build_android.py`, et la documentation (`docs/` + `docs/ConsumerHandoff.md`).
* [x] Vérifier `cmake --install ... --prefix build/install` et l'export `CySokl::CySokl`.

### Jalon 4 — Compléments de fondation pour un moteur de jeu
Ajouté après l'audit du socle face aux besoins de `CySkalyr` et `Cyngine Core` : ces briques coûtent cher à introduire une fois que les couches hautes existent.

* [x] **Allocateurs** : interface `Allocator` (`allocate` / `deallocate` avec taille et alignement / `reallocate` / `name`), politiques `GlobalAllocator` (0 octet) et `AllocatorRef` (1 pointeur) en dernier paramètre template de `SmallVector`, `RingBuffer`, `SpscRingBuffer`, `BasicDynamicBitset`, `HandlePool`, `HashMap`, `HashSet`, `SlotMap`. `HandlePool` n'utilise plus `std::vector` : la règle « toute allocation est observable » est respectée partout.
* [x] **Conteneurs** : `Vector<T>` (tableau dynamique sur le tas), `HashMap<K, V>` / `HashSet<K>` (adressage ouvert, sondage linéaire, effacement par décalage arrière, recherches hétérogènes), `SlotMap<Handle, T>`.
* [x] **Identité** : `hashOf` / `Hasher`, `TypeId` / `typeName` / `TypeInfo` sans RTTI, stables entre DLL, `CY_STABLE_TYPE_NAME` pour les identifiants persistés.
* [x] **Propriété** : `RefCounted<T>` / `LocalRefCounted<T>` + `IntrusivePtr<T>` (déterministe, pas de garbage collector).
* [x] **Texte** : `FixedString<N>` (troncature sur frontière de code point), transcodage UTF-8 / UTF-16 / UTF-32 / `wchar_t`.
* [x] **Numérique** : `narrowCast`, `checkedCast`, `tryCast`, `saturateCast`, `add/sub/mulOverflow`, `saturatingAdd/Sub/Mul` ; PRNG déterministes `Pcg32`, `Xoshiro256`, `SplitMix64`.
* [x] **Divers** : `SpinLock` + `LockGuard`, niveaux de build `CYSOKL_BUILD_DEBUG / DEVELOPMENT / SHIPPING` (`-DCYSOKL_BUILD_TIER=Shipping`).
* **Validation** : `FoundationRegression.cpp` (tests différentiels aléatoires contre `std::vector`, `std::unordered_map` et `std::unordered_set`, avec un type non trivial et un allocateur qui vérifie la taille et l'alignement de chaque bloc rendu ; vecteurs de référence publiés des PRNG ; aller-retour UTF sur tous les code points ; arithmétique exhaustive sur 8 bits ; stress multi-thread `IntrusivePtr` et `SpinLock`).

---

## 6. Consignes Opérationnelles pour l'Agent d'Implémentation

1. **Zéro dépendance externe, zéro fuite d'headers OS** dans `include/cysokl/`.
2. **Zéro `-march=native` global** et zéro `-ffast-math`.
3. **Compile ultra-proprement** (`/W4` / `-Wall -Wextra -Wconversion`) sans warnings critiques.
4. **Avancer jalon par jalon** : compiler et passer 100 % des tests du jalon `N` avant d'ouvrir le jalon `N+1`.

---

## 7. État d'exécution (2026-11-29)

| Jalon | État | Validation |
|---|---|---|
| Jalon 0 — Socle CMake, plateforme, macros, primitifs, CPU/SIMD | ✅ terminé | `cysokl_contracts`, `cysokl_header_hygiene`, `cysokl_header_check` |
| Jalon 1 — Status/Result, GenHandle, Uuid, Hash, Name, Delegate | ✅ terminé | `cysokl_cpu_and_hash_regression`, `cysokl_types_and_diag_regression` (Name 8 threads sous TSan) |
| Jalon 2 — Conteneurs bas niveau | ✅ terminé | `cysokl_containers_regression` (ASan/UBSan/TSan), `cysokl_no_exceptions_smoke` |
| Jalon 3 — Mesures, exemples, scripts, docs, installation | ✅ terminé | `scripts/validate.py`, install `build/install` + consommateur `find_package`, [ConsumerHandoff.md](ConsumerHandoff.md) |

| Jalon 4 — Compléments de fondation (allocateurs, HashMap, Vector, SlotMap, TypeId, IntrusivePtr, texte, numérique, PRNG) | ✅ terminé | `cysokl_foundation_regression`, `cysokl_no_exceptions_smoke`, `cysokl_header_check` |

Détails et résultats de la matrice : [Validation.md](Validation.md).

