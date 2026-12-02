// CySokl - SharedPlugin.cpp
// Test plugin: a shared library of its own, linking the SHARED CySokl.
#include "SharedPlugin.h"

#include "cysokl/diag/Trace.h"
#include "cysokl/hash/Name.h"
#include "cysokl/memory/AlignedAlloc.h"

cysokl::u32 pluginInternName(const char* text) {
    CYSOKL_TRACE_SCOPE("CySokl/TestPlugin/InternName");
    return cysokl::Name(text).id();
}
const char* pluginNameText(cysokl::u32 id) { return cysokl::Name::fromId(id).c_str(); }
cysokl::AssertHandler pluginAssertHandler() { return cysokl::assertHandler(); }
bool pluginFailEnsure() {
    const int zero = 0;
    return CY_ENSURE_MSG(zero == 1, "raised inside the plugin");
}
cysokl::CpuBackend pluginActiveBackend() { return cysokl::activeCpuBackend(); }
const cysokl::CpuInfo* pluginCpuInfo() { return &cysokl::cpuInfo(); }
bool pluginAllocatorInUse() { return cysokl::allocatorInUse(); }
