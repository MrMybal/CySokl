---
id: platform
title: Plateforme et sélection CPU
description: Détecter les capacités SIMD utilisables et conserver une base portable.
section: Référence
parent: overview
order: 60
sourceRevision: 1
---

## Macros de plateforme {#macros}

`platform/Platform.h` fournit `CYSOKL_OS_*`, `CYSOKL_ARCH_*` et les macros de
compilateur. Les macros booléennes valent zéro ou un ; utiliser `#if`, pas `#ifdef`.
`CYSOKL_SIMD_*` décrit ce que l'unité de compilation actuelle peut émettre,
indépendamment du matériel d'exécution. `Macros.h` ajoute visibilité, inlining,
alignement, indications de branchement et utilitaires. `Endian.h` fournit des
lectures/écritures petit et gros boutistes compatibles avec les adresses non alignées.

## Sélectionner les fonctions à l'exécution {#dispatch}

```cpp
const cysokl::CpuInfo& cpu = cysokl::cpuInfo();
const cysokl::CpuBackend backend = cysokl::activeCpuBackend();
cysokl::setMaxCpuBackend(cysokl::CpuBackend::Scalar);
cysokl::resetMaxCpuBackend();
```

`cpuInfo()` met en cache une détection unique. `activeCpuBackend()` lit rapidement
le niveau utilisable après plafonnement, via un atomique. `bestBackend` représente
le maximum matériel/système avant ce plafonnement. AVX et AVX-512 nécessitent les
capacités CPU et la sauvegarde des registres par le système. ARM utilise les
informations de capacités de sa plateforme.

| Backend | Niveau requis |
| --- | --- |
| `Scalar` | Implémentation de base |
| `Sse2` | SSE2 |
| `Sse42` | SSE2 à SSE4.2, POPCNT |
| `Avx2` | Sse42 avec AVX2, FMA, F16C, BMI1/2, LZCNT |
| `Avx512` | Avx2 avec AVX-512 F, CD, BW, DQ, VL |
| `Neon` | ARM AdvSIMD |
| `Sve` | Neon et SVE |

Utiliser `requiredFeatures(backend)` pour le masque exact et `cpu.has(feature)`
pour une extension. Compiler une unité par ISA avec ses propres options, puis
choisir une table de fonctions à l'initialisation. CySokl expose les capacités ;
elle ne compile ni ne sélectionne elle-même les fonctions mathématiques du consommateur.

La variable d'environnement
`CYSOKL_MAX_CPU_BACKEND=scalar|sse2|sse42|avx2|avx512|neon|sve` plafonne aussi le
backend. Une limite de l'autre famille d'ISA est ignorée sauf `scalar`.
Resélectionner les fonctions de l'application après un changement de plafond.

## Niveaux de compilation {#tiers}

Une seule des macros `CYSOKL_BUILD_DEBUG`, `CYSOKL_BUILD_DEVELOPMENT` et
`CYSOKL_BUILD_SHIPPING` vaut un. Debug suit `CYSOKL_DEBUG` ; une compilation
optimisée ordinaire est Development. Sélectionner Shipping avec
`-DCYSOKL_BUILD_TIER=Shipping`. Shipping évalue les expressions `CY_ENSURE` mais
omet leurs rapports. Tous les modules doivent utiliser le même niveau.
`CYSOKL_BUILD_TIER_NAME` fournit son nom lisible.

`CY_ASSUME` et `CY_UNREACHABLE` expriment des hypothèses pour l'optimiseur : les
violer entraîne un comportement indéfini. Utiliser les
[assertions ou valeurs d'erreur](doc:diagnostics) pour valider des données.
