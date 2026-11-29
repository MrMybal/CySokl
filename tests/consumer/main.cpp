// Consumer smoke test of the installed CySokl package.
#include <cysokl/CySokl.h>

#include <cstdio>
#include <cstring>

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
    SmallVector<Name, 4> names = {Name("Consumer.A"), Name("Consumer.B")};
    const Result<Uuid> id = Uuid::parse(Uuid::generateV5(Uuid::kNamespaceUrl, "consumer").toString());
    const CpuInfo& cpu = cpuInfo();
    std::printf("CySokl %s (%s) consumer OK: %zu names, uuid=%s, cpu=%s backend=%s\n", versionString(), shared ? "shared" : "static", names.size(),
                id ? id->toString().c_str() : "?", toString(cpu.architecture), toString(cpu.bestBackend));
    return id.ok() && names[1].view() == "Consumer.B" ? 0 : 1;
}
