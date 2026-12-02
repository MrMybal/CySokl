---
id: integration
title: Intégration CMake et modules
description: Partager un seul état CySokl entre exécutable et plugins.
section: Guides
parent: overview
order: 20
sourceRevision: 2
---

## Utiliser la cible exportée {#cmake}

```cmake
find_package(CySokl 0.2 CONFIG REQUIRED)
target_link_libraries(MyTarget PRIVATE CySokl::CySokl)
```

Pour intégrer les sources comme sous-projet, utiliser
`add_subdirectory(external/CySokl)` et lier la même cible. `CYSOKL_INSTALL` vaut ON
par défaut uniquement pour une compilation principale. Tests, exemples, mesures et
liaison partagée sont optionnels hors des préréglages fournis. La cible transmet
les chemins d'inclusion, C++20 et `Threads::Threads` ; le mode partagé transmet
aussi `CYSOKL_SHARED=1`, et le mode Shipping sa définition de niveau de compilation.
Les options privées d'avertissement et de sanitizers ne sont pas imposées aux consommateurs.
`CYSOKL_TRACE_ENABLED` indique le mode d'instrumentation de la bibliothèque. Les
compilations instrumentées transmettent aussi le runtime CyInsightLib commun ;
voir le [traçage](doc:tracing).

## Choisir une liaison statique ou partagée {#linkage}

| Organisation | Configuration |
| --- | --- |
| Un exécutable ou un seul module possède CySokl | Bibliothèque statique par défaut |
| Exécutable, DLL Core et plugins appellent tous CySokl | `-DCYSOKL_BUILD_SHARED=ON`, tous liés à la même bibliothèque partagée |

La table `Name`, les hooks d'allocation, le handler d'assertion et l'état CPU sont
communs uniquement dans une même instance de bibliothèque. Une copie statique dans
chaque DLL crée plusieurs états. Ne jamais échanger d'identifiants `Name` entre ces copies.

Sous Windows, déployer `cysokl.dll` près de l'exécutable (`cysokld.dll` en Debug) ou
dans un chemin du chargeur. CMake l'installe dans `bin/`. Linux utilise
`libcysokl.so.0.2` ; configurer le chemin de chargement de l'application. Ne pas
mélanger copies statiques et partagées dans un processus. Garder une ABI de
compilateur, une bibliothèque d'exécution et un niveau de compilation cohérents.

## Options de configuration {#options}

| Option | Défaut | Rôle |
| --- | --- | --- |
| `CYSOKL_BUILD_TESTS` | OFF | Tests de régression et compilation isolée des headers |
| `CYSOKL_BUILD_EXAMPLES` | OFF | Trois exemples exécutables |
| `CYSOKL_BUILD_MEASUREMENTS` | OFF | Exécutable de mesure |
| `CYSOKL_BUILD_SHARED` | OFF | État partagé entre modules |
| `CYSOKL_WARNINGS_AS_ERRORS` | OFF | Avertissements traités comme erreurs |
| `CYSOKL_SANITIZE_ADDRESS` | OFF | AddressSanitizer, avec UBSan selon la configuration |
| `CYSOKL_SANITIZE_THREAD` | OFF | ThreadSanitizer sur les chaînes Unix compatibles |
| `CYSOKL_BUILD_TIER` | vide | `Shipping` désactive les rapports ensure ; les autres niveaux suivent `NDEBUG` |
| `CYSOKL_TRACE` | OFF | Émettre portées et diagnostics CyInsightLib dans la session de l'application |
| `CYSOKL_TRACE_FETCH` | ON | Autoriser la récupération épinglée du SDK uniquement si le traçage est actif et sans cible/paquet commun |

Conserver l'ISA de base pour la bibliothèque. Compiler les fonctions SIMD
spécialisées séparément ; voir la [sélection CPU](doc:platform#dispatch). Éviter les
options globales `-march=native`, fast-math, `-Ofast` et `/fp:fast` ; une compilation
principale de CySokl les rejette.

Installer les [hooks d'allocation](doc:memory#hooks) avant toute initialisation
statique ou tout démarrage qui alloue via CySokl. Retirer les callbacks d'un plugin
avant son déchargement. Les chaînes internées appartiennent à l'instance partagée de CySokl.
