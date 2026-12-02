// Consumer smoke test of the installed CySokl package.
#include <cysokl/CySokl.h>

#include <cstdio>
#include <cstring>
#if CYSOKL_TRACE_ENABLED
#include <CyInsightLib/CyInsight.hpp>
#endif

int main(int argc, char** argv) {
    using namespace cysokl;
#if defined(CYSOKL_SHARED)
    const bool shared = true;
#else
    const bool shared = false;
#endif
    if (argc > 1 && ((std::strcmp(argv[1], "--expect-shared") == 0) != shared)) {
        std::fprintf(stderr, "unexpected package flavour: CYSOKL_SHARED is %s\n", shared ? "defined" : "not defined");
        return 1;
    }
    if (linkedVersion() != kCySoklVersion) {
        std::fprintf(stderr, "header/library version mismatch\n");
        return 1;
    }
#if CYSOKL_TRACE_ENABLED
    cyi::Session session;
    cyi::Config config;
    config.background_thread = false;
    std::string error;
    if (!session.Start(config, error)) {
        std::fprintf(stderr, "consumer trace start failed: %s\n", error.c_str());
        return 1;
    }
#endif
    SmallVector<Name, 4> names = {Name("Consumer.A"), Name("Consumer.B")};
    const Result<Uuid> id = Uuid::parse(Uuid::generateV5(Uuid::kNamespaceUrl, "consumer").toString());
    const CpuInfo& cpu = cpuInfo();
    std::printf("CySokl %s (%s) consumer OK: %zu names, uuid=%s, cpu=%s backend=%s\n", versionString(),
                shared ? "shared" : "static", names.size(), id ? id->toString().c_str() : "?",
                toString(cpu.architecture), toString(cpu.bestBackend));
    bool traceOk = true;
#if CYSOKL_TRACE_ENABLED
    session.Pump();
    const auto snapshot = session.Read();
    traceOk = false;
    for (const auto& scope : snapshot.latest_scopes) {
        traceOk = traceOk || scope.name == "CySokl/Uuid/GenerateV5";
    }
    traceOk = traceOk && snapshot.error.empty() && snapshot.dropped == 0;
    session.Stop();
#endif
    return id.ok() && names[1].view() == "Consumer.B" && traceOk ? 0 : 1;
}
