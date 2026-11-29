# Containers and memory

All containers manage element lifetimes with `std::construct_at` / `std::destroy_at`, support
non-trivial, move-only and over-aligned types, relocate trivially copyable types with `memcpy`,
and take their heap memory from an **allocator policy** (last template parameter). The default
policy, `GlobalAllocator`, routes to `cysokl::alignedAlloc` and therefore to the allocation hooks;
no CySokl container ever calls `operator new`. Out-of-memory is fatal (`CY_PANIC`); no exception
is ever required.

| Container | Storage | Heap | Thread safety | Typical use |
|---|---|---|---|---|
| `Vector<T>` | heap | always (none while empty) | none | general dynamic array |
| `SmallVector<T, N>` | N inline, then heap | only beyond N | none | short lists (bones per vertex, contacts) |
| `FixedVector<T, N>` | N inline | never | none | hard budgets (per-frame lights, MRT targets) |
| `HashMap<K, V>` / `HashSet<K>` | one flat block | on growth | none | lookups by `Name`, `Uuid`, handle, `TypeId`, string |
| `SlotMap<Handle, T>` | dense array + slot table | on growth | none | objects addressed by generational handles |
| `HandlePool<Handle>` | generation table | on growth | none | handle allocation for structure-of-arrays data |
| `RingBuffer<T>` | heap, power-of-two | on growth | none | deques, frame history (`pushBackOverwrite`) |
| `SpscRingBuffer<T>` | heap, allocated once | constructor only | 1 producer + 1 consumer | audio / IO / render command queues |
| `FixedBitset<N>` | inline words | never | none | masks, small slot maps (constexpr) |
| `DynamicBitset` | `SmallVector<u64, 2>` | > 128 bits | none | visibility sets, free lists |
| `FixedString<N>` | N + 1 bytes inline | never | none | labels, paths, formatted text (see [FoundationUtilities.md](FoundationUtilities.md)) |
| `FunctionRef<Sig>` | 2 pointers, non-owning | never | — | callback parameters |
| `SmallFunction<Sig, B>` | B bytes inline | never (too big = compile error) | — | stored callbacks, jobs |

## Allocators (`memory/Allocator.h`)

```cpp
class FrameArena final : public cysokl::Allocator {          // implemented by Cyngine Core
    void* allocate(usize size, usize alignment) noexcept override;
    void  deallocate(void* p, usize size, usize alignment) noexcept override;   // size is known
    const char* name() const noexcept override { return "Frame"; }
};

Vector<DrawCall, AllocatorRef> calls(frameArena);            // 4 pointers instead of 3
HashMap<Name, u32, Hasher, EqualTo, AllocatorRef> lookup(frameArena);
Vector<Vertex> vertices;                                     // GlobalAllocator: zero extra bytes
```

- `Allocator` is the interface every Cyngine layer shares: `allocate`, `deallocate` (which
  receives the block's size and alignment, so no per-block header is needed), an overridable
  `reallocate`, and a `name()` for memory reports. One instance per memory category gives
  per-category statistics; `defaultAllocator()` is the instance backed by `alignedAlloc`.
- A container's policy is a type satisfying `ContainerAllocator`: `GlobalAllocator` (empty,
  stateless) or `AllocatorRef` (one pointer to any `Allocator`). `allocatorNew` /
  `allocatorDelete` build single objects from either.
- **Propagation rules** (identical for every container):
  - copy construction copies the allocator; copy assignment keeps the destination's allocator;
  - move construction, move assignment and `swap` transfer the allocator together with the heap
    buffer: O(1), no element ever copied between two allocators.
- An allocator must outlive every container that uses it, including containers its buffers were
  moved into.

## Vector / SmallVector / FixedVector

- `Vector<T, A>` is `SmallVector<T, 0, A>`: same API and guarantees, no inline storage.
- Default inline capacity of `SmallVector<T>` fills a 64-byte object.
- **Strong exception guarantee on growth**: elements are moved if `T` is nothrow-movable,
  otherwise copied; a throwing copy leaves the vector untouched (tested).
