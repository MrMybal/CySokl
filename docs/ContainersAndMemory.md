# Containers and memory

All containers manage element lifetimes with `std::construct_at` / `std::destroy_at`, support
non-trivial, move-only and over-aligned types, relocate trivially copyable types with `memcpy`,
and route heap memory through `cysokl::alignedAlloc` (and therefore through the allocation hooks).
Out-of-memory is fatal (`CY_PANIC`); no exception is ever required.

| Container | Storage | Heap | Thread safety | Typical use |
|---|---|---|---|---|
| `SmallVector<T, N>` | N inline, then heap | only beyond N | none | short lists (bones per vertex, contacts) |
| `FixedVector<T, N>` | N inline | never | none | hard budgets (per-frame lights, MRT targets) |
| `RingBuffer<T>` | heap, power-of-two | on growth | none | deques, frame history (`pushBackOverwrite`) |
| `SpscRingBuffer<T>` | heap, allocated once | constructor only | 1 producer + 1 consumer | audio / IO / render command queues |
| `FixedBitset<N>` | inline words | never | none | masks, small slot maps (constexpr) |
| `DynamicBitset` | `SmallVector<u64, 2>` | > 128 bits | none | visibility sets, free lists |
| `FunctionRef<Sig>` | 2 pointers, non-owning | never | — | callback parameters |
| `SmallFunction<Sig, B>` | B bytes inline | never (too big = compile error) | — | stored callbacks, jobs |

## SmallVector / FixedVector

- Default inline capacity of `SmallVector<T>` fills a 64-byte object.
- **Strong exception guarantee on growth**: elements are moved if `T` is nothrow-movable,
  otherwise copied; a throwing copy leaves the vector untouched (tested).
- **Self-aliasing is safe**: `v.push_back(v[0])` at full capacity constructs the new element
  before the old buffer is released; `insert(pos, v[i])` copies first.
- `at()` is bounds-checked in every build; `operator[]` in debug (`CY_ASSERT`).
- `shrink_to_fit()` moves back into the inline buffer when `size() <= N`.
- Move construction steals the heap buffer; inline contents are moved element by element.
- `FixedVector` never overflows: `push_back` / `insert` / `resize` past `N` is a `CY_PANIC` in
  every build; `tryPushBack` / `tryEmplaceBack` report fullness instead.
- `eraseUnordered(i)` is O(1) (swap with last).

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
Bits beyond `size()` are always kept clear.

## Memory (`memory/AlignedAlloc.h`)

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

`examples/ZeroAllocContainers.cpp` counts every allocation made through the hooks.
