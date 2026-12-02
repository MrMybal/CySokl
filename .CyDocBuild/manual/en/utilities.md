---
id: utilities
title: Text, numerics, random numbers and locks
description: Use small utilities with explicit capacity and determinism contracts.
section: Reference
parent: overview
order: 80
revision: 1
---

## Fixed strings and UTF conversion {#text}

`FixedString<N>` stores N bytes plus a terminator inline. It never allocates and
remains NUL-terminated. `assign`, `append` and `appendFormat` return false on
truncation, which respects UTF-8 code point boundaries. Prefer `Name` for frequently
compared identifiers and `FixedString` for bounded labels or temporary text.

```cpp
cysokl::FixedString<63> label("Draw ");
bool complete = label.appendFormat("%u meshes", 3u);
```

`Utf.h` converts UTF-8, UTF-16, UTF-32 and `wchar_t` into caller-provided buffers.
Invalid sequences become U+FFFD. Results report `written` and `required`; an output
buffer never receives half a code point. Passing `(nullptr, 0)` measures capacity.
Reserve space and write a terminator yourself when passing output to an OS string
API. Cyngine text is UTF-8; Windows `wchar_t` is UTF-16.

## Checked arithmetic {#numeric}

| API | Contract |
| --- | --- |
| `narrowCast<To>` | Checked in debug, then casts |
| `checkedCast<To>` | Fatal on a lossy conversion in every build |
| `tryCast(value, out)` | False on failure, leaving `out` unchanged |
| `saturateCast<To>` | Integer conversion clamped to the target range |
| `fitsIn<To>`, `roundTrips<To>` | Conversion predicates |
| `addOverflow`, `subOverflow`, `mulOverflow` | True on overflow; output contains the wrapped result |
| `saturatingAdd`, `saturatingSub`, `saturatingMul` | Arithmetic clamped to its range |

Use checked conversion for sizes from files and networks. Primitive aliases
`i8`…`u64`, `f32`, `f64`, `usize` and `isize` live in `cysokl::primitives`.
`BitFlags.h` provides `CY_ENABLE_BITFLAGS`, masks, population counts, rotations,
power-of-two and alignment helpers.

## Deterministic random generators {#random}

```cpp
cysokl::Pcg32 random(42);
const auto roll = random.nextBounded(6) + 1;
const auto fraction = random.nextFloat();
```

`Pcg32`, `Xoshiro256` and `SplitMix64` give repeatable sequences from the same seed.
`rangeInt` includes both endpoints; `nextFloat` uses [0, 1). Standard library
distributions may differ between implementations: use the generators' members when
reproducibility matters. Each thread needs its own generator or synchronization.
For cryptographic randomness, use `secureRandomBytes` or `Uuid::generateV4`.

## Short critical sections {#locks}

`SpinLock` and `LockGuard<L>` protect very short critical sections. The lock is
neither recursive nor fair. Avoid blocking operations and arbitrary callbacks while
holding it. `LockGuard` also accepts other types that implement `lock`/`unlock`.