- **Self-aliasing is safe**: `v.push_back(v[0])` at full capacity constructs the new element
  before the old buffer is released; `insert(pos, v[i])` copies first.
- `at()` is bounds-checked in every build; `operator[]` in debug (`CY_ASSERT`).
- `shrink_to_fit()` moves back into the inline buffer when `size() <= N` (an empty `Vector` owns
  no block at all).
- Move construction steals the heap buffer; inline contents are moved element by element.
- `FixedVector` never overflows: `push_back` / `insert` / `resize` past `N` is a `CY_PANIC` in
  every build; `tryPushBack` / `tryEmplaceBack` report fullness instead.
- `eraseUnordered(i)` is O(1) (swap with last).

## HashMap / HashSet (`containers/HashMap.h`)

```cpp
HashMap<Name, MaterialHandle> materials;
materials.insert(Name("Rock"), rock);                 // keeps an existing value
materials.insertOrAssign(Name("Rock"), wetRock);      // overwrites
if (MaterialHandle* m = materials.find(Name("Rock"))) { ... }
MaterialHandle h = materials.valueOr(Name("Missing"), fallback);
for (auto [name, handle] : materials) { handle = remap(handle); }   // `handle` is a reference
materials.eraseIf([](const Name&, MaterialHandle& h) { return !h.isValid(); });
```

- **Layout**: one allocation holding the entries and one control byte per slot (`0` = empty,
  otherwise `0x80 | 7 hash bits`). A probe compares a byte before it touches a key.
- **Probing**: linear, load factor ≤ 3/4, power-of-two capacity (first allocation: 8 slots).
- **Erase** shifts the following entries back: no tombstone, lookups never degrade after churn.
- Every hash goes through `hashMix64`, so weak hashes (identity for integers, sequential ids)
  are safe. A table where every key collides still works, in O(n) per operation (tested).
- **Default hashing** is `cysokl::Hasher` (see [NameUuidAndHashing.md](NameUuidAndHashing.md)):
  `Name`, `Uuid`, `GenHandle`, `TypeId`, `IntrusivePtr`, strings, integers, enums, floats and
  pointers work out of the box; give your own types a `u64 hash() const` member.
- **Heterogeneous lookup** for class-type keys: `find("literal")` or `find(string_view)` on a
  `HashMap<std::string, V>` builds no `std::string`. Arithmetic keys take a `K`, so a number of
  another type converts at the call site (where the compiler can warn).
- `tryEmplace(key, args...)` constructs the value in place; a rejected insertion leaves its
  arguments untouched. Arguments may reference entries of the same map, even when the insertion
  makes the table grow.
- `at(key)` on a missing key is a `CY_PANIC` in every build; `find` returns `nullptr`.
- **Invalidation**: any insertion that grows the table and any erase invalidate pointers,
  references and iterators. `reserve(n)` guarantees no growth for `n` entries.
- Entries must be nothrow move constructible. Iteration order is unspecified.
- The predicate of `eraseIf` may run more than once for an entry that stays (an entry shifted
  across the end of the table is seen again): keep it free of side effects.

## SlotMap (`containers/SlotMap.h`)

```cpp
using MeshHandle = GenHandle<struct MeshTag>;
SlotMap<MeshHandle, Mesh> meshes;
MeshHandle h = meshes.emplace(args...);
if (Mesh* mesh = meshes.find(h)) { ... }     // nullptr once erased, even if the slot was reused
for (Mesh& mesh : meshes) { ... }            // dense, contiguous
meshes.erase(h);
```

- `emplace` / `erase` / `find` are O(1). Values live contiguously in a dense array; erasing moves
  the last value into the freed position, so iteration never meets a hole.
- A handle stays valid until its value is erased. Stale handles are detected by the generation
  check; a slot whose generation is exhausted is **retired** rather than wrapped, so a stale
  handle can never become valid again (`retiredCount()`).
- `emplace` returns an invalid handle when the handle type has no index left.
- Keep handles, not pointers: `emplace` (growth) and `erase` (the last value moves) invalidate
  references. `handleAt(denseIndex)` / `handleOf(value)` go back from a value to its handle.
