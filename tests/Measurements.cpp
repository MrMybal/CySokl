// CySokl - Measurements.cpp
// Performance measurements (not a pass/fail test): XXH64 throughput, Name lookups, SPSC queue
// throughput, SmallVector vs std::vector, UUID generation. Build with CYSOKL_BUILD_MEASUREMENTS=ON
// in an optimised configuration (Release / RelWithDebInfo).
//
//   cysokl_measurements            # full run
//   cysokl_measurements --quick    # shorter iterations (smoke run)
//
// Copyright (c) 2026 MrMybal CyberAlien - MIT License
#include "cysokl/CySokl.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

using namespace cysokl;
using Clock = std::chrono::steady_clock;

namespace {

bool gQuick = false;

/// Prevents the optimiser from discarding a computed value.
template <typename T>
CY_NOINLINE void sink(const T& value) {
    static thread_local volatile unsigned char bucket; // per thread: no shared cache line
    unsigned char bytes[sizeof(T)];
    std::memcpy(bytes, &value, sizeof(T));
    bucket = static_cast<unsigned char>(bucket ^ bytes[0]);
}

double secondsSince(Clock::time_point start) { return std::chrono::duration<double>(Clock::now() - start).count(); }

/// Runs `fn` (which performs `opsPerCall` operations) for at least `minSeconds`; returns ns/op.
/// Calls are batched so that clock reads (~20 ns on some OSes) do not pollute tiny operations.
template <typename F>
double nsPerOp(F&& fn, double opsPerCall, double minSeconds = 0.25) {
    if (gQuick) {
        minSeconds = 0.02;
    }
    fn(); // warm-up
    usize batch = 1;
    for (;;) { // calibrate: one batch must last >= 1 ms
        const auto t0 = Clock::now();
        for (usize i = 0; i < batch; ++i) {
            fn();
        }
        if (secondsSince(t0) >= 1e-3 || batch >= (usize{1} << 30)) {
            break;
        }
        batch *= 2;
    }
    usize calls = 0;
    const auto start = Clock::now();
    double elapsed = 0.0;
    do {
        for (usize i = 0; i < batch; ++i) {
            fn();
        }
        calls += batch;
        elapsed = secondsSince(start);
    } while (elapsed < minSeconds);
    return elapsed * 1e9 / (static_cast<double>(calls) * opsPerCall);
}

void header(const char* title) { std::printf("\n== %s\n", title); }

void measureXxh64() {
    header("XXH64 / FNV-1a throughput");
    std::vector<unsigned char> data(16u * 1024u * 1024u);
    u64 x = 0x9E3779B97F4A7C15ull;
    for (unsigned char& b : data) {
        x = hashMix64(x);
        b = static_cast<unsigned char>(x);
    }
    for (const usize size : {usize{16}, usize{64}, usize{1024}, usize{64 * 1024}, data.size()}) {
        const double ns = nsPerOp([&] { sink(xxh64(data.data(), size)); }, 1.0);
        const double gbps = static_cast<double>(size) / ns; // bytes/ns == GB/s
        std::printf("  xxh64     %9zu B : %8.2f GB/s  (%9.1f ns/hash)\n", size, gbps, ns);
    }
    {
        const usize size = 64 * 1024;
        const double ns = nsPerOp([&] { sink(fnv1a64(data.data(), size)); }, 1.0);
        std::printf("  fnv1a64   %9zu B : %8.2f GB/s\n", size, static_cast<double>(size) / ns);
    }
    {
        Xxh64Stream stream;
        const double ns = nsPerOp(
            [&] {
                stream.reset();
                for (usize off = 0; off < 1024 * 1024; off += 4096) {
                    stream.update(data.data() + off, 4096);
                }
                sink(stream.digest());
            },
            1.0);
        std::printf("  xxh64 stream 1 MiB in 4 KiB chunks : %6.2f GB/s\n", (1024.0 * 1024.0) / ns);
    }
}

void measureNames() {
    header("Name (interned strings)");
    constexpr usize kCount = 10000;
    std::vector<std::string> strings;
    strings.reserve(kCount);
    for (usize i = 0; i < kCount; ++i) {
        strings.push_back("Bench.Skeleton.Bone_" + std::to_string(i));
    }
    // First interning (insert path).
    const auto start = Clock::now();
    std::vector<Name> names;
    names.reserve(kCount);
    for (const std::string& s : strings) {
        names.emplace_back(s);
    }
    const double insertNs = secondsSince(start) * 1e9 / kCount;
    std::printf("  intern new string        : %8.1f ns/op\n", insertNs);

    usize i = 0;
    const double lookupNs = nsPerOp(
        [&] {
            for (usize k = 0; k < 1000; ++k) {
                sink(Name(strings[i]).id());
                i = (i + 7) % kCount;
            }
        },
        1000.0);
    std::printf("  Name(existing string)    : %8.1f ns/op\n", lookupNs);

    const double findNs = nsPerOp(
        [&] {
            for (usize k = 0; k < 1000; ++k) {
                sink(Name::find(strings[i]).id());
                i = (i + 13) % kCount;
            }
        },
        1000.0);
    std::printf("  Name::find               : %8.1f ns/op\n", findNs);

    const double ciNs = nsPerOp(
        [&] {
            for (usize k = 0; k < 1000; ++k) {
                sink(Name(strings[i], NameCase::Insensitive).id());
                i = (i + 13) % kCount;
            }
        },
        1000.0);
    std::printf("  Name(existing, case-ins.): %8.1f ns/op\n", ciNs);

    const double viewNs = nsPerOp(
        [&] {
            usize total = 0;
            for (usize k = 0; k < 1000; ++k) {
                total += names[(i + k) % kCount].view().size();
            }
            sink(total);
            i = (i + 1) % kCount;
        },
        1000.0);
    std::printf("  Name::view()             : %8.2f ns/op\n", viewNs);

    const double cmpNs = nsPerOp(
        [&] {
            usize equal = 0;
            for (usize k = 0; k + 1 < 1000; ++k) {
                equal += names[k] == names[k + 1] ? 1u : 0u;
            }
            sink(equal);
        },
        999.0);
    std::printf("  Name == Name             : %8.2f ns/op\n", cmpNs);

    std::atomic<bool> go{false};
    std::atomic<usize> totalOps{0};
    const unsigned threads = std::max(2u, std::min(8u, cpuInfo().logicalCores));
    std::vector<std::thread> pool;
    for (unsigned t = 0; t < threads; ++t) {
        pool.emplace_back([&, t] {
            while (!go.load(std::memory_order_acquire)) {
            }
            usize ops = 0;
            usize j = t * 101u;
            const auto begin = Clock::now();
            while (secondsSince(begin) < (gQuick ? 0.02 : 0.25)) {
                for (int k = 0; k < 256; ++k) {
                    sink(Name(strings[j]).id());
                    j = (j + 17) % kCount;
                    ++ops;
                }
            }
            totalOps.fetch_add(ops);
        });
    }
    const auto mtStart = Clock::now();
    go.store(true, std::memory_order_release);
    for (std::thread& th : pool) {
        th.join();
    }
    const double mtSeconds = secondsSince(mtStart);
    std::printf("  Name lookups, %u threads : %8.1f Mops/s aggregate\n", threads,
                static_cast<double>(totalOps.load()) / mtSeconds / 1e6);
    const NameTableStats stats = nameTableStats();
    std::printf("  table: %zu names, %zu string bytes, %zu bytes reserved\n", stats.nameCount, stats.stringBytes,
                stats.reservedBytes);
}

void measureSpsc() {
    header("SpscRingBuffer<u64> (1 producer -> 1 consumer)");
    const u64 count = gQuick ? 2'000'000ull : 50'000'000ull;
    for (const usize capacity : {usize{256}, usize{4096}}) {
        SpscRingBuffer<u64> q(capacity);
        std::atomic<bool> start{false};
        u64 checksum = 0;
        std::thread consumer([&] {
            while (!start.load(std::memory_order_acquire)) {
            }
            u64 v = 0;
            for (u64 n = 0; n < count;) {
                if (q.tryPop(v)) {
                    checksum += v;
                    ++n;
                }
            }
        });
        const auto t0 = Clock::now();
        start.store(true, std::memory_order_release);
        for (u64 i = 0; i < count;) {
            if (q.tryPush(i)) {
                ++i;
            }
        }
        consumer.join();
        const double seconds = secondsSince(t0);
        std::printf("  capacity %5zu : %8.1f Mops/s  (%.2f ns/item, checksum %s)\n", capacity,
                    static_cast<double>(count) / seconds / 1e6, seconds * 1e9 / static_cast<double>(count),
                    checksum == count * (count - 1) / 2 ? "ok" : "BAD");
    }
}

void measureContainers() {
    header("SmallVector vs std::vector (push_back of 16 ints, fresh container each time)");
    const double small = nsPerOp(
        [] {
            SmallVector<int, 16> v;
            for (int k = 0; k < 16; ++k) {
                v.push_back(k);
            }
            sink(v.back());
        },
        1.0);
    const double stdv = nsPerOp(
        [] {
            std::vector<int> v;
            for (int k = 0; k < 16; ++k) {
                v.push_back(k);
            }
            sink(v.back());
        },
        1.0);
    std::printf("  SmallVector<int,16> : %7.1f ns   std::vector<int> : %7.1f ns   (x%.1f)\n", small, stdv, stdv / small);

    const double bits = nsPerOp(
        [] {
            FixedBitset<4096> b;
            for (usize k = 0; k < 4096; k += 37) {
                b.set(k);
            }
            usize sum = 0;
            for (const usize k : b.setBits()) {
                sum += k;
            }
            sink(sum);
        },
        1.0);
    std::printf("  FixedBitset<4096>: set 111 bits + iterate : %7.1f ns\n", bits);
}

void measureUuid() {
    header("Uuid");
    const double v4 = nsPerOp([] { sink(Uuid::generateV4()); }, 1.0);
    const double v5 = nsPerOp([] { sink(Uuid::generateV5(Uuid::kNamespaceUrl, "cy://asset/rock_01")); }, 1.0);
    const Uuid u = Uuid::generateV4();
    const double fmt = nsPerOp([&] { sink(u.toChars()); }, 1.0);
    const std::string text = u.toString();
    const double parse = nsPerOp([&] { sink(Uuid::tryParse(text)); }, 1.0);
    std::printf("  generateV4 : %7.1f ns   generateV5 : %7.1f ns   format : %5.1f ns   parse : %5.1f ns\n", v4, v5, fmt,
                parse);
}

} // namespace

int main(int argc, char** argv) {
    gQuick = argc > 1 && std::strcmp(argv[1], "--quick") == 0;
    const CpuInfo& cpu = cpuInfo();
    std::printf("CySokl %s measurements%s\n", versionString(), gQuick ? " (quick)" : "");
    std::printf("CPU: %s (%s) | %u logical / %u physical | best backend %s | %s %s %s build\n", cpu.brand, cpu.vendor,
                cpu.logicalCores, cpu.physicalCores, toString(cpu.bestBackend), CYSOKL_OS_NAME, CYSOKL_COMPILER_NAME,
                CYSOKL_DEBUG ? "DEBUG" : "optimised");
    measureXxh64();
    measureNames();
    measureSpsc();
    measureContainers();
    measureUuid();
    return 0;
}
