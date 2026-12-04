---
id: tracing
title: Débogage et profilage avec CyInsightLib
description: Regrouper les événements de l'application, de la bibliothèque et des plugins dans une session.
section: Guides
parent: diagnostics
order: 75
sourceRevision: 3
---

## Activer l'instrumentation {#build}

CySokl applique le [contrat d'intégration CyInsightLib](https://github.com/MrMybal/CyInsightLib/blob/main/docs/Integration.md).
`CYSOKL_TRACE` vaut OFF par défaut. Ce mode ne nécessite ni headers du SDK,
runtime, recherche de paquet ou téléchargement ; les arguments d'instrumentation
ne sont pas évalués.

Sous Windows, avec les outils C++ Visual Studio installés :

```sh
python scripts/build.py --compiler cl --config RelWithDebInfo --build-dir build/trace --trace
build/trace/cysokl_example_CyInsightCapture.exe
```

L'exemple exécute quatre frames et un thread de travail, affiche les nombres de
portées collectées et écrit `cysokl.cytrace` dans son répertoire de travail.
Passer un chemin de sortie comme premier argument, ou une chaîne vide pour le
direct seul. Le travail s'exécute même si la session échoue au démarrage. Sous
Linux, sélectionner `--compiler g++` et lancer l'exécutable sans suffixe `.exe`.
Les captures ne sont pas suivies dans Git.

Avec CMake directement, activer `-DCYSOKL_TRACE=ON` et
`-DCYSOKL_BUILD_EXAMPLES=ON` dans une compilation `RelWithDebInfo`.
L'instrumentation est indépendante de l'optimisation et peut aussi être activée
en Debug, Release ou Shipping. Sa présence a un coût, même sans session active ;
utiliser OFF pour des mesures sans instrumentation.

## Résoudre un seul runtime {#dependency}

CySokl réutilise d'abord la cible `CyInsightLib::CyInsightLib` fournie par le parent,
puis recherche un paquet installé `CyInsightLib 0.1.1`. À défaut, si
`CYSOKL_TRACE_FETCH=ON`, elle récupère le dépôt public GitHub au tag `v0.1.1`
(commit `bc844721f2c1be0d037cc506be4f7d0d921329a4`), la version utilisée par toutes les
bibliothèques de l'application. Ne jamais placer un jeton dans un fichier CMake ou une URL.

Le runtime doit être partagé et son instrumentation active. Une seule DLL/so doit
servir l'exécutable et tous les plugins. Les options du SDK sont limitées à leur
portée pour conserver le choix statique/partagé de l'application. Le mode OFF
n'entre jamais dans la résolution de dépendances. Pour une compilation instrumentée
explicitement hors ligne :

- Installer le SDK partagé, définir `CMAKE_PREFIX_PATH` et mettre `CYSOKL_TRACE_FETCH=OFF`.
- Fournir `-DFETCHCONTENT_SOURCE_DIR_CYINSIGHTLIB` vers des sources existantes ;
  le script expose ce réglage par `--cyinsight-source` avec `--trace`.

Le repli GitHub est épinglé ; une cible parent ou des sources locales relèvent de
l'application et doivent respecter ce contrat. Garder compatibles l'ABI du
compilateur, l'architecture, la bibliothèque standard, le runtime C/C++ et les
sanitizers. Un SDK récupéré hérite des sanitizers du projet ; un paquet installé
doit fournir une variante correspondante.

## Laisser l'application posséder la session {#session}

La bibliothèque émet portées et diagnostics, mais ne construit jamais de session,
n'ouvre aucune capture, ne nomme pas les threads applicatifs et ne démarre pas la
collecte. Une application minimale lie `CySokl::CySokl` et contrôle la session :

```cpp
#include <cysokl/CySokl.h>
#if CYSOKL_TRACE_ENABLED
#include <CyInsightLib/CyInsight.hpp>
#endif

int main() {
#if CYSOKL_TRACE_ENABLED
    cyi::Session session;
    cyi::Config config;
    config.file = "application.cytrace";
    std::string error;
    const bool tracing = session.Start(config, error);
    CYI_THREAD_NAME("Main");
    CYI_FRAME_BEGIN(0);
#endif
    {
        CYSOKL_TRACE_SCOPE("Application/Update");
        cysokl::Vector<int> values;
        values.push_back(42);
    }
#if CYSOKL_TRACE_ENABLED
    CYI_FRAME_END();
    session.Stop();
    return tracing ? 0 : 1;
#else
    return 0;
#endif
}
```

Traiter `error` dans l'interface ou le journal de l'application. `Session::Read()`
renvoie les données collectées et peut allouer : l'appeler hors du travail mesuré.
Avec `background_thread=false`, appeler `Pump()` explicitement, comme l'exemple
complet `CyInsightCapture.cpp`. Le header `Trace.hpp` et la cible
`CyInsightLib::Trace` permettent de lire les captures par `ReadTrace`.

## Intégrer les modules et paquets installés {#modules}

Choisir le mode de trace une fois au niveau applicatif, avant d'ajouter CySokl :

```cmake
option(MYAPP_TRACE "Instrument application components" OFF)
set(CYSOKL_TRACE ${MYAPP_TRACE})
add_subdirectory(external/CySokl)
add_executable(MyApplication main.cpp)
target_link_libraries(MyApplication PRIVATE CySokl::CySokl)
```

La cible exportée transmet `CYSOKL_TRACE_ENABLED` et le SDK si activé. Utiliser
cette cible dans chaque consommateur des templates instrumentés pour préserver
l'ODR. Préférer une liaison PUBLIC pour une bibliothèque exposant des headers
instrumentés. Si le parent fournit déjà le SDK, CySokl réutilise sa cible.

Pour les bibliothèques installées séparément,
`find_package(CySokl 0.2 CONFIG REQUIRED)` résout CyInsightLib via `find_dependency`
si le paquet est instrumenté. `CySokl_TRACE_ENABLED` indique son mode ; modifier
la macro du consommateur ne retire pas l'instrumentation d'un binaire déjà
compilé. Recompiler pour changer de mode. Si CySokl récupère le SDK et que
l'installation est active, elle installe le paquet SDK partagé à ses côtés.

Les tests/exemples Windows fournis copient le runtime partagé près de leurs
exécutables. Une application parent doit le déployer elle-même, par exemple :

```cmake
if(WIN32 AND MYAPP_TRACE)
    add_custom_command(TARGET MyApplication POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:CyInsightLib::CyInsightLib>
            $<TARGET_FILE_DIR:MyApplication>)
endif()
```

Sous Linux, les chemins de chargement doivent résoudre le même
`libCyInsightLib.so` ; Android embarque un runtime partagé compatible par ABI.
Pour l'état global propre à CySokl entre plugins, sélectionner aussi
[CySokl partagée](doc:integration#linkage).

## Événements disponibles et limites {#events}

| Événement | Signification |
| --- | --- |
| `CySokl/Memory/Allocate`, `Free` | Appels alignés au tas global |
| `CySokl/Memory/RequestedBytes` | Taille de la dernière demande ; pas un compteur d'octets vivants ou de fuites |
| `CySokl/SmallVector/Grow`, `Reallocate` | Croissance des tampons, dont `Vector` et les conteneurs qui l'utilisent |
| `CySokl/HashMap/Rehash` | Croissance des tables HashMap/HashSet |
| `CySokl/Name/Intern` | Chemin lent d'internement, synchronisation comprise ; les recherches rapides existantes restent sans instrumentation |
| `CySokl/Uuid/GenerateV4`, `GenerateV5` | Génération d'UUID |
| `CySokl/Cpu/Detect` | Détection CPU initiale, une fois par instance de bibliothèque |
| `CySokl/Diagnostics` | Avertissements pour les ensures, erreurs pour les autres échecs signalés |

Les opérations scalaires et petites recherches fréquentes ne sont pas profilées
individuellement. Les allocateurs qui contournent `alignedAlloc` doivent fournir
leurs propres métriques. Les diagnostics conservent le handler installé et le
comportement d'échec initial. Les logs sont tamponnés : un panic fatal peut
terminer le processus avant la collecte, sans garantie d'enregistrer l'erreur finale.

Fermer les portées et rejoindre les threads avant Stop et avant de décharger les
modules possédant les descriptions statiques. Ne jamais gérer une session dans
`DllMain` ou un destructeur statique de DLL. Examiner `dropped`, `oversized`,
`live_dropped` et `error` du snapshot pour juger la complétude d'une capture ;
augmenter les budgets ou collecter plus souvent si des événements sont perdus.
Les emplacements source font partie des métadonnées de trace.
