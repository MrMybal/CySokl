---
id: overview
title: CySokl
description: Choose the foundation components for your C++20 application.
section: Guides
order: 0
revision: 2
next: quickstart
---

CySokl 0.2.0 is the foundation library of the Cyngine ecosystem. Use it in games,
plugins and tools that need portable types, CPU detection, containers, identifiers
and explicit error handling. It builds as a static library by default, or as a
shared library when several modules need the same process-wide state.

## Start here {#start}

- [Build and install](doc:quickstart) a first application.
- [Integrate with CMake](doc:integration) and choose static or shared linkage.
- [Choose containers](doc:containers) and [control allocations](doc:memory).
- [Identify objects](doc:identity) with names, UUIDs, type IDs and handles.
- [Select CPU kernels](doc:platform), [handle failures](doc:diagnostics), or use
  [text, numerics and random generators](doc:utilities).
- [Diagnose common integration problems](doc:troubleshooting).
- [Capture application and library traces](doc:tracing) with optional CyInsightLib instrumentation.

## Responsibilities {#scope}

| Area | Public headers under `cysokl/` |
| --- | --- |
| Platform and SIMD | `platform/Platform.h`, `Macros.h`, `Endian.h`, `Cpu.h` |
| Types and identity | `types/Primitives.h`, `BitFlags.h`, `Version.h`, `Status.h`, `Handle.h`, `HandlePool.h`, `Uuid.h`, `Delegate.h`, `TypeId.h` |
| Hashing | `hash/Hash.h`, `Hasher.h`, `Name.h` |
| Containers | `containers/Vector.h`, `SmallVector.h`, `FixedVector.h`, `HashMap.h`, `SlotMap.h`, `RingBuffer.h`, `Bitset.h`, `Span.h` |
| Memory and ownership | `memory/AlignedAlloc.h`, `Allocator.h`, `RefCounted.h`, `ScopeGuard.h` |
| Text and utilities | `text/FixedString.h`, `Utf.h`, `types/Numeric.h`, `Random.h`, `thread/SpinLock.h`, `diag/Assert.h` |

The umbrella header is `<cysokl/CySokl.h>`. Include individual headers to limit
compilation work. Public headers avoid OS headers; platform implementation stays
inside the compiled library. CySokl needs only the C++ standard library and compiler
intrinsics in its default build. Optional CyInsightLib tracing uses a shared runtime;
CyDoc is separate documentation tooling.

CySkalyr supplies 3D/4D maths; Cyngine Core supplies jobs, plugins, logging and
specialized allocators. CySokl supplies the allocator interface and CPU capabilities
those layers can use.

## Version and portability {#compatibility}

Version 0.2.0 adds allocator policies and foundation utilities. The 0.x shared-library
ABI changes with the minor version; rebuild consumers when moving between minors.
The CMake package uses `SameMajorVersion`, so request at least `0.2` when using these APIs.

Windows x64 and Linux x64 are covered by the existing build presets. Android arm64
has NDK presets; the recorded Android runs cover 0.1.0, not the 0.2.0 additions.
macOS presets and Windows ARM64 code paths exist, but macOS execution and Windows
ARM64 runtime support have not been validated. A preset is not a prebuilt download.

CySokl is [MIT licensed](doc:license). Read the
[version notes](https://github.com/MrMybal/CySokl/blob/main/VERSION.md) and report
reproducible problems through the [issue tracker](https://github.com/MrMybal/CySokl/issues).
