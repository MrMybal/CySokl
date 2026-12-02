---
id: quickstart
title: Compiler une première application
description: Compiler, installer et utiliser CySokl avec CMake.
section: Guides
parent: overview
order: 10
sourceRevision: 1
previous: overview
next: integration
---

## Prérequis {#requirements}

Utiliser CMake 3.24+, un compilateur C++20 et un outil de compilation tel que Ninja.
Les préréglages utilisent MSVC, clang-cl, GCC, Clang, AppleClang ou le NDK Android.
Python 3 sert uniquement aux scripts d'aide. Sous Windows, les outils C++ de Visual
Studio sont nécessaires ; `scripts/build.py` charge automatiquement leur
environnement de développement.

## Compiler et installer {#build}

Depuis les sources, le script portable compile en Release, lance les tests et installe :

```sh
git clone https://github.com/MrMybal/CySokl.git
cd CySokl
python scripts/build.py --install-prefix build/install
```

Autre possibilité : utiliser un préréglage depuis un environnement de compilation configuré :

```sh
cmake --preset windows-msvc-release
cmake --build --preset windows-msvc-release
ctest --preset windows-msvc-release
cmake --install build/windows-msvc-release --prefix build/install
```

Sous Linux, remplacer le nom par `linux-gcc-release` dans les trois commandes et
dans le répertoire de compilation. La compilation C++ ne télécharge aucune
dépendance. Le paquet installé contient les headers, la bibliothèque, les cibles
CMake et ce manuel complet.

## Créer un consommateur {#consumer}

Créer un répertoire séparé contenant ce `CMakeLists.txt` et ce `main.cpp` :

```cmake
cmake_minimum_required(VERSION 3.24)
project(Example LANGUAGES CXX)
find_package(CySokl 0.2 CONFIG REQUIRED)
add_executable(example main.cpp)
target_link_libraries(example PRIVATE CySokl::CySokl)
```

```cpp
#include <cysokl/CySokl.h>
#include <cstdio>

int main() {
    cysokl::SmallVector<cysokl::Name, 8> names;
    names.emplace_back("Spine_01");
    const auto id = cysokl::Uuid::generateV5(
        cysokl::Uuid::kNamespaceUrl, "/Game/Rock");
    std::printf("%zu %s %s\n", names.size(),
        cysokl::toString(cysokl::activeCpuBackend()), id.toString().c_str());
}
```

Configurer avec `-DCMAKE_PREFIX_PATH` pointant sur le chemin absolu de
`build/install`, puis compiler et lancer `example`. Il affiche un nom, le backend
CPU utilisable et un UUID déterministe. CMake transmet l'exigence C++20 et la
bibliothèque de threads.

Si le paquet est introuvable, consulter la [recherche du paquet](doc:troubleshooting#package).
Pour le déploiement des DLL et l'utilisation en sous-répertoire, poursuivre avec
l'[intégration](doc:integration).
