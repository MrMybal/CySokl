// CySokl example - InternedNamesAndUuid.cpp
// Interned Names for engine identifiers, compile-time string hashes, stable asset UUIDs and
// explicit error handling with Result<T>.
//
// Copyright (c) 2026 MrMybal CyberAlien - MIT License
#include <cysokl/hash/Hash.h>
#include <cysokl/hash/Name.h>
#include <cysokl/types/Status.h>
#include <cysokl/types/Uuid.h>

#include <cstdio>
#include <string>
#include <unordered_map>

using namespace cysokl;

// Compile-time identifiers (FNV-1a), usable in switch statements and as stable message IDs.
constexpr u64 kMsgSpawn = "Msg.Spawn"_hash64;
constexpr u64 kMsgDespawn = "Msg.Despawn"_hash64;

const char* dispatch(std::string_view message) {
    switch (fnv1a64(message)) {
    case kMsgSpawn: return "spawn handler";
    case kMsgDespawn: return "despawn handler";
    default: return "unknown message";
    }
}

// Asset IDs: deterministic v5 UUIDs derived from the asset path (same on every machine).
const Uuid kAssetNamespace = Uuid::fromString("3e0b5c8a-6f21-4b7e-9a51-0c1d2e3f4a5b");

Result<Uuid> assetIdFromPath(std::string_view path) {
    if (path.empty() || path.front() != '/') {
        return Status(ErrorCode::InvalidArgument, "asset paths must be absolute");
    }
    return Uuid::generateV5(kAssetNamespace, path);
}

Status registerAsset(std::unordered_map<Uuid, Name>& registry, std::string_view path) {
    CY_TRY_ASSIGN(const Uuid id, assetIdFromPath(path));
    if (registry.count(id) != 0) {
        return Status(ErrorCode::AlreadyExists, "asset already registered");
    }
    registry.emplace(id, Name(path));
    return Status::success();
}

int main() {
    // --- Names ------------------------------------------------------------------------------
    const Name spine("Skeleton.Spine_03");
    const Name again(std::string("Skeleton.") + "Spine_03"); // built at run time
    std::printf("Name     : '%s' id=%u, same as rebuilt string: %s, sizeof(Name)=%zu\n", spine.c_str(), spine.id(),
                spine == again ? "yes" : "no", sizeof(Name));

    const Name cvar("r.Shadow.Quality");
    const Name typed("R.SHADOW.QUALITY", NameCase::Insensitive); // console input, any case
    std::printf("CVar     : typed '%s' resolves to '%s' (equalsIgnoreCase=%s)\n", "R.SHADOW.QUALITY", typed.c_str(),
                typed.equalsIgnoreCase(cvar) ? "yes" : "no");
    std::printf("Lookup   : find(\"Never.Seen\") -> %s\n", Name::find("Never.Seen").isNone() ? "None" : "found");

    // --- Hashes -----------------------------------------------------------------------------
    std::printf("Dispatch : Msg.Spawn -> %s, Msg.Fly -> %s\n", dispatch("Msg.Spawn"), dispatch("Msg.Fly"));
    std::printf("XXH64    : xxh64(\"abc\") = 0x%016llX (constexpr: 0x%016llX)\n",
                static_cast<unsigned long long>(xxh64(std::string("abc"))),
                static_cast<unsigned long long>("abc"_xxh64));

    // --- UUIDs + Result ---------------------------------------------------------------------
    std::printf("UUID v4  : %s\n", Uuid::generateV4().toString().c_str());
    std::unordered_map<Uuid, Name> registry;
    for (const char* path : {"/Game/Meshes/Rock_01", "/Game/Meshes/Rock_01", "Meshes/Relative"}) {
        const Status s = registerAsset(registry, path);
        const Result<Uuid> id = assetIdFromPath(path);
        std::printf("Asset    : %-22s -> %s  [%s%s%s]\n", path, id ? id->toString().c_str() : "(no id)",
                    toString(s.code()), s.ok() ? "" : ": ", s.ok() ? "" : s.message());
    }
    std::printf("Registry : %zu asset(s)\n", registry.size());
    return 0;
}
