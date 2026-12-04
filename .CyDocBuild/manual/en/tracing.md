---
id: tracing
title: Debugging and profiling with CyInsightLib
description: Collect application, library and plugin events in one session.
section: Guides
parent: diagnostics
order: 75
revision: 3
---

## Enable instrumentation {#build}

CySokl uses the [CyInsightLib integration contract](https://github.com/MrMybal/CyInsightLib/blob/main/docs/Integration.md).
`CYSOKL_TRACE` defaults to OFF. In that mode no SDK headers, runtime, package
discovery or download are needed, and instrumentation arguments are not evaluated.

On Windows, with Visual Studio C++ tools installed:

```sh
python scripts/build.py --compiler cl --config RelWithDebInfo --build-dir build/trace --trace
build/trace/cysokl_example_CyInsightCapture.exe
```

The example runs four frames and a worker, prints live scope counts and writes
`cysokl.cytrace` to its working directory. Supply an output path as its first
argument, or an empty string for live-only collection. The work still runs if
session startup fails. On Linux, select `--compiler g++` and run the executable
without the `.exe` suffix. Trace files are not version-controlled.

With CMake directly, enable `-DCYSOKL_TRACE=ON` and
`-DCYSOKL_BUILD_EXAMPLES=ON` in a `RelWithDebInfo` build. Instrumentation is
independent of optimization and may also be enabled in Debug, Release or Shipping.
It has overhead while compiled in, even if no session is running; use OFF for
uninstrumented performance measurements.

## Resolve one runtime {#dependency}

CySokl first reuses a parent-provided `CyInsightLib::CyInsightLib` target, then looks
for an installed `CyInsightLib 0.1.1` package. Otherwise, when
`CYSOKL_TRACE_FETCH=ON`, it retrieves the public GitHub repository at tag `v0.1.1`
(commit `bc844721f2c1be0d037cc506be4f7d0d921329a4`), the version every library of the
application uses. Never put a token in a CMake file or URL.

The runtime must be shared, with instrumentation enabled. A single DLL/so must
serve the executable and all plugins. SDK build options are scoped so they do not
change the application's static/shared choice. Default OFF builds never enter
dependency resolution. For an explicitly offline trace build, either:

- Install the shared SDK and set `CMAKE_PREFIX_PATH`, with `CYSOKL_TRACE_FETCH=OFF`.
- Pass `-DFETCHCONTENT_SOURCE_DIR_CYINSIGHTLIB` pointing at an existing checkout;
  the helper exposes this as `--cyinsight-source` together with `--trace`.

The GitHub fallback is pinned; a parent-supplied target or local checkout is the
application's responsibility and must be compatible with that integration contract.
Keep compiler ABI, architecture, standard library, C/C++ runtime and sanitizer
configuration compatible. A fetched SDK inherits the host's sanitizer settings;
an installed package must provide a matching variant.

## Let the application own the session {#session}

The library emits scopes and diagnostics, but never constructs a session, opens a
capture file, names application threads or starts collection. A minimal application
links `CySokl::CySokl` and controls the session:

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

Handle `error` in the application's own UI or logger. `Session::Read()` returns
the collected snapshot and can allocate: call it outside measured work. With
`background_thread=false`, call `Pump()` explicitly, as the complete
`CyInsightCapture.cpp` example does. The SDK's `Trace.hpp` and
`CyInsightLib::Trace` target can read saved captures with `ReadTrace`.

## Integrate modules and installed packages {#modules}

Choose the trace mode once at application level, before adding CySokl:

```cmake
option(MYAPP_TRACE "Instrument application components" OFF)
set(CYSOKL_TRACE ${MYAPP_TRACE})
add_subdirectory(external/CySokl)
add_executable(MyApplication main.cpp)
target_link_libraries(MyApplication PRIVATE CySokl::CySokl)
```

The exported target propagates `CYSOKL_TRACE_ENABLED` and the SDK when enabled.
Use the target in every consumer of instrumented templates to preserve ODR
consistency. Prefer PUBLIC linkage for a library exposing instrumented headers.
If the parent already provides the SDK, CySokl reuses that target.

For separately installed libraries, `find_package(CySokl 0.2 CONFIG REQUIRED)`
resolves CyInsightLib through `find_dependency` when the installed package is
instrumented. `CySokl_TRACE_ENABLED` reports its mode; changing a consumer's macro
does not remove instrumentation from a previously built binary. Rebuild to change
mode. When CySokl fetches the SDK and installation is enabled, it installs the
shared SDK package alongside CySokl.

The supplied Windows tests/examples copy the shared runtime beside their
executables. A parent application must deploy it itself, for example:

```cmake
if(WIN32 AND MYAPP_TRACE)
    add_custom_command(TARGET MyApplication POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:CyInsightLib::CyInsightLib>
            $<TARGET_FILE_DIR:MyApplication>)
endif()
```

Linux deployment must resolve the same `libCyInsightLib.so` through its runtime
search paths; Android packages one compatible shared runtime per ABI. For CySokl's
own global state across plugins, also select [shared CySokl](doc:integration#linkage).

## Available events and limits {#events}

| Event | Meaning |
| --- | --- |
| `CySokl/Memory/Allocate`, `Free` | Aligned global-heap calls |
| `CySokl/Memory/RequestedBytes` | Last allocation request size; not a live-byte or leak counter |
| `CySokl/SmallVector/Grow`, `Reallocate` | Buffer growth, including `Vector` and containers using it |
| `CySokl/HashMap/Rehash` | HashMap/HashSet table growth |
| `CySokl/Name/Intern` | Interning slow path, including synchronization; existing-name fast paths remain uninstrumented |
| `CySokl/Uuid/GenerateV4`, `GenerateV5` | UUID generation |
| `CySokl/Cpu/Detect` | Initial CPU detection, once per library instance |
| `CySokl/Diagnostics` | Warning logs for ensures, error logs for other reported failures |

Scalars and small hot lookups are not individually profiled. Custom allocators that
bypass `alignedAlloc` need their own allocation metrics. Diagnostic reporting keeps
the installed handler and original failure behavior. Logs are buffered; a fatal
panic can exit before collection, so a saved final error is not guaranteed.

Keep scopes closed and workers joined before Stop and before unloading modules
that own static event descriptions. Never manage a session from `DllMain` or a DLL
static destructor. Inspect snapshot `dropped`, `oversized`, `live_dropped` and
`error` when deciding whether a capture is complete; increase budgets or collect
more often if events are lost. Source locations are part of the trace metadata.
