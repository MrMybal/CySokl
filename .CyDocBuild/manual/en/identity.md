---
id: identity
title: Names, UUIDs, hashes and handles
description: Choose persistent identifiers and process-local lookup keys.
section: Reference
parent: overview
order: 50
revision: 1
---

## Interned names {#name}

```cpp
cysokl::Name name("Skeleton.Spine");
std::string_view text = name.view();
auto setting = cysokl::Name("R.SHADOW.QUALITY", cysokl::NameCase::Insensitive);
```

`Name` is a trivially copyable four-byte ID. Equal IDs compare in constant time.
The process stores each string once; views remain valid until the owning CySokl
library is unloaded. Lookup of an existing string is lock-free; insertion is
synchronized. Case folding is ASCII-only, and the first registered spelling is
canonical. `Name::find` does not insert. Interned storage is append-only.

Persist the text, never the ID or `Name::hash()`. `Name::fromId` is valid only in the
library instance that produced it. Use [shared linkage](doc:integration#linkage)
when IDs cross plugin boundaries.

## UUIDs {#uuid}

```cpp
const auto random = cysokl::Uuid::generateV4();
const auto asset = cysokl::Uuid::generateV5(
    cysokl::Uuid::kNamespaceUrl, "/Game/Rock");
auto parsed = cysokl::Uuid::parse(asset.toString());
```

`Uuid` is 16 bytes. Version 4 uses the OS cryptographic random generator; version 5
derives a deterministic SHA-1 UUID from a namespace and name. `parse` returns a
`Result<Uuid>`; `toString` allocates a string, while `toChars` returns an inline
buffer. UUIDs support canonical, braced, URN and undashed text input.

## Hashes and type identity {#hash}

`xxh64` and `fnv1a32/64` produce portable, persistable hashes. String-view overloads
support constant evaluation. `Xxh64Stream::update` and `digest` match one-shot XXH64.
Hash a literal with a seed as `xxh64(std::string_view("Rock"), seed)`: ambiguous
literal/length overloads are deleted. These hashes are not cryptographic.

`hashOf` uses a member `hash()`, string contents, arithmetic/pointer values or
`std::hash`, depending on the type. `hashOfAll` combines ordered fields. Hashes of
pointers and interned name IDs remain process-local.

`typeId<T>()` hashes the type's compile-time name without RTTI. Default names depend
on the compiler. To persist a type ID, declare
`CY_STABLE_TYPE_NAME(game::Transform, "Game.Transform");` at global scope in a
header visible to all consumers. `TypeInfo` also exposes name, size and alignment.

## Generational handles {#handles}

Use `GenHandle<Tag>` or `GenHandle64<Tag>` to keep unrelated handle types distinct.
`HandlePool<Handle>` allocates slots for external storage; `SlotMap<Handle, T>` owns
dense values. A stale generation fails lookup. When a generation counter would
wrap, the slot is retired rather than reused. Handle values describe one owning
pool; they are not global or persistent asset IDs.
