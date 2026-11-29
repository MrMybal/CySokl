// CySokl - NoExceptionsSmoke.cpp
// Compiled with exceptions DISABLED (-fno-exceptions / _HAS_EXCEPTIONS=0): proves that the whole
// public API is usable in exception-free builds (consoles, Android, -fno-exceptions engines).
//
// Copyright (c) 2026 MrMybal CyberAlien - MIT License
#include "cysokl/CySokl.h"

#include <cstdio>

#if CYSOKL_HAS_EXCEPTIONS
#error "NoExceptionsSmoke.cpp must be compiled with exceptions disabled"
#endif

using namespace cysokl;

namespace {
Result<int> half(int v) {
    if (v % 2 != 0) {
        return Status(ErrorCode::InvalidArgument, "odd");
    }
    return v / 2;
}
Result<int> quarter(int v) {
    CY_TRY_ASSIGN(const int h, half(v));
    return half(h);
}
int failures = 0;
void expect(bool ok, const char* what) {
    if (!ok) {
        std::fprintf(stderr, "[FAIL] %s\n", what);
        ++failures;
    }
}
} // namespace

int main() {
    expect(quarter(12).value() == 3, "CY_TRY_ASSIGN chain");
    expect(quarter(6).code() == ErrorCode::InvalidArgument, "error propagation");

    SmallVector<Name, 2> names;
    for (int i = 0; i < 10; ++i) {
        names.emplace_back(Uuid::generateV4().toString());
    }
    expect(names.size() == 10 && !names.isInline(), "SmallVector growth");

    FixedVector<int, 3> fixed;
    expect(fixed.tryPushBack(1) && fixed.tryPushBack(2) && fixed.tryPushBack(3) && !fixed.tryPushBack(4),
           "FixedVector try API");

    RingBuffer<SmallFunction<int()>> jobs(2);
    for (int i = 0; i < 5; ++i) {
        jobs.emplaceBack([i] { return i * i; });
    }
    int sum = 0;
    while (!jobs.empty()) {
        sum += jobs.front()();
        jobs.popFront();
    }
    expect(sum == 30, "RingBuffer of SmallFunction");

    SpscRingBuffer<u64> queue(4);
    expect(queue.tryPush(7u) && queue.sizeApprox() == 1, "SpscRingBuffer");

    DynamicBitset bits(200);
    bits.set(150);
    expect(bits.findFirstSet() == 150, "DynamicBitset");

    expect(xxh64(std::string_view("abc")) == 0x44BC2CF5AD770999ull, "XXH64");

    // Jalon 4 types.
    Vector<Name> heapNames;
    for (int i = 0; i < 40; ++i) {
        heapNames.emplace_back(FixedString<31>::format("smoke.%d", i).view());
    }
    expect(heapNames.size() == 40 && heapNames[39].view() == "smoke.39", "Vector + FixedString");

    HashMap<Name, SmallFunction<int()>> actions;
    for (int i = 0; i < 100; ++i) {
        actions.insert(heapNames[static_cast<usize>(i % 40)], [i] { return i; });
    }
    expect(actions.size() == 40 && actions.at(heapNames[7])() == 7 && actions.erase(heapNames[7]), "HashMap");
    HashSet<u64> ids = {1, 2, 3};
    expect(ids.contains(2) && !ids.insert(3) && ids.insert(4), "HashSet");

    using SmokeHandle = GenHandle<struct SmokeTag>;
    SlotMap<SmokeHandle, FixedString<15>> slots;
    const SmokeHandle first = slots.emplace("first");
    const SmokeHandle second = slots.emplace("second");
    expect(slots.erase(first) && slots.find(first) == nullptr && slots[second] == "second", "SlotMap");
    HandlePool<SmokeHandle, AllocatorRef> pool(64, defaultAllocator());
    expect(pool.allocate().isValid(), "HandlePool on an Allocator");

    struct Counted : RefCounted<Counted> {
        int value = 5;
    };
    const IntrusivePtr<Counted> owner = makeRef<Counted>();
    const IntrusivePtr<Counted> sharer = owner;
    expect(owner->refCount() == 2 && sharer->value == 5, "IntrusivePtr");

    SpinLock lock;
    {
        LockGuard guard(lock);
        expect(lock.isLocked(), "SpinLock");
    }
    Pcg32 rng(42, 54);
    expect(rng.nextU32() == 0xA15C02B7u, "Pcg32");
    usize bytes = 0;
    expect(!mulOverflow(1000, 24, bytes) && narrowCast<u16>(bytes) == 24000, "checked numerics");
    expect(typeId<Name>() != typeId<Uuid>() && typeId<const Name&>() == typeId<Name>(), "TypeId");
    char16_t wide[8] = {};
    expect(utf8ToUtf16("h\xC3\xA9", wide, 8).written == 2 && wide[1] == 0xE9, "UTF-8 -> UTF-16");
    std::printf("[no_exceptions_smoke] %s\n", failures == 0 ? "ok" : "FAILED");
    return failures == 0 ? 0 : 1;
}
