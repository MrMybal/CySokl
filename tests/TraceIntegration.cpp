// Copyright (c) 2026 MrMybal CyberAlien - MIT License
#include "TestHarness.h"
#include "cysokl/CySokl.h"

#include <CyInsightLib/CyInsight.hpp>
#include <CyInsightLib/Trace.hpp>

#include <thread>
#include <unordered_map>
#include <unordered_set>

#if defined(CYSOKL_TRACE_TEST_PLUGIN)
#include "SharedPlugin.h"
#endif

namespace {

class Visitor final : public cyi::TraceVisitor {
  public:
    void Site(const cyi::SiteInfo& site) override { names[site.id] = site.name; }
    void Event(const cyi::TraceEvent& event) override {
        if (event.kind == cyi::Kind::Scope) {
            scopes.insert(names.at(event.site));
            threads.insert(event.thread);
            CHECK(event.end_ns >= event.timestamp_ns);
        }
        if (event.kind == cyi::Kind::Value && names.at(event.site) == "CySokl/Memory/RequestedBytes") {
            CHECK(event.value.AsUnsigned() > 0);
            allocationMetric = true;
        }
        if (event.kind == cyi::Kind::Log && event.text == "trace integration ensure") {
            CHECK(event.level == cyi::Level::Warning);
            diagnostic = true;
        }
    }
    std::unordered_map<std::uint64_t, std::string> names;
    std::unordered_set<std::string> scopes;
    std::unordered_set<std::uint32_t> threads;
    bool allocationMetric = false;
    bool diagnostic = false;
};

cysokl::AssertAction continueEnsure(const cysokl::AssertInfo&, void*) {
    return cysokl::AssertAction::Continue;
}

CYSOKL_TEST(ApplicationOwnsTheLibraryAndPluginTrace) {
    // Calling instrumented code must work before there is any session.
    CHECK(!cysokl::Uuid::generateV5(cysokl::Uuid::kNamespaceUrl, "before-session").isNil());

    cyi::Session session;
    cyi::Config config;
    config.file = "cysokl-integration.cytrace";
    config.background_thread = false;
    config.max_threads = 8;
    config.events_per_thread = 4096;
    std::string error;
    const bool started = session.Start(config, error);
    CHECK(started);
    if (!started)
        return;

    CYI_THREAD_NAME("Application");
    CYI_FRAME_BEGIN(7);
    {
        CYI_SCOPE("Application/Update");
        cysokl::SmallVector<int, 1> values;
        values.push_back(1);
        values.push_back(2);
        values.reserve(32);
        cysokl::HashMap<int, int> map;
        map.insert(1, 2);
        const int* found = map.find(1);
        CHECK(found != nullptr);
        if (found != nullptr)
            CHECK_EQ(*found, 2);
        CHECK(!cysokl::Name("CySokl.Trace.Integration").view().empty());
        CHECK(!cysokl::Uuid::generateV4().isNil());
        (void)cysokl::cpuInfo();
        const auto previous = cysokl::setAssertHandler(&continueEnsure);
        const int zero = 0;
        CHECK(!CY_ENSURE_MSG(zero == 1, "trace integration ensure"));
        cysokl::setAssertHandler(previous);
#if defined(CYSOKL_TRACE_TEST_PLUGIN)
        const auto id = pluginInternName("CySokl.Trace.Plugin");
        CHECK_EQ(id, cysokl::Name("CySokl.Trace.Plugin").id());
#endif
        std::thread worker([] {
            CYI_THREAD_NAME("Worker");
            CYI_SCOPE("Application/Worker");
            (void)cysokl::Uuid::generateV5(cysokl::Uuid::kNamespaceUrl, "worker");
        });
        worker.join();
    }
    CYI_FRAME_END();
    session.Pump();
    const auto live = session.Read();
    CHECK(live.error.empty());
    CHECK_EQ(live.dropped, 0u);
    CHECK_EQ(live.live_dropped, 0u);
    bool libraryVisible = false;
    for (const auto& scope : live.latest_scopes) {
        libraryVisible = libraryVisible || scope.name == "CySokl/Memory/Allocate";
    }
    CHECK(libraryVisible);
    session.Stop();

    Visitor visitor;
    cyi::TraceSummary summary;
    CHECK(cyi::ReadTrace(config.file, visitor, summary, error, false));
    CHECK(error.empty());
    CHECK(summary.complete);
    CHECK_EQ(summary.dropped, 0u);
    CHECK_EQ(summary.oversized, 0u);
    CHECK(visitor.threads.size() >= 2);
    CHECK(visitor.allocationMetric);
#if CYSOKL_ENABLE_ENSURES
    CHECK(visitor.diagnostic);
#endif
    for (const char* name : {"Application/Update", "Application/Worker", "CySokl/Memory/Allocate", "CySokl/Memory/Free",
                             "CySokl/SmallVector/Grow", "CySokl/SmallVector/Reallocate", "CySokl/HashMap/Rehash",
                             "CySokl/Name/Intern", "CySokl/Uuid/GenerateV4", "CySokl/Uuid/GenerateV5"}) {
        CHECK(visitor.scopes.contains(name));
    }
#if defined(CYSOKL_TRACE_TEST_PLUGIN)
    CHECK(visitor.scopes.contains("CySokl/TestPlugin/InternName"));
#endif
    // Stop removes tracing, not functionality; the library still owns no session.
    CHECK(!cysokl::Uuid::generateV4().isNil());
}

} // namespace

int main() {
    return cysokl::test::runAll("CyInsightLib integration");
}
