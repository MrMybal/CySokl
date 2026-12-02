---
id: overview
title: CySokl
description: Choisir les composants de base de votre application C++20.
section: Guides
order: 0
sourceRevision: 2
next: quickstart
---

CySokl 0.2.0 est la bibliothèque socle de l'écosystème Cyngine. Elle apporte aux
jeux, plugins et outils des types portables, la détection CPU, des conteneurs, des
identifiants et une gestion explicite des erreurs. Elle produit une bibliothèque
statique par défaut, ou partagée lorsque plusieurs modules doivent partager le
même état à l'échelle du processus.

## Pour commencer {#start}

- [Compiler et installer](doc:quickstart) une première application.
- [Intégrer avec CMake](doc:integration) et choisir une liaison statique ou partagée.
- [Choisir les conteneurs](doc:containers) et [contrôler les allocations](doc:memory).
- [Identifier les objets](doc:identity) avec noms, UUID, identifiants de types et handles.
- [Sélectionner les fonctions CPU](doc:platform), [traiter les erreurs](doc:diagnostics)
  ou utiliser les [outils de texte, calcul et génération aléatoire](doc:utilities).
- [Résoudre les problèmes d'intégration courants](doc:troubleshooting).
- [Capturer les traces de l'application et de la bibliothèque](doc:tracing) avec l'instrumentation CyInsightLib optionnelle.

## Responsabilités {#scope}

| Domaine | Headers publics sous `cysokl/` |
| --- | --- |
| Plateforme et SIMD | `platform/Platform.h`, `Macros.h`, `Endian.h`, `Cpu.h` |
| Types et identité | `types/Primitives.h`, `BitFlags.h`, `Version.h`, `Status.h`, `Handle.h`, `HandlePool.h`, `Uuid.h`, `Delegate.h`, `TypeId.h` |
| Hachage | `hash/Hash.h`, `Hasher.h`, `Name.h` |
| Conteneurs | `containers/Vector.h`, `SmallVector.h`, `FixedVector.h`, `HashMap.h`, `SlotMap.h`, `RingBuffer.h`, `Bitset.h`, `Span.h` |
| Mémoire et propriété | `memory/AlignedAlloc.h`, `Allocator.h`, `RefCounted.h`, `ScopeGuard.h` |
| Texte et utilitaires | `text/FixedString.h`, `Utf.h`, `types/Numeric.h`, `Random.h`, `thread/SpinLock.h`, `diag/Assert.h` |

Le header global est `<cysokl/CySokl.h>`. Inclure les headers individuels permet de
limiter le travail de compilation. Les headers publics évitent les headers système ;
l'implémentation propre aux plateformes reste dans la bibliothèque compilée. CySokl
utilise seulement la bibliothèque standard C++ et les intrinsèques du compilateur
par défaut. Le traçage CyInsightLib optionnel utilise un runtime partagé ; CyDoc
est un outil de documentation distinct.

CySkalyr fournit les mathématiques 3D/4D ; Cyngine Core fournit les tâches, plugins,
journaux et allocateurs spécialisés. CySokl fournit l'interface d'allocation et les
capacités CPU sur lesquelles ces couches peuvent s'appuyer.

## Version et portabilité {#compatibility}

La version 0.2.0 ajoute les politiques d'allocation et les utilitaires fondamentaux.
L'ABI de la bibliothèque partagée 0.x change avec la version mineure : recompiler
les consommateurs lors d'un changement de version mineure. Le paquet CMake utilise
`SameMajorVersion` ; demander au moins `0.2` pour ces API.

Les préréglages couvrent Windows x64 et Linux x64. Android arm64 dispose de
préréglages NDK ; les exécutions Android consignées concernent la 0.1.0, pas les
ajouts de la 0.2.0. Les préréglages macOS et le code Windows ARM64 existent, mais
l'exécution macOS et le fonctionnement Windows ARM64 n'ont pas été validés.
Un préréglage n'est pas un binaire précompilé à télécharger.

CySokl est sous [licence MIT](doc:license). Consulter les
[notes de version](https://github.com/MrMybal/CySokl/blob/main/VERSION.fr.md) et
signaler les problèmes reproductibles dans le [suivi des problèmes](https://github.com/MrMybal/CySokl/issues).
