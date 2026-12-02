// An application-owned CyInsightLib session collecting CySokl and worker timings.
// Run with an optional UTF-8 output path; the default is cysokl.cytrace.
// Copyright (c) 2026 MrMybal CyberAlien - MIT License
#include "cysokl/CySokl.h"

#include <cstdio>
#include <thread>

#if CYSOKL_TRACE_ENABLED
#include <CyInsightLib/CyInsight.hpp>
CYI_VALUE_DEFINE(kObjectCount, "Application/ObjectCount", "objects", UInt64);
#endif

int main(int argc, char** argv) {
#if CYSOKL_TRACE_ENABLED
    cyi::Session session;
    cyi::Config config;
    config.file = argc > 1 ? argv[1] : "cysokl.cytrace";
    config.background_thread = false;
    config.events_per_thread = 4096;
    std::string error;
    const bool tracing = session.Start(config, error);
    if (!tracing)
        std::fprintf(stderr, "Tracing unavailable: %s\n", error.c_str());
    CYI_THREAD_NAME("Application");
#else
    CY_UNUSED(argc);
    CY_UNUSED(argv);
#endif
    cysokl::usize objectCount = 0;
    for (cysokl::u64 frame = 0; frame < 4; ++frame) {
#if CYSOKL_TRACE_ENABLED
        CYI_FRAME_BEGIN(frame);
#endif
        {
            CYSOKL_TRACE_SCOPE("Application/Update");
            cysokl::Vector<cysokl::Uuid> objects;
            cysokl::HashMap<cysokl::Name, int> index;
            for (int i = 0; i < 16; ++i) {
                auto label = cysokl::FixedString<63>::format("Demo.Object.%d", i);
                index.insert(cysokl::Name(label.view()), i);
                objects.push_back(cysokl::Uuid::generateV5(cysokl::Uuid::kNamespaceUrl, label.view()));
            }
            std::thread worker([] {
#if CYSOKL_TRACE_ENABLED
                CYI_THREAD_NAME("Worker");
#endif
                CYSOKL_TRACE_SCOPE("Application/Worker");
                (void)cysokl::Uuid::generateV4();
            });
            worker.join();
            objectCount = objects.size();
#if CYSOKL_TRACE_ENABLED
            CYI_VALUE_SET(kObjectCount, objectCount);
#endif
        }
#if CYSOKL_TRACE_ENABLED
        CYI_FRAME_END();
        if (tracing) {
            session.Pump();
            const auto snapshot = session.Read(); // Outside the measured work.
            std::printf("frame %llu: %zu scopes, %llu dropped\n", static_cast<unsigned long long>(frame),
                        snapshot.latest_scopes.size(), static_cast<unsigned long long>(snapshot.dropped));
        }
#endif
    }
#if CYSOKL_TRACE_ENABLED
    session.Stop(); // Workers joined, all scopes closed, before unloading any module.
    if (tracing)
        std::printf("Capture: %s\n", config.file.empty() ? "live only" : config.file.c_str());
#else
    std::puts("Trace OFF: no CyInsightLib headers or runtime needed.");
#endif
    std::printf("Processed %zu objects per frame.\n", objectCount);
    return objectCount == 16 ? 0 : 1;
}
