// CySokl - SharedPlugin.h
// Interface of the test plugin (a separate shared library linking the shared CySokl).
#pragma once

#include "cysokl/diag/Assert.h"
#include "cysokl/platform/Cpu.h"
#include "cysokl/platform/Macros.h"
#include "cysokl/types/Primitives.h"

#if defined(CYSOKL_TEST_PLUGIN_BUILDING)
#define CYSOKL_TEST_PLUGIN_API extern "C" CY_DLL_EXPORT
#else
#define CYSOKL_TEST_PLUGIN_API extern "C" CY_DLL_IMPORT
#endif

/// Interns `text` from inside the plugin and returns the id.
CYSOKL_TEST_PLUGIN_API cysokl::u32 pluginInternName(const char* text);
/// Resolves an id (created anywhere in the process) from inside the plugin.
CYSOKL_TEST_PLUGIN_API const char* pluginNameText(cysokl::u32 id);
/// The assert handler as seen from the plugin.
CYSOKL_TEST_PLUGIN_API cysokl::AssertHandler pluginAssertHandler();
/// Fails a CY_ENSURE inside the plugin; returns the condition value (false).
CYSOKL_TEST_PLUGIN_API bool pluginFailEnsure();
/// Active SIMD backend as seen from the plugin.
CYSOKL_TEST_PLUGIN_API cysokl::CpuBackend pluginActiveBackend();
/// CPU info address as seen from the plugin (must be the same object as in the executable).
CYSOKL_TEST_PLUGIN_API const cysokl::CpuInfo* pluginCpuInfo();
/// Allocation hooks state as seen from the plugin.
CYSOKL_TEST_PLUGIN_API bool pluginAllocatorInUse();
