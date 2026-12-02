---
id: integration
title: CMake and module integration
description: Share one CySokl state across your executable and plugins.
section: Guides
parent: overview
order: 20
revision: 2
---

## Consume the exported target {#cmake}

```cmake
find_package(CySokl 0.2 CONFIG REQUIRED)
target_link_libraries(MyTarget PRIVATE CySokl::CySokl)
```

For a checked-out subproject, use `add_subdirectory(external/CySokl)` and link the
same target. `CYSOKL_INSTALL` defaults to ON only for a top-level build. Tests,
examples, measurements and shared linkage are opt-in outside the supplied presets.
The target propagates include paths, C++20 and `Threads::Threads`; shared mode also
propagates `CYSOKL_SHARED=1`, and Shipping mode propagates its build-tier definition.
Private warning and sanitizer flags are not exported as consumer requirements.
`CYSOKL_TRACE_ENABLED` records the library's instrumentation mode. Trace-enabled
builds also propagate the common CyInsightLib runtime; see [tracing](doc:tracing).

## Choose static or shared linkage {#linkage}

| Layout | Configuration |
| --- | --- |
| One executable or exactly one module owns CySokl | Default static library |
| Executable, Core DLL and plugins all call CySokl | `-DCYSOKL_BUILD_SHARED=ON`, all linked to the same shared library |

The `Name` table, allocator hooks, assertion handler and CPU state are process-wide
only within one library instance. Linking a separate static copy into each DLL
creates separate states. Never exchange `Name` IDs between such copies.

On Windows, deploy `cysokl.dll` beside the executable (Debug: `cysokld.dll`) or in a
loader search directory. CMake installs it to `bin/`. Linux uses
`libcysokl.so.0.2`; arrange the application's runtime search path. Do not mix static
and shared copies in one process. Keep compiler ABI, runtime library and build tier
consistent between modules.

## Configure options {#options}

| Option | Default | Purpose |
| --- | --- | --- |
| `CYSOKL_BUILD_TESTS` | OFF | Regression tests and standalone header checks |
| `CYSOKL_BUILD_EXAMPLES` | OFF | Three runnable examples |
| `CYSOKL_BUILD_MEASUREMENTS` | OFF | Measurement executable |
| `CYSOKL_BUILD_SHARED` | OFF | Shared process state across modules |
| `CYSOKL_WARNINGS_AS_ERRORS` | OFF | Treat compiler warnings as errors |
| `CYSOKL_SANITIZE_ADDRESS` | OFF | AddressSanitizer, plus UBSan where configured |
| `CYSOKL_SANITIZE_THREAD` | OFF | ThreadSanitizer on supported Unix toolchains |
| `CYSOKL_BUILD_TIER` | empty | `Shipping` disables ensure reports; other tiers follow `NDEBUG` |
| `CYSOKL_TRACE` | OFF | Emit CyInsightLib scopes and diagnostics into the application's session |
| `CYSOKL_TRACE_FETCH` | ON | Permit pinned SDK retrieval only when tracing is enabled and no common target/package exists |

Keep the library at the baseline ISA. Compile specialized SIMD kernels separately;
see [CPU dispatch](doc:platform#dispatch). Avoid global `-march=native`, fast-math,
`-Ofast` and `/fp:fast`; a top-level CySokl build rejects those options.

Install [allocation hooks](doc:memory#hooks) before any static initialization or
startup code allocates through CySokl. Remove callbacks into a plugin before
unloading it. Interned strings remain owned by the shared CySokl instance.
