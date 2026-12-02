---
id: troubleshooting
title: Troubleshooting
description: Resolve package discovery, DLL state, allocation and capacity problems.
section: Guides
parent: overview
order: 90
revision: 1
---

## CMake cannot find CySokl {#package}

Install the library first. Point `CMAKE_PREFIX_PATH` at that installation's root,
not its include directory. It must contain `lib/cmake/CySokl/CySoklConfig.cmake`.
Request `find_package(CySokl 0.2 CONFIG REQUIRED)` for the 0.2 APIs. A consumer that
configures and links `CySokl::CySokl` confirms discovery.

## Names differ between an executable and a plugin {#modules}

Check whether each DLL embeds its own static CySokl. Link all consumers to the same
shared library and deploy that DLL/so. Rebuild all consumers against matching
headers, ABI and tier. Name IDs are local to the owning library instance; do not
read them back from a saved file.

## Allocation hooks are refused {#hooks}

`setAllocatorHooks` cannot replace the heap after the first allocation. Look for
static `Name` values, containers or startup calls that allocate before your hook
installation. Move installation earlier, remove allocating static initialization,
or select `AllocatorRef` for the relevant containers.

## A container panics or a pointer stops working {#container}

Use `try*` insertion for expected fixed-capacity exhaustion and `find` for optional
map keys. Check bounds before access. Reserve where useful, but respect the map and
slot-map erase invalidation rules. Keep handles rather than pointers into a
`SlotMap`. An out-of-memory panic is not a recoverable `Result` error.

## SIMD code faults on another computer {#simd}

Remove machine-specific ISA flags from general library code. Compile specialized
kernels separately and select them using `activeCpuBackend()`, which checks OS
support as well as CPU bits. Exercise the scalar path with
`CYSOKL_MAX_CPU_BACKEND=scalar`. Rebuild the application's dispatch table after a
runtime clamp changes.

## A check disappears in Release or Shipping {#checks}

`CY_ASSERT` may not evaluate its expression. Use ordinary code for required work,
`CY_VERIFY` for an always-evaluated condition, and `Status`/`Result` for recoverable
failures. Shipping also omits ensure reports. `CY_PANIC` and checked `at()` access
remain fatal in every build.