- `HandlePool` is the same allocator without the values, for parallel arrays sharing one handle
  space.

## RingBuffer

- Logical indexing (`[0]` = oldest), random-access iterators, `pushFront/Back`,
  `popFront/Back`, `tryPopFront`.
- Grows by doubling while keeping the logical order of a wrapped buffer.
- `pushBackOverwrite(v)` never grows: when full it drops the oldest element (bounded history).

## SpscRingBuffer

```text
| ProducerLine (64 B)        | ConsumerLine (64 B)        | read-only line (64 B)   |
| tail (atomic), cachedHead  | head (atomic), cachedTail  | slots, mask, capacity   |
```

- Indices are monotonically increasing `usize`; capacity is a power of two.
- Each side keeps a cached copy of the other side's index, so the common path performs one
  relaxed load, one store-release and touches no line written by the other thread.
- Producer API: `tryPush`, `tryEmplace`. Consumer API: `tryPop(out)`, or zero-copy `front()` +
  `popFront()`. `sizeApprox()` / `emptyApprox()` from any thread.
- Remaining elements are destroyed by the destructor.
- Verified by a 1 M-item ordered stress test, a non-trivial-type stress test and ThreadSanitizer.

## Bitsets

`set/reset/flip/test`, `setAll/resetAll/flipAll`, `count/any/none/all`,
`findFirstSet/findNextSet/findFirstClear/findNextClear`, bitwise operators, and
`for (usize i : bits.setBits())` which visits only set bits using `countTrailingZeros`.
Bits beyond `size()` are always kept clear. `BasicDynamicBitset<A>` selects the allocator policy
(`DynamicBitset` is `BasicDynamicBitset<GlobalAllocator>`).

## Intrusive reference counting (`memory/RefCounted.h`)

```cpp
class Texture : public RefCounted<Texture> { ... };
IntrusivePtr<Texture> a = makeRef<Texture>(desc);   // one allocation, count = 1
IntrusivePtr<Texture> b = a;                         // count = 2; destroyed with the last owner
```

- `RefCounted<T>` (atomic) or `LocalRefCounted<T>` (single thread) add a 4-byte count;
  `IntrusivePtr<T>` is one pointer and works with any type providing `cyAddRef` / `cyRelease`.
- The deleter is a template parameter: the default pairs with `makeRef` (`alignedNew`, hence the
  hooks); pooled objects pass their own.
- For a hierarchy, derive the root from `RefCounted<Root>` and give it a virtual destructor.
- Ownership is deterministic (no garbage collector, cycles are never collected). Use
  generational handles for non-owning links.

## Raw memory (`memory/AlignedAlloc.h`)

```cpp
void* p = cysokl::alignedAlloc(bytes, 64);   // nullptr on failure or size 0, never throws
cysokl::alignedFree(p);
Wide* w = cysokl::alignedNew<Wide>(args...); // honours alignof(Wide)
cysokl::alignedDelete(w);
auto u = cysokl::makeAlignedUnique<Wide>(args...);
```

Allocation hooks — install them **before CySokl allocates anything** (first lines of `main`, or
the engine's memory-system initialisation). Once memory was handed out, `setAllocatorHooks`
refuses the change (frees would reach the wrong allocator):

```cpp
cysokl::AllocatorHooks hooks;
hooks.allocate = [](cysokl::usize size, cysokl::usize align, void* user) -> void* {
    return static_cast<EngineHeap*>(user)->allocate(size, align, "CySokl");
};
hooks.deallocate = [](void* p, void* user) { static_cast<EngineHeap*>(user)->free(p); };
hooks.user = &engineHeap;
CY_VERIFY(cysokl::setAllocatorHooks(&hooks));
```

The hooks redirect the *global* heap (what `GlobalAllocator` and `defaultAllocator()` use). The
`Allocator` interface above is the finer tool: it lets one container draw from one specific
arena or pool.

`examples/ZeroAllocContainers.cpp` counts every allocation made through the hooks.
