# Foundation utilities

Small building blocks added in Jalon 4: type identity, text, checked numerics, random numbers,
locking and build tiers. Containers, allocators and reference counting are described in
[ContainersAndMemory.md](ContainersAndMemory.md).

## Type identity (`types/TypeId.h`)

```cpp
constexpr TypeId id = typeId<Transform>();     // 8 bytes, comparable, hashable, no RTTI
std::string_view n  = typeName<Transform>();   // "game::Transform"
TypeInfo info       = typeInfo<Transform>();   // id, name, size, alignment, trivial flags
HashMap<TypeId, ComponentPool> pools;          // TypeId is a ready-made key
```

- The id is the XXH64 of the type name, computed at compile time. It does not depend on the
  address of a static object, so the executable, Cyngine Core and every plugin agree on it.
- cv-qualifiers and references are ignored: `typeId<const T&>() == typeId<T>()`.
- **Stability.** By default the name is the compiler's spelling: identical in every module built
  with the same compiler, but not across compilers. Never persist or replicate such an id.
  `CY_STABLE_TYPE_NAME(game::Transform, "Game.Transform");` (global scope, in a header seen by
  every user of the type) pins the name: the id is then identical everywhere, can be rebuilt
  with `TypeId::fromName("Game.Transform")`, and is safe to persist.
- A 64-bit collision between two names is astronomically unlikely; a registry that needs
  certainty compares `TypeInfo::name` when ids match.

## Text (`text/FixedString.h`, `text/Utf.h`)

```cpp
FixedString<63> label("Draw ");
label.appendFormat("%u meshes", count);                       // printf-style, never allocates
auto path = FixedString<255>::format("%s/%s.cyasset", dir, name.c_str());

wchar_t wide[260];
const TranscodeResult r = utf8ToWide(path, wide, CY_ARRAY_COUNT(wide) - 1);
wide[r.written] = L'\0';                                      // r.complete() tells if it all fitted
```

- `FixedString<N>` stores up to N bytes inline, is always NUL-terminated and trivially copyable.
  Text that does not fit is **truncated on a UTF-8 code point boundary**; `assign` / `append` /
  `appendFormat` return `false` when that happened. It hashes like any string, so a
  `HashMap<FixedString<31>, V>` accepts `string_view` lookups.
- Use `FixedString` for transient text (log lines, debug names, paths) and `Name` for identifiers
  that are compared or stored a lot.
- `Utf.h` converts between UTF-8, UTF-16, UTF-32 and `wchar_t` (UTF-16 on Windows, UTF-32
  elsewhere) into caller-provided buffers. Conversions never fail: invalid input becomes U+FFFD.
  They never write half a code point and report both `written` and `required` (pass
  `(nullptr, 0)` to measure). Decoding is strict (overlong forms, surrogates, out-of-range values
  and truncated sequences are rejected). Everything is `constexpr`.
- Text inside Cyngine is UTF-8; UTF-16 only exists at OS boundaries.

## Checked numerics (`types/Numeric.h`)

| Function | Behaviour |
|---|---|
| `narrowCast<To>(v)` | `static_cast` that asserts in debug builds that the value is preserved |
| `checkedCast<To>(v)` | same check in every build (`CY_PANIC`): sizes and indices from files / network |
| `tryCast(v, out)` | returns `false` and leaves `out` untouched when the value does not fit |
| `saturateCast<To>(v)` | integer conversion clamped to the range of `To` |
| `fitsIn<To>(v)`, `roundTrips<To>(v)` | the predicates behind them (integers; any arithmetic type) |
| `addOverflow / subOverflow / mulOverflow(a, b, out)` | `true` on overflow, `out` holds the wrapped result |
| `saturatingAdd / Sub / Mul(a, b)` | clamped arithmetic |

All `constexpr`. The overflow helpers use the CPU overflow flag on GCC / Clang and a portable
implementation on MSVC; both are tested exhaustively on 8-bit operands against wide arithmetic.

## Random numbers (`types/Random.h`)

```cpp
Pcg32 rng(seed);                       // 16 bytes of state
u32 roll  = rng.nextBounded(6) + 1;    // unbiased
f32 t     = rng.nextFloat();           // [0, 1)
i32 delta = rng.rangeInt(-5, 5);       // inclusive
```

- `Pcg32` (PCG-XSH-RR 64/32) is the default; `Xoshiro256` (xoshiro256++) gives 64-bit outputs and
  `jump()` for parallel streams; `SplitMix64` expands a seed.
- **Deterministic everywhere**: the same seed yields the same integers on every compiler, OS and
  CPU, and `nextFloat` / `nextDouble` are exact conversions of those integers. Verified against
  the published reference vectors of each algorithm.
- Not cryptographic (use `secureRandomBytes` / `Uuid::generateV4`), not thread-safe (one
  generator per thread or system).
- Both satisfy `std::uniform_random_bit_generator`, but standard distributions are not
  reproducible across standard libraries: prefer the members when determinism matters.

## SpinLock (`thread/SpinLock.h`)

```cpp
SpinLock lock;
{ LockGuard guard(lock);  freeList.push_back(slot); }
```

One byte, constant-initialised, for critical sections of a few dozen instructions. The
uncontended path is one inline atomic exchange; under contention the waiter spins on a plain
load with `cpuRelax()`, then yields its time slice. Not recursive, not fair: never hold it across
a blocking call or user code. `LockGuard<L>` works with any type that has `lock()` / `unlock()`.

## Build tiers (`platform/Platform.h`)

| Macro (exactly one is 1) | Meaning |
|---|---|
| `CYSOKL_BUILD_DEBUG` | `CYSOKL_DEBUG` is 1: unoptimised, every check on |
| `CYSOKL_BUILD_DEVELOPMENT` | optimised build that keeps diagnostics; default of any `NDEBUG` build |
| `CYSOKL_BUILD_SHIPPING` | what players get: `-DCYSOKL_BUILD_TIER=Shipping` (defines `CYSOKL_BUILD_SHIPPING=1` for CySokl and every consumer) |

`CYSOKL_BUILD_TIER_NAME` is the tier as a string. In Shipping, `CY_ENSURE` still evaluates its
expression and returns its value but reports nothing (`CYSOKL_ENABLE_ENSURES`). Wrap
development-only code in `#if !CYSOKL_BUILD_SHIPPING`. Every module of a process must use the
same tier.
