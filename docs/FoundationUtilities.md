# Foundation utilities

Small building blocks added in Jalon 4 (type identity, text, checked numerics, random numbers,
locking and build tiers), and the system layer requested by Cyngine (growable strings, parsing,
paths and files, threads, clocks). Containers, allocators and reference counting are described
in [ContainersAndMemory.md](ContainersAndMemory.md).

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

## Growable strings (`text/String.h`)

```cpp
String name("Player");
name.appendFormat(" #%u", index);
BasicString<AllocatorRef> label(frameArena);     // the same string on any Allocator
HashMap<String, Entity> byName;                  // string_view lookups work
```

- `String` is `BasicString<GlobalAllocator>`, 32 bytes. Up to 15 bytes of text live in the
  object; longer text goes to the allocator. Always NUL-terminated; `size()` counts bytes.
- Same vocabulary as `FixedString` (`assign`, `append`, `appendFormat`, `appendCodePoint`,
  `startsWith`, `endsWith`, `find`, `contains`, `truncate`, `popBack`, `setLength`), plus
  `reserve`, `resize`, `shrinkToFit`, `insert`, `erase`, `substr`, `swap`, `format`.
- Allocator rules of the containers: copy construction copies the allocator, copy assignment
  keeps the destination's, move and swap transfer it. Out of memory is fatal (`CY_PANIC`).
- A string may be passed to its own `assign`, `append` or `insert`.
- No `operator+` (it invites temporaries: use `append` or `format`), no UTF-8 validation.

## Parsing text (`text/Parse.h`)

```cpp
const Result<i64> frames = parseInteger("1000");
const Result<f64> scale  = parseNumber(" 0.5 ");     // blanks around the value are ignored
const Result<bool> on    = parseBool("On");          // true/false, yes/no, on/off, 1/0
if (equalsIgnoreCase(key, "TickRate")) { ... }
```

- `parseInteger` (sign, decimal or `0x`), `parseUnsigned`, `parseNumber`, `parseBool`. The whole
  text must be the value: `"12x"` is an error, not 12. `InvalidData` when the text is not a value
  of that kind, `OutOfRange` when it does not fit; `inf` and `nan` are refused. Never an
  approximate value, never the C locale.
- `parseNumber` checks the form itself, then converts with `std::from_chars` when the standard
  library has it for floating point, `strtod` otherwise: the nearest double either way.
- `trim`, `trimLeft`, `trimRight`, `equalsIgnoreCase`, `compareIgnoreCase`,
  `startsWithIgnoreCase`, `findIgnoreCase`, `toLowerAscii`, `toUpperAscii`: `constexpr`, ASCII
  only (configuration keys and command names), no locale table.

## Paths and files (`io/Path.h`, `io/FileSystem.h`)

```cpp
Path saves = fs::executablePath().parent() / "Saved";
CY_TRY(fs::createDirectories(saves));
CY_TRY(fs::writeFileAtomic(saves / "slot1.cysave", bytes));   // never a half-written file
Vector<u8> content;
CY_TRY(fs::readFile(saves / "slot1.cysave", content));
```

- `Path` is UTF-8 text with `/` separators on every platform (a `\` given on Windows becomes
  `/`), stored tidy (no trailing or doubled separator). Purely lexical: `root`, `isAbsolute`,
  `filename`, `stem`, `extension`, `parent`, `operator/`, `replaceExtension`, `normalized`.
  Roots: `/`; on Windows also `C:/`, `C:` (drive-relative) and `//server/share/`. Comparison is
  byte-wise, hence case-sensitive everywhere.
- `cysokl::fs`: `stat`, `exists`, `isFile`, `isDirectory`, `createDirectories`, `listDirectory`
  (sorted by name, identical on every machine), `remove`, `removeAll` (never follows a link to a
  directory), `rename` (replaces the destination in one step), `copyFile`, `readFile`,
  `readTextFile`, `writeFile`, `writeFileAtomic` (writes beside, flushes, renames),
  `executablePath`, `currentDirectory`, `temporaryDirectory`, `absolute`.
- `fs::File`: `open`, `read`, `write`, `readExact`, `writeAll`, `size`, `position`, `seek`,
  `flush`, `close`. Unbuffered: every `write` is a system call.
- Errors are `Status` / `Result` (`NotFound`, `AlreadyExists`, `PermissionDenied`,
  `InvalidArgument`, `OutOfRange`, `IoError`), never exceptions. Paths longer than 260
  characters work on Windows.
- On Windows a file just written or renamed can be held briefly by another process (antivirus,
  indexer): `remove`, `removeAll` and `rename` retry for at most about 0.13 s.
- Everything is synchronous and creates no thread. Not provided: asynchronous reads, memory-mapped
  files, directory watching, symbolic links.

## Threads and waiting (`thread/Mutex.h`, `thread/Thread.h`)

```cpp
Mutex mutex;
ConditionVariable ready;
{ LockGuard<Mutex> lock(mutex);  while (!done) ready.wait(mutex); }

Thread worker;
CY_TRY(worker.start([&] { run(); }, {.name = "Worker 1"}));
worker.join();                                   // the destructor joins too
```

- `Mutex`: not recursive, on the system primitive (an 8-byte slim lock on Windows,
  `pthread_mutex_t` elsewhere). Constant-initialised on Windows, Linux and Android: a global one
  works before `main` and during static destruction. Use `SpinLock` for a few instructions,
  `Mutex` for anything that may wait.
- `ConditionVariable`: `wait`, `waitFor` (nanoseconds), `notifyOne`, `notifyAll`. Wake-ups may be
  spurious: test the condition in a loop.
- `Thread`: `start(entry, {name, stackSize})`, `join`, `joinable`, `id`. The entry is a
  `SmallFunction<void(), 48>`: no allocation to carry it. The name shows in debuggers and crash
  dumps (Linux keeps 15 bytes).
- `thisThread::id`, `setName`, `yield`, `sleepFor`.
- No pool or scheduler here: CySokl never starts a thread of its own; `Thread` is the primitive
  a host's executor is built on.

## Clocks (`time/Clock.h`)

```cpp
const u64 start = monotonicNanoseconds();
work();
const u64 elapsed = monotonicNanoseconds() - start;
```

- `monotonicNanoseconds()` never goes back and ignores changes of the date: measure with it.
- `systemNanoseconds()` is the calendar clock (UTC, since 1970): date things with it.
- `kNanosecondsPerMicrosecond`, `kNanosecondsPerMillisecond`, `kNanosecondsPerSecond`.
- Neither is a simulation clock: game time advances by fixed steps counted in integers.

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
