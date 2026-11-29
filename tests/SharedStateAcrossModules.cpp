// CySokl - SharedStateAcrossModules.cpp
// Built only with CYSOKL_BUILD_SHARED=ON: the executable and a plugin shared library both link
// the shared CySokl, and must observe ONE process-wide state (Name table, assert handler, CPU
// backend clamp, allocation hooks).
//
// Copyright (c) 2026 MrMybal CyberAlien - MIT License
#include "SharedPlugin.h"

#include "cysokl/hash/Name.h"
#include "cysokl/memory/AlignedAlloc.h"

#include "TestHarness.h"

#include <atomic>
#include <cstring>
#include <string>

#if !defined(CYSOKL_SHARED)
#error "this test requires the shared CySokl build (CYSOKL_SHARED is propagated by CySokl::CySokl)"
#endif

using namespace cysokl;

namespace {
std::atomic<int> gEnsureReports{0};
std::string gLastMessage;
AssertAction executableHandler(const AssertInfo& info, void*) {
    gEnsureReports.fetch_add(1);
    gLastMessage = info.message;
    return AssertAction::Continue;
}
} // namespace

CYSOKL_TEST(Shared_NameTableIsUnique) {
    const Name fromExe("Shared.Module.Name");
    const u32 fromPlugin = pluginInternName("Shared.Module.Name");
    CHECK_EQ(fromPlugin, fromExe.id()); // same table: same id
    CHECK(std::strcmp(pluginNameText(fromExe.id()), "Shared.Module.Name") == 0);

    const u32 pluginOnly = pluginInternName("Shared.Created.In.Plugin");
    CHECK_EQ(Name::fromId(pluginOnly).view(), std::string_view("Shared.Created.In.Plugin"));
    CHECK(Name::find("Shared.Created.In.Plugin").id() == pluginOnly);
}

CYSOKL_TEST(Shared_AssertHandlerIsUnique) {
    setAssertHandler(&executableHandler);
    CHECK(pluginAssertHandler() == &executableHandler);
    CHECK(!pluginFailEnsure());
    CHECK_EQ(gEnsureReports.load(), 1); // the plugin's failure reached the executable's handler
    CHECK_EQ(gLastMessage, std::string("raised inside the plugin"));
    setAssertHandler(nullptr);
    CHECK(pluginAssertHandler() == &defaultAssertHandler);
}

CYSOKL_TEST(Shared_CpuStateIsUnique) {
    CHECK(pluginCpuInfo() == &cpuInfo());
    setMaxCpuBackend(CpuBackend::Scalar);
    CHECK(pluginActiveBackend() == CpuBackend::Scalar);
    resetMaxCpuBackend();
    CHECK(pluginActiveBackend() == cpuInfo().bestBackend);
}

CYSOKL_TEST(Shared_AllocatorStateIsUnique) {
    void* p = alignedAlloc(64); // the Name table above already allocated anyway
    alignedFree(p);
    CHECK(allocatorInUse());
    CHECK(pluginAllocatorInUse());
}

int main(int argc, char** argv) { return cysokl::test::runAll("shared_state_across_modules", argc, argv); }
