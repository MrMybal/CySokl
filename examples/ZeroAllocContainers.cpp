// CySokl example - ZeroAllocContainers.cpp
// Routes every CySokl allocation through counting hooks (what Cyngine Core's memory tracker
// does) and shows which containers allocate: inline storage means zero heap traffic.
//
// Copyright (c) 2026 MrMybal CyberAlien - MIT License
#include <cysokl/containers/Bitset.h>
#include <cysokl/containers/FixedVector.h>
#include <cysokl/containers/RingBuffer.h>
#include <cysokl/containers/SmallVector.h>
#include <cysokl/memory/AlignedAlloc.h>
#include <cysokl/memory/ScopeGuard.h>
#include <cysokl/types/BitFlags.h>
#include <cysokl/types/Delegate.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <thread>

using namespace cysokl;

namespace {
std::atomic<usize> gAllocations{0};
std::atomic<usize> gBytes{0};

/// Portable aligned allocation on top of malloc: the original pointer is stored just before the
/// aligned block, so the free hook needs neither the size nor the alignment.
void* trackedAlloc(usize size, usize alignment, void*) {
    gAllocations.fetch_add(1, std::memory_order_relaxed);
    gBytes.fetch_add(size, std::memory_order_relaxed);
    void* raw = std::malloc(size + alignment + sizeof(void*));
    if (raw == nullptr) {
        return nullptr;
    }
    void** aligned = reinterpret_cast<void**>(alignPtrUp(static_cast<unsigned char*>(raw) + sizeof(void*), alignment));
    aligned[-1] = raw;
    return aligned;
}
void trackedFree(void* p, void*) { std::free(static_cast<void**>(p)[-1]); }

void report(const char* what, usize before) {
    std::printf("  %-52s : %zu heap allocation(s)\n", what, gAllocations.load() - before);
}

struct Particle {
    float x, y, z;
    float life;
};
} // namespace

int main() {
    // Must happen before the first CySokl allocation.
    AllocatorHooks hooks;
    hooks.allocate = &trackedAlloc;
    hooks.deallocate = &trackedFree;
    if (!setAllocatorHooks(&hooks)) {
        std::printf("allocator hooks refused (CySokl already allocated)\n");
        return 1;
    }
    std::printf("Allocations seen by the CySokl hook:\n");

    usize mark = gAllocations.load();
    {
        SmallVector<Particle, 32> particles;
        for (int i = 0; i < 32; ++i) {
            particles.push_back({0.0f, 0.0f, static_cast<float>(i), 1.0f});
        }
        report("SmallVector<Particle, 32> with 32 elements", mark);
        mark = gAllocations.load();
        particles.push_back({});
        report("... 33rd element (spills to the heap once)", mark);
    }

    mark = gAllocations.load();
    {
        FixedVector<int, 64> ids;
        for (int i = 0; i < 64; ++i) {
            ids.push_back(i);
        }
        const bool accepted = ids.tryPushBack(64); // full: refused, never overflows
        report(accepted ? "FixedVector<int, 64> (unexpectedly accepted #65)" : "FixedVector<int, 64> filled, #65 refused",
               mark);
    }

    mark = gAllocations.load();
    {
        FixedBitset<1024> occupancy;
        occupancy.set(3).set(700);
        DynamicBitset small(128); // <= 128 bits stay inline
        small.set(127);
        report("FixedBitset<1024> + DynamicBitset(128)", mark);
    }

    mark = gAllocations.load();
    {
        int counter = 0;
        SmallFunction<void()> onFrame = [&counter] { ++counter; };
        for (int i = 0; i < 1000; ++i) {
            onFrame();
        }
        FunctionRef<void()> view = onFrame;
        view();
        report("SmallFunction + FunctionRef, 1001 calls", mark);
    }

    mark = gAllocations.load();
    {
        RingBuffer<int> history(256); // one allocation up front
        for (int frame = 0; frame < 10000; ++frame) {
            history.pushBackOverwrite(frame);
        }
        report("RingBuffer<int>(256) with 10000 overwriting pushes", mark);
    }

    mark = gAllocations.load();
    {
        SpscRingBuffer<u64> queue(1024); // one allocation at construction
        std::thread consumer([&queue] {
            u64 received = 0;
            u64 value = 0;
            while (received < 100000) {
                if (queue.tryPop(value)) {
                    ++received;
                }
            }
        });
        for (u64 i = 0; i < 100000;) {
            if (queue.tryPush(i)) {
                ++i;
            }
        }
        consumer.join();
        report("SpscRingBuffer<u64>(1024), 100000 items across threads", mark);
    }

    std::printf("Total: %zu allocations, %zu bytes through the hook\n", gAllocations.load(), gBytes.load());
    return 0;
}
