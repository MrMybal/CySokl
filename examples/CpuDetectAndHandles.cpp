// CySokl example - CpuDetectAndHandles.cpp
// Runtime SIMD dispatch driven by cysokl::cpuInfo(), and generational handles guarding a
// resource table against stale references.
//
// Copyright (c) 2026 MrMybal CyberAlien - MIT License
#include <cysokl/platform/Cpu.h>
#include <cysokl/types/HandlePool.h>

#include <cstdio>
#include <vector>

using namespace cysokl;

// --- 1. Runtime dispatch ---------------------------------------------------------------------------
// A real library (e.g. CySkalyr) compiles each kernel in its own translation unit with the matching
// target flags (-mavx2 -mfma / /arch:AVX2 ...), and selects one at startup. Here, plain functions
// stand in for those kernels.
namespace kernels {
float sumScalar(const float* v, usize n) {
    float s = 0.0f;
    for (usize i = 0; i < n; ++i) {
        s += v[i];
    }
    return s;
}
float sumSse2(const float* v, usize n) { return sumScalar(v, n); }   // stand-in
float sumAvx2(const float* v, usize n) { return sumScalar(v, n); }   // stand-in
float sumAvx512(const float* v, usize n) { return sumScalar(v, n); } // stand-in
float sumNeon(const float* v, usize n) { return sumScalar(v, n); }   // stand-in
} // namespace kernels

using SumFn = float (*)(const float*, usize);

SumFn selectSumKernel() {
    switch (activeCpuBackend()) { // honours setMaxCpuBackend() and CYSOKL_MAX_CPU_BACKEND
    case CpuBackend::Avx512: return &kernels::sumAvx512;
    case CpuBackend::Avx2: return &kernels::sumAvx2;
    case CpuBackend::Sse42:
    case CpuBackend::Sse2: return &kernels::sumSse2;
    case CpuBackend::Neon:
    case CpuBackend::Sve: return &kernels::sumNeon;
    case CpuBackend::Scalar: break;
    }
    return &kernels::sumScalar;
}

// --- 2. Generational handles -------------------------------------------------------------------------
struct TextureTag;
using TextureHandle = GenHandle<TextureTag>; // 4 bytes: 20-bit index, 12-bit generation

struct Texture {
    int width = 0;
    int height = 0;
};

class TextureTable {
public:
    TextureHandle create(int w, int h) {
        const TextureHandle handle = pool_.allocate();
        if (!handle) {
            return handle;
        }
        if (handle.index() >= textures_.size()) {
            textures_.resize(handle.index() + 1);
        }
        textures_[handle.index()] = Texture{w, h};
        return handle;
    }
    void destroy(TextureHandle h) { pool_.release(h); }
    /// nullptr for stale / invalid handles: no use-after-free possible.
    Texture* get(TextureHandle h) { return pool_.isAlive(h) ? &textures_[h.index()] : nullptr; }

private:
    HandlePool<TextureHandle> pool_;
    std::vector<Texture> textures_;
};

int main() {
    const CpuInfo& cpu = cpuInfo();
    std::printf("CPU      : %s (%s, %s)\n", cpu.brand, cpu.vendor, toString(cpu.architecture));
    std::printf("Cores    : %u logical / %u physical, cache line %u B, L1d %u KiB, L2 %u KiB, L3 %u KiB\n",
                cpu.logicalCores, cpu.physicalCores, cpu.cacheLineSize, cpu.l1DataCacheBytes / 1024,
                cpu.l2CacheBytes / 1024, cpu.l3CacheBytes / 1024);
    std::printf("OS state : AVX %s, AVX-512 %s\n", cpu.osSupportsAvx ? "saved" : "NOT saved",
                cpu.osSupportsAvx512 ? "saved" : "NOT saved");
    std::printf("Features :");
    for (u32 bit = 0; bit < 64; ++bit) {
        const auto f = static_cast<CpuFeature>(1ull << bit);
        if (cpu.has(f)) {
            std::printf(" %s", toString(f));
        }
    }
    std::printf("\nBackend  : best=%s active=%s\n", toString(cpu.bestBackend), toString(activeCpuBackend()));

    std::vector<float> values(1000, 0.5f);
    std::printf("Sum      : %.1f via %s kernel\n", static_cast<double>(selectSumKernel()(values.data(), values.size())),
                toString(activeCpuBackend()));
    setMaxCpuBackend(CpuBackend::Scalar); // e.g. to validate the scalar fallback in tests
    std::printf("Clamped  : active=%s\n", toString(activeCpuBackend()));
    resetMaxCpuBackend();

    TextureTable table;
    const TextureHandle albedo = table.create(1024, 1024);
    std::printf("\nHandle   : index=%u generation=%u raw=0x%08X\n", albedo.index(), albedo.generation(), albedo.raw());
    table.destroy(albedo);
    const TextureHandle normal = table.create(512, 512); // reuses the slot with a new generation
    std::printf("Reused   : index=%u generation=%u\n", normal.index(), normal.generation());
    const Texture* live = table.get(normal);
    if (live == nullptr) {
        std::printf("unexpected: live handle rejected\n");
        return 1;
    }
    std::printf("Stale    : get(albedo) -> %s, get(normal) -> %dx%d\n", table.get(albedo) ? "VALID (bug!)" : "nullptr",
                live->width, live->height);
    return table.get(albedo) == nullptr ? 0 : 1;
}
