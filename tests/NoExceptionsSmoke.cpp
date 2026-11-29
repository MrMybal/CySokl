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
    std::printf("[no_exceptions_smoke] %s\n", failures == 0 ? "ok" : "FAILED");
    return failures == 0 ? 0 : 1;
}
