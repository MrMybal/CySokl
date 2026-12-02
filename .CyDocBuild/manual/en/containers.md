---
id: containers
title: Choose and use containers
description: Storage, capacity, invalidation and concurrency contracts.
section: Reference
parent: overview
order: 30
revision: 1
---

## Select storage {#choose}

| Type | Storage and useful contract |
| --- | --- |
| `Vector<T>` | Heap-only dynamic array; alias of `SmallVector<T, 0>` |
| `SmallVector<T, N>` | N inline elements, then heap storage |
| `FixedVector<T, N>` | Fixed inline capacity; never allocates |
| `HashMap<K, V>` / `HashSet<K>` | Flat open addressing; load factor at most 3/4 |
| `SlotMap<Handle, T>` | Dense values addressed by generational handles |
| `RingBuffer<T>` | Growable deque; optional bounded overwrite history |
| `SpscRingBuffer<T>` | Fixed capacity, exactly one producer and one consumer |
| `FixedBitset<N>` / `DynamicBitset` | Inline bits / inline first 128 bits, then heap |
| `Span<T>` | Non-owning view; does not extend its owner's lifetime |

Containers destroy their elements and preserve alignment. Heap storage uses the
[allocator policy](doc:memory#policies), never a direct container call to `operator new`.
Allocation failure is fatal. Containers require external synchronization except for
the documented single-producer/single-consumer queue.

## Arrays {#arrays}

```cpp
cysokl::SmallVector<int, 4> values = {1, 2};
values.push_back(values[0]);
values.reserve(32);
values.eraseUnordered(0);

cysokl::FixedVector<int, 2> budget;
bool accepted = budget.tryPushBack(7);
```

`at()` checks bounds in every build; `operator[]` checks in debug builds.
`FixedVector` growth beyond capacity is fatal through ordinary insertion; use its
`try*` methods when fullness is expected. Dynamic growth invalidates element
pointers. `eraseUnordered` replaces the erased element with the last one.
`SmallVector::shrink_to_fit()` can return to inline storage. Growth copies elements
when needed to retain the strong exception guarantee for throwing element types.

## Hash maps and sets {#hash-map}

```cpp
cysokl::HashMap<cysokl::Name, int> counts;
counts.insert(cysokl::Name("Rock"), 1);
counts.insertOrAssign(cysokl::Name("Rock"), 2);
if (int* count = counts.find(cysokl::Name("Rock"))) ++*count;
```

`insert` retains an existing value; `insertOrAssign` replaces it. `find` returns a
pointer or `nullptr`; `at` on an absent key is fatal. `tryEmplace` constructs only
when insertion succeeds. The default `Hasher` supports names, UUIDs, handles, type
IDs, strings and arithmetic types. String-key lookups accept string views without
building a temporary string. Supply a `hash()` member for a custom key.

Growth and every erase invalidate pointers, references and iterators. Entries must
be nothrow move constructible. Iteration order is unspecified; keep `eraseIf`
predicates free of side effects because some retained entries may be visited twice.

## Handles, queues and bits {#queues}

Use `SlotMap::emplace` to obtain a handle and `find(handle)` to resolve it. Erasing
invalidates that handle and moves the final dense element; do not retain element
pointers across insertions or erasures. Exhausted generations retire their slots.

`RingBuffer::pushBackOverwrite` drops the oldest value when full without growing.
For `SpscRingBuffer`, the producer uses `tryPush`/`tryEmplace`; the consumer uses
`tryPop`, or `front()` followed by `popFront()`. Approximate size queries do not
reserve data and do not replace the producer/consumer protocol.

Bitsets provide `set/reset/flip/test`, aggregate queries, bitwise operations and
`setBits()` iteration. `BasicDynamicBitset<A>` chooses an allocator explicitly;
`DynamicBitset` uses `GlobalAllocator`.
