---
id: quickstart
title: Build your first application
description: Build, install and consume CySokl with CMake.
section: Guides
parent: overview
order: 10
revision: 1
previous: overview
next: integration
---

## Requirements {#requirements}

Use CMake 3.24+, a C++20 compiler and a build tool such as Ninja. The supplied
presets use MSVC, clang-cl, GCC, Clang, AppleClang or the Android NDK. Python 3 is
needed only for the helper scripts. Windows source builds need the Visual Studio
C++ tools; `scripts/build.py` loads their developer environment automatically.

## Build and install {#build}

From a checkout, the portable helper builds Release, runs the tests and installs:

```sh
git clone https://github.com/MrMybal/CySokl.git
cd CySokl
python scripts/build.py --install-prefix build/install
```

Alternatively, run a preset from a configured compiler environment:

```sh
cmake --preset windows-msvc-release
cmake --build --preset windows-msvc-release
ctest --preset windows-msvc-release
cmake --install build/windows-msvc-release --prefix build/install
```

On Linux, use `linux-gcc-release` in all three preset commands and in the build
directory. The C++ build does not download dependencies. The installed package
contains headers, the library, CMake targets and this complete manual.

## Create a consumer {#consumer}

Create a separate directory containing this `CMakeLists.txt` and `main.cpp`:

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

Configure with `-DCMAKE_PREFIX_PATH` set to the absolute `build/install` directory,
then build and run `example`. It prints one name, the usable CPU backend and a
deterministic UUID. CMake propagates the C++20 requirement and thread library.

If the package cannot be found, see [package discovery](doc:troubleshooting#package).
For DLL deployment and subdirectory use, continue to [integration](doc:integration).
