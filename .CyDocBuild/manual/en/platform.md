---
id: platform
title: Platform and CPU dispatch
description: Detect usable SIMD features and keep a portable baseline.
section: Reference
parent: overview
order: 60
revision: 1
---

## Platform macros {#macros}

`platform/Platform.h` supplies `CYSOKL_OS_*`, `CYSOKL_ARCH_*` and compiler macros.
Boolean feature macros are defined as zero or one; use `#if`, not `#ifdef`.
`CYSOKL_SIMD_*` describes code the current translation unit may emit, independently
of what the running machine supports. `Macros.h` adds visibility, inlining,
alignment, branch hints and utility macros. `Endian.h` supplies unaligned-safe
little-/big-endian loads and stores.

## Select kernels at runtime {#dispatch}

```cpp
const cysokl::CpuInfo& cpu = cysokl::cpuInfo();
const cysokl::CpuBackend backend = cysokl::activeCpuBackend();
cysokl::setMaxCpuBackend(cysokl::CpuBackend::Scalar);
cysokl::resetMaxCpuBackend();
```

`cpuInfo()` caches detection once. `activeCpuBackend()` is a cheap atomic read of
the usable tier after any clamp. `bestBackend` is the hardware/OS maximum before
the application clamp. AVX and AVX-512 require both CPU bits and OS register-state
support. ARM uses the platform's feature reporting.

| Backend | Required tier |
| --- | --- |
| `Scalar` | Baseline implementation |
| `Sse2` | SSE2 |
| `Sse42` | SSE2 through SSE4.2, POPCNT |
| `Avx2` | Sse42 plus AVX2, FMA, F16C, BMI1/2, LZCNT |
| `Avx512` | Avx2 plus AVX-512 F, CD, BW, DQ, VL |
| `Neon` | ARM AdvSIMD |
| `Sve` | Neon and SVE |

Use `requiredFeatures(backend)` for the exact mask and `cpu.has(feature)` for
individual extensions. Compile one kernel translation unit per ISA with its own
flags, then choose a function table during initialization. CySokl reports capability;
it does not compile or dispatch your maths functions for you.

The environment variable `CYSOKL_MAX_CPU_BACKEND=scalar|sse2|sse42|avx2|avx512|neon|sve`
also clamps the backend. A different ISA family's limit is ignored except for
`scalar`. Re-select the application's kernels after changing a clamp.

## Build tiers {#tiers}

Exactly one of `CYSOKL_BUILD_DEBUG`, `CYSOKL_BUILD_DEVELOPMENT` and
`CYSOKL_BUILD_SHIPPING` is one. Debug follows `CYSOKL_DEBUG`; an ordinary optimized
build is Development. Select Shipping with `-DCYSOKL_BUILD_TIER=Shipping`.
Shipping evaluates `CY_ENSURE` expressions but omits their reports. All modules
must use the same tier. `CYSOKL_BUILD_TIER_NAME` gives its readable name.

`CY_ASSUME` and `CY_UNREACHABLE` express optimizer assumptions: violating them is
undefined behavior. Use [assertions or error values](doc:diagnostics) to validate
data instead.
