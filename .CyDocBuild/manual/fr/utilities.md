---
id: utilities
title: Texte, calcul, aléatoire et verrous
description: Utiliser les petits outils avec des contrats explicites de capacité et de déterminisme.
section: Référence
parent: overview
order: 80
sourceRevision: 1
---

## Chaînes fixes et conversion UTF {#text}

`FixedString<N>` stocke N octets plus un terminateur dans l'objet. Elle n'alloue
jamais et reste terminée par NUL. `assign`, `append` et `appendFormat` renvoient
false en cas de troncature, qui respecte les limites des points de code UTF-8.
Préférer `Name` pour les identifiants souvent comparés et `FixedString` pour les
libellés bornés ou textes temporaires.

```cpp
cysokl::FixedString<63> label("Draw ");
bool complete = label.appendFormat("%u meshes", 3u);
```

`Utf.h` convertit UTF-8, UTF-16, UTF-32 et `wchar_t` vers des tampons fournis par
l'appelant. Les séquences invalides deviennent U+FFFD. Le résultat indique
`written` et `required` ; le tampon de sortie ne reçoit jamais un point de code
partiel. `(nullptr, 0)` mesure la capacité nécessaire. Réserver et ajouter soi-même
un terminateur avant une API système de chaînes. Le texte Cyngine est UTF-8 ;
`wchar_t` utilise UTF-16 sous Windows.

## Arithmétique vérifiée {#numeric}

| API | Contrat |
| --- | --- |
| `narrowCast<To>` | Vérification en debug, puis conversion |
| `checkedCast<To>` | Fatal si la conversion perd une valeur, dans toutes les configurations |
| `tryCast(value, out)` | False en cas d'échec, sans modifier `out` |
| `saturateCast<To>` | Conversion entière bornée à l'intervalle de destination |
| `fitsIn<To>`, `roundTrips<To>` | Prédicats de conversion |
| `addOverflow`, `subOverflow`, `mulOverflow` | True en cas de dépassement ; sortie contenant le résultat modulo |
| `saturatingAdd`, `saturatingSub`, `saturatingMul` | Arithmétique bornée à son intervalle |

Utiliser une conversion vérifiée pour les tailles issues de fichiers ou du réseau.
Les alias `i8`…`u64`, `f32`, `f64`, `usize` et `isize` sont dans
`cysokl::primitives`. `BitFlags.h` fournit `CY_ENABLE_BITFLAGS`, masques, comptages
de bits, rotations, puissances de deux et fonctions d'alignement.

## Générateurs aléatoires déterministes {#random}

```cpp
cysokl::Pcg32 random(42);
const auto roll = random.nextBounded(6) + 1;
const auto fraction = random.nextFloat();
```

`Pcg32`, `Xoshiro256` et `SplitMix64` donnent des suites reproductibles à graine
identique. `rangeInt` inclut les deux bornes ; `nextFloat` utilise [0, 1). Les
distributions de la bibliothèque standard peuvent varier : utiliser les méthodes
des générateurs si la reproductibilité compte. Chaque thread doit posséder son
générateur ou le synchroniser. Pour l'aléatoire cryptographique, utiliser
`secureRandomBytes` ou `Uuid::generateV4`.

## Sections critiques courtes {#locks}

`SpinLock` et `LockGuard<L>` protègent des sections critiques très courtes. Le
verrou n'est ni récursif ni équitable. Éviter les opérations bloquantes et callbacks
arbitraires sous verrou. `LockGuard` accepte aussi d'autres types implémentant `lock`/`unlock`.
