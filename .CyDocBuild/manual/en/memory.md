---
id: memory
title: Allocation and ownership
description: Select allocators, install hooks and manage deterministic lifetimes.
section: Reference
parent: containers
order: 40
revision: 1
---

## Container policies {#policies}

Heap-owning containers accept an allocator policy as their final template parameter.
`GlobalAllocator` is empty and uses the hookable global heap. `AllocatorRef` stores
one pointer to an application-defined `cysokl::Allocator`.

```cpp
class FrameArena final : public cysokl::Allocator {
public:
    void* allocate(cysokl::usize size, cysokl::usize alignment) noexcept override;
    void deallocate(void* p, cysokl::usize size,
                    cysokl::usize alignment) noexcept override;
    const char* name() const noexcept override { return "Frame"; }
};
```

Implement those methods in your application, then construct
`cysokl::Vector<int, cysokl::AllocatorRef> values(arena)` from an instance named
`arena`. Deallocation receives the original size and alignment; `reallocate` can be
overridden for in-place growth. `defaultAllocator()` wraps the global heap.

Copy construction copies the policy; copy assignment retains the destination's
policy. Moves and swaps transfer policy and buffer together. The allocator must
outlive every container holding one of its buffers, including moved containers.

## Global allocation hooks {#hooks}

Install `AllocatorHooks` with `setAllocatorHooks()` before CySokl's first allocation.
The callbacks receive size/alignment and a user pointer for allocation, and a
pointer/user pair for deallocation. The allocator owns any metadata needed by free.
After the first allocation, hooks are frozen and further changes are refused.

Creating a `Name` in a static initializer may allocate before `main`. Avoid that
pattern when the application installs its hooks in `main`. Use per-container
`AllocatorRef` when one arena should serve one container without replacing the
global heap.

## Raw aligned storage {#aligned}

`alignedAlloc(bytes, alignment)` returns `nullptr` on failure or zero size and must
be paired with `alignedFree`. `alignedNew<T>`/`alignedDelete` construct and destroy
objects with their required alignment; `makeAlignedUnique<T>` gives RAII ownership.
Never free a CySokl block with an unrelated allocator.

## Shared ownership and cleanup {#ownership}

```cpp
class Texture : public cysokl::RefCounted<Texture> {};
auto texture = cysokl::makeRef<Texture>();
cysokl::IntrusivePtr<Texture> other = texture;
```

`RefCounted<T>` uses an atomic count; `LocalRefCounted<T>` is single-threaded.
`IntrusivePtr<T>` is one pointer. The final owner destroys the object through its
deleter. A root used polymorphically needs a virtual destructor. Cycles are not
collected: use handles for non-owning relationships. An atomic reference count
does not make the object's fields thread-safe.

Use `CY_DEFER { cleanup(); };` for scope-exit actions. A named `makeScopeGuard`
can be dismissed after a successful operation. Guards execute in reverse lifetime
order; ensure captured objects still exist when cleanup runs.
