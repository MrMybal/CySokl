# Name, Uuid and hashing

## Name (`hash/Name.h`)

Interned strings in the spirit of Unreal's `FName`: every distinct string is stored once, for
the whole process, and a `Name` is its 32-bit id.

```cpp
cysokl::Name bone("Skeleton.Spine_03");    // interns (or finds) the string
bool same = bone == otherBone;            // one integer comparison
std::string_view text = bone.view();      // valid until process exit, from any thread
cysokl::Name cvar("R.SHADOW.QUALITY", cysokl::NameCase::Insensitive); // canonical spelling
```

| Property | Value |
|---|---|
| `sizeof(Name)` | 4 bytes, trivially copyable, zero = None (`""`) |
| Comparison / hash | id only (O(1)); `std::hash<Name>` provided |
| Ordering | `operator<` by id (registration order); `Name::compareLexical` for alphabetical |
| Storage | append-only 64 KiB pages (large strings: dedicated blocks), never moved or freed |
| Capacity | 16 777 215 distinct strings per process |
| Thread safety | all operations; lookups of existing strings are **lock-free** |
| Case-insensitive | ASCII folding; the first spelling registered is the canonical one |

Internals: id → entry is a two-level array of atomic pointers (4096 × 4096). string → id goes
through 32 exact-spelling and 32 case-folded shards; each shard is an open-addressing table of
atomic `(tag << 32) | id` slots, so readers never lock. A new string takes its shard's mutex, is
published in the id table, then in the folded index (under the folded shard mutex), then in the
exact index. Lock order is always exact → folded.

Rules:

- `Name::fromId(n.id())` is only valid inside the process that produced the id. Never persist ids
  or `Name::hash()`: persist the string (or a hash of the string).
- Embedded NUL bytes are allowed (`view()` is exact; `c_str()` stops at the first NUL).
- `Name::find(text)` never inserts.
- `nameTableStats()` reports names, string bytes and reserved bytes.

Measured on Ryzen 9 7900X / Windows / MSVC Release (`cysokl_measurements`):
`Name == Name` 0.4 ns, `view()` 6 ns, lookup of an existing string ~45 ns (cold-ish cache,
10 000 names), insertion ~140 ns, **~150 M lookups/s aggregate on 8 threads**.

## Uuid (`types/Uuid.h`)

16 bytes, RFC 9562 / 4122 layout (big-endian byte order), `constexpr` parsing and formatting.

```cpp
cysokl::Uuid a = cysokl::Uuid::generateV4();                                   // OS CSPRNG
cysokl::Uuid b = cysokl::Uuid::generateV5(cysokl::Uuid::kNamespaceUrl, "cy://mesh/rock_01");
constexpr cysokl::Uuid c = cysokl::Uuid::fromString("6ba7b810-9dad-11d1-80b4-00c04fd430c8");
cysokl::Result<cysokl::Uuid> d = cysokl::Uuid::parse(userText);             // InvalidArgument on error
std::string s = a.toString();                 // lowercase canonical form
cysokl::UuidString buf = a.toChars();         // no allocation
```

- v4: 122 random bits from the OS CSPRNG (`rand_s` → RtlGenRandom on Windows, `getrandom` with
  `/dev/urandom` fallback on Linux, `arc4random_buf` on Apple / Android / BSD).
- v5: SHA-1(namespace ‖ name), identical on every machine — ideal for asset IDs derived from paths.
  Verified against Python's `uuid.uuid5`.
- Accepted text forms: canonical, `{braced}`, `urn:uuid:` prefix, 32 hex digits without dashes,
  any case.
- `version()`, `isRfcVariant()`, `isNil()`, `high()/low()`, `<=>` (textual order), `hash()`.

## Hashing (`hash/Hash.h`)

| Function | Notes |
|---|---|
| `xxh64(data, size, seed = 0)` | bit-exact XXH64; ~21 GB/s on large inputs (Zen 4, scalar baseline build) |
| `xxh64(std::string_view, seed = 0)` | `constexpr`: compile-time when constant-evaluated |
| `"text"_xxh64` | compile-time XXH64 |
| `Xxh64Stream` | `update()` / `digest()` (non-destructive), equals the one-shot hash |
| `fnv1a32/64(std::string_view)` | `constexpr`, `"text"_hash32/_hash64` for `switch` on strings |
| `fnv1a32/64(data, size)` | byte overloads |
| `hashMix64`, `hashMix32` | bijective finalisers (full avalanche) |
| `hashCombine(seed, value)` | order-dependent combination |

`xxh64("literal", 4)` / `fnv1a64("literal", 4)` do **not** compile (deleted overloads that
prevent the classic "literal + seed silently becomes pointer + size" bug): pass a
`std::string_view` to hash a literal with a seed. The same guard applies to `char` arrays: hash
them with `xxh64(static_cast<const void*>(buf), n)` or `xxh64(std::string_view(buf, n))`. Validation uses the reference implementation's
own sanity vectors (lengths 0, 1, 4, 14, 222 with seeds 0 and 2654435761) plus a cross-check
against an independent implementation for every code path, streaming splits and unaligned inputs.

Hash values are stable across platforms and versions and may be persisted.

## Hashing keys (`hash/Hasher.h`)

`hashOf(value)` is the default hash of `HashMap` / `HashSet` (through `cysokl::Hasher`). It picks,
in this order:

| Key type | Hash |
|---|---|
| has a `hash()` member (`Name`, `Uuid`, `GenHandle`, `TypeId`, `IntrusivePtr`, your types) | `value.hash()` |
| convertible to `std::string_view` (`std::string`, `FixedString`, `const char*`, literals) | XXH64 of the characters: every spelling of the same text hashes alike |
| integers, enums, `bool`, pointers | the value itself (the containers mix it with `hashMix64`) |
| `f32`, `f64` | the bit pattern, with `+0.0` and `-0.0` hashing alike |
| anything else enabling `std::hash<T>` | `std::hash<T>` |

`hashOfAll(a, b, c)` hashes a composite key (order-dependent). A hash derived from `Name::hash()`
or from a pointer is process-local: never persist it.

## Type identity (`types/TypeId.h`)

`typeId<T>()` is the XXH64 of `typeName<T>()`, computed at compile time, without RTTI and without
any static object, so every module of a process agrees on it. The default name is the compiler's
spelling (per-compiler); `CY_STABLE_TYPE_NAME(Type, "Stable.Name")` pins it and makes the id
portable and persistable. Details in [FoundationUtilities.md](FoundationUtilities.md).
