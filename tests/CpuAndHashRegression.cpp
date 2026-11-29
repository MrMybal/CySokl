// CySokl - CpuAndHashRegression.cpp
// Jalon 1: XXH64 against the official reference vectors, FNV-1a (constexpr), streaming/one-shot
// equivalence, concurrent CPU detection and the interned Name table under 8 concurrent threads.
//
// Copyright (c) 2026 MrMybal CyberAlien - MIT License
#include "cysokl/hash/Hash.h"
#include "cysokl/hash/Name.h"
#include "cysokl/platform/Cpu.h"

#include "TestHarness.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <random>
#include <set>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

using namespace cysokl;

namespace {

constexpr u32 kPrime32 = 2654435761u;
constexpr u64 kPrime64 = 11400714785074694797ull;

/// The buffer used by xxHash's own sanity checks (xxhsum BMK_sanityCheck).
std::vector<unsigned char> makeSanityBuffer(usize size) {
    std::vector<unsigned char> buffer(size);
    u64 gen = kPrime32;
    for (usize i = 0; i < size; ++i) {
        buffer[i] = static_cast<unsigned char>(gen >> 56);
        gen *= kPrime64;
    }
    return buffer;
}

struct Vector {
    usize length;
    u64 seed;
    u64 expected;
};

} // namespace

// ===================================================================================================
// XXH64
// ===================================================================================================
CYSOKL_TEST(Xxh64_OfficialSanityVectors) {
    const std::vector<unsigned char> buf = makeSanityBuffer(2367);
    // Values from the reference implementation's self-test (xxhsum), independently re-derived.
    const Vector vectors[] = {
        {0, 0, 0xEF46DB3751D8E999ull},   {0, kPrime32, 0xAC75FDA2929B17EFull},
        {1, 0, 0xE934A84ADB052768ull},   {1, kPrime32, 0x5014607643A9B4C3ull},
        {4, 0, 0x9136A0DCA57457EEull},   {14, 0, 0x8282DCC4994E35C8ull},
        {14, kPrime32, 0xC3BD6BF63DEB6DF0ull}, {222, 0, 0xB641AE8CB691C174ull},
        {222, kPrime32, 0x20CB8AB7AE10C14Aull},
    };
    for (const Vector& v : vectors) {
        CHECK_EQ(xxh64(buf.data(), v.length, v.seed), v.expected);
    }
    // Every code path: < 4, 4..7, 8..31, exactly 32, > 32 with tails, large.
    const Vector more[] = {
        {3, 0, 0xFF7E1959CB50794Aull},    {7, 0, 0x6C83909A9F01ED25ull},   {8, 0, 0xCDBCF538E71D1348ull},
        {31, 0, 0x299B39A290E6D783ull},   {32, 0, 0x18B216492BB44B70ull},  {33, 0, 0x55C8DC3E578F5B59ull},
        {63, 0, 0xA9EFBE0FA0F3F4E7ull},   {64, 0, 0xEF558F8ACAC2B5CDull},  {100, 0, 0x4BFE019CD91D9EA4ull},
        {1000, 0, 0x52BD1358F22E9EF7ull}, {2367, 0, 0xA82418DDEC0EA581ull}, {2367, kPrime32, 0xA36A93C18052673Aull},
    };
    for (const Vector& v : more) {
        CHECK_EQ(xxh64(buf.data(), v.length, v.seed), v.expected);
    }
}

CYSOKL_TEST(Xxh64_StringsAndConstexpr) {
    static_assert(xxh64(std::string_view("")) == 0xEF46DB3751D8E999ull);
    static_assert(xxh64(std::string_view("a")) == 0xD24EC4F1A98C6E5Bull);
    static_assert(xxh64(std::string_view("abc")) == 0x44BC2CF5AD770999ull);
    static_assert(xxh64(std::string_view("xxhash")) == 0x32DD38952C4BC720ull);
    static_assert("abc"_xxh64 == 0x44BC2CF5AD770999ull);
    static_assert(xxh64(std::string_view("abc"), 0x9E3779B1ull) == 0x1318DF30094A85FDull);
    // > 32 bytes in a constant expression.
    static_assert(xxh64(std::string_view("Nobody inspects the spammish repetition")) == 0xFBCEA83C8A378BF1ull);

    // Runtime path agrees with the constexpr path.
    const std::string text = "Nobody inspects the spammish repetition";
    CHECK_EQ(xxh64(text), 0xFBCEA83C8A378BF1ull);
    CHECK_EQ(xxh64(text.data(), text.size()), 0xFBCEA83C8A378BF1ull);
    CHECK_EQ(xxh64(std::string_view("abc")), 0x44BC2CF5AD770999ull);
    CHECK_EQ(xxh64(nullptr, 0), 0xEF46DB3751D8E999ull);

    unsigned char bytes[256];
    for (int i = 0; i < 256; ++i) {
        bytes[i] = static_cast<unsigned char>(i);
    }
    CHECK_EQ(xxh64(bytes, sizeof(bytes)), 0x1FACBE8406CD904Bull);
    CHECK_EQ(xxh64(bytes, sizeof(bytes), 0x9E3779B1ull), 0xD48195F45908996Cull);
}

CYSOKL_TEST(Xxh64_UnalignedInputs) {
    const std::vector<unsigned char> buf = makeSanityBuffer(600);
    std::vector<unsigned char> shifted(600 + 16);
    for (usize offset = 0; offset < 16; ++offset) {
        std::memcpy(shifted.data() + offset, buf.data(), 600);
        for (const usize len : {0u, 5u, 31u, 32u, 77u, 222u, 600u}) {
            CHECK_EQ(xxh64(shifted.data() + offset, len, 42), xxh64(buf.data(), len, 42));
        }
    }
}

CYSOKL_TEST(Xxh64_StreamingMatchesOneShot) {
    const std::vector<unsigned char> buf = makeSanityBuffer(2367);
    std::mt19937 rng(1234);
    for (usize len = 0; len <= 300; ++len) {
        for (const u64 seed : {u64{0}, u64{kPrime32}}) {
            Xxh64Stream stream(seed);
            usize pos = 0;
            while (pos < len) {
                const usize chunk = std::min<usize>(len - pos, static_cast<usize>(rng() % 40u));
                stream.update(buf.data() + pos, chunk);
                pos += chunk;
            }
            CHECK_EQ(stream.digest(), xxh64(buf.data(), len, seed));
        }
    }
    // Large input, digest is non-destructive and update can continue afterwards.
    Xxh64Stream stream;
    stream.update(buf.data(), 1000);
    CHECK_EQ(stream.digest(), xxh64(buf.data(), 1000));
    stream.update(buf.data() + 1000, 1367);
    CHECK_EQ(stream.digest(), 0xA82418DDEC0EA581ull);
    stream.reset(kPrime32);
    stream.update(std::string_view(reinterpret_cast<const char*>(buf.data()), 222));
    CHECK_EQ(stream.digest(), 0x20CB8AB7AE10C14Aull);
}

// ===================================================================================================
// FNV-1a & mixers
// ===================================================================================================
CYSOKL_TEST(Fnv1a_ReferenceVectorsConstexpr) {
    static_assert(fnv1a32("") == 0x811C9DC5u && fnv1a32("a") == 0xE40C292Cu && fnv1a32("foobar") == 0xBF9CF968u);
    static_assert(fnv1a64("") == 0xCBF29CE484222325ull && fnv1a64("a") == 0xAF63DC4C8601EC8Cull);
    static_assert(fnv1a64("foobar") == 0x85944171F73967E8ull);
    static_assert("CySokl"_hash64 == 0xBAB79B08A9DE3124ull && "CySokl"_hash32 == 0x5DDC2F04u);
    const std::string s = "foobar";
    CHECK_EQ(fnv1a64(s.data(), s.size()), 0x85944171F73967E8ull);
    CHECK_EQ(fnv1a32(s.data(), s.size()), 0xBF9CF968u);
    CHECK_EQ(fnv1a64(std::string_view(s)), "foobar"_hash64);

    // Typical compile-time switch on strings.
    auto classify = [](std::string_view command) {
        switch (fnv1a64(command)) {
        case "jump"_hash64: return 1;
        case "crouch"_hash64: return 2;
        default: return 0;
        }
    };
    CHECK_EQ(classify("jump"), 1);
    CHECK_EQ(classify("crouch"), 2);
    CHECK_EQ(classify("fly"), 0);
}

CYSOKL_TEST(HashMix_AndCombine) {
    std::unordered_set<u64> seen64;
    std::unordered_set<u32> seen32;
    for (u64 i = 0; i < 100000; ++i) {
        seen64.insert(hashMix64(i));
        seen32.insert(hashMix32(static_cast<u32>(i)));
    }
    CHECK_EQ(seen64.size(), usize{100000}); // bijective on the tested range
    CHECK_EQ(seen32.size(), usize{100000});
    static_assert(hashCombine(hashCombine(0, 1), 2) != hashCombine(hashCombine(0, 2), 1));
    // Avalanche: flipping one input bit flips ~half of the output bits.
    u32 totalFlips = 0;
    for (u32 b = 0; b < 64; ++b) {
        totalFlips += popcount(hashMix64(0x0123456789ABCDEFull) ^ hashMix64(0x0123456789ABCDEFull ^ (1ull << b)));
    }
    const double average = static_cast<double>(totalFlips) / 64.0;
    CHECK(average > 28.0 && average < 36.0);
}

// ===================================================================================================
// CPU detection from many threads
// ===================================================================================================
CYSOKL_TEST(Cpu_ConcurrentFirstUseIsStable) {
    constexpr int kThreads = 8;
    std::vector<const CpuInfo*> seen(kThreads, nullptr);
    std::vector<CpuBackend> backends(kThreads, CpuBackend::Scalar);
    std::vector<std::thread> threads;
    std::atomic<bool> go{false};
    for (int t = 0; t < kThreads; ++t) {
        threads.emplace_back([&, t] {
            while (!go.load(std::memory_order_acquire)) {
                cpuRelax();
            }
            seen[static_cast<usize>(t)] = &cpuInfo();
            backends[static_cast<usize>(t)] = activeCpuBackend();
        });
    }
    go.store(true, std::memory_order_release);
    for (std::thread& th : threads) {
        th.join();
    }
    for (int t = 0; t < kThreads; ++t) {
        CHECK(seen[static_cast<usize>(t)] == &cpuInfo());
        CHECK(backends[static_cast<usize>(t)] == cpuInfo().bestBackend);
    }
    CHECK(hasCpuFeature(CpuFeature::None));
}

// ===================================================================================================
// Name
// ===================================================================================================
CYSOKL_TEST(Name_Basics) {
    const Name none;
    CHECK(none.isNone() && !none && none.empty());
    CHECK_EQ(none.view(), std::string_view(""));
    CHECK(std::strcmp(none.c_str(), "") == 0);
    CHECK(Name("") == none);
    CHECK(Name(static_cast<const char*>(nullptr)) == none);

    const Name a("Character.Spine_03");
    const Name b(std::string("Character.Spine_03"));
    const Name c("Character.Spine_04");
    CHECK(a == b && a != c && a.id() != 0);
    CHECK_EQ(a.view(), std::string_view("Character.Spine_03"));
    CHECK_EQ(a.size(), usize{18});
    CHECK(std::strcmp(a.c_str(), "Character.Spine_03") == 0);
    CHECK(Name::fromId(a.id()) == a);
    CHECK(Name::find("Character.Spine_03") == a);
    CHECK(Name::find("never-registered-name-xyz").isNone());
    CHECK("Character.Spine_03"_name == a);

    // Same string -> same storage: views are stable pointers.
    CHECK(a.view().data() == b.view().data());

    // Embedded NUL and long strings.
    const std::string withNul("ab\0cd", 5);
    const Name n(withNul);
    CHECK_EQ(n.size(), usize{5});
    CHECK(n.view() == std::string_view(withNul));
    CHECK(n != Name("ab"));
    const std::string big(100000, 'x');
    const Name large(big);
    CHECK_EQ(large.view(), std::string_view(big));
    CHECK(Name(big) == large);

    // Ordering: by id (registration order), lexical on demand.
    const Name zebra("zz_zebra_lexical");
    const Name apple("aa_apple_lexical");
    CHECK(zebra < apple); // registered first
    CHECK(Name::compareLexical(apple, zebra) < 0);
    CHECK(Name::compareLexical(zebra, apple) > 0);
    CHECK_EQ(Name::compareLexical(apple, apple), 0);

    std::unordered_map<Name, int> map;
    map[a] = 1;
    map[c] = 2;
    CHECK_EQ(map[Name("Character.Spine_03")], 1);
    static_assert(sizeof(Name) == 4 && std::is_trivially_copyable_v<Name>);

    const NameTableStats stats = nameTableStats();
    CHECK(stats.nameCount >= 7);
    CHECK(stats.stringBytes >= 100000);
    CHECK(stats.reservedBytes > stats.stringBytes);
}

CYSOKL_TEST(Name_CaseInsensitive) {
    const Name first("Material.BaseColor");   // first spelling registered (sensitive)
    const Name upper("MATERIAL.BASECOLOR");   // distinct exact spelling
    CHECK(first != upper);
    CHECK(first.equalsIgnoreCase(upper));
    CHECK(upper.canonical() == first);
    CHECK(first.canonical() == first);

    const Name i1("material.basecolor", NameCase::Insensitive);
    const Name i2("mAtErIaL.bAsEcOlOr", NameCase::Insensitive);
    CHECK(i1 == first && i2 == first); // canonical = first registered spelling
    CHECK_EQ(i2.view(), std::string_view("Material.BaseColor"));
    CHECK(Name::find("MATERIAL.basecolor", NameCase::Insensitive) == first);
    CHECK(Name::find("MATERIAL.basecolor").isNone()); // that exact spelling was never registered

    // A brand new string interned insensitively becomes its own canonical form.
    const Name fresh("Fresh.Insensitive.Key", NameCase::Insensitive);
    CHECK(fresh.canonical() == fresh);
    CHECK(Name("FRESH.INSENSITIVE.KEY").canonical() == fresh);
    CHECK(!Name("Other").equalsIgnoreCase(fresh));
    // Non-ASCII bytes are compared exactly.
    CHECK(Name("caf\xC3\xA9", NameCase::Insensitive) != Name("CAF\xC3\x89", NameCase::Insensitive));
}

CYSOKL_TEST(Name_EightThreadStress) {
    constexpr int kThreads = 8;
    constexpr int kShared = 20000;
    constexpr int kUniquePerThread = 5000;

    std::vector<std::string> shared;
    shared.reserve(kShared);
    for (int i = 0; i < kShared; ++i) {
        shared.push_back("stress/shared/" + std::to_string(i));
    }

    std::vector<std::vector<u32>> sharedIds(kThreads, std::vector<u32>(kShared, 0));
    std::vector<std::vector<u32>> uniqueIds(kThreads, std::vector<u32>(kUniquePerThread, 0));
    std::vector<std::vector<u32>> foldedIds(kThreads, std::vector<u32>(1000, 0));
    std::atomic<int> mismatches{0};
    std::atomic<bool> go{false};

    std::vector<std::thread> threads;
    for (int t = 0; t < kThreads; ++t) {
        threads.emplace_back([&, t] {
            std::mt19937 rng(static_cast<unsigned>(t) * 7919u + 1u);
            std::vector<int> order(kShared);
            for (int i = 0; i < kShared; ++i) {
                order[static_cast<usize>(i)] = i;
            }
            std::shuffle(order.begin(), order.end(), rng);
            while (!go.load(std::memory_order_acquire)) {
                cpuRelax();
            }
            auto& mine = sharedIds[static_cast<usize>(t)];
            for (const int i : order) {
                const Name n(shared[static_cast<usize>(i)]);
                mine[static_cast<usize>(i)] = n.id();
                if (n.view() != shared[static_cast<usize>(i)]) {
                    mismatches.fetch_add(1, std::memory_order_relaxed);
                }
                // Interleave reads of names created by other threads.
                const Name other = Name::find(shared[static_cast<usize>((i * 31) % kShared)]);
                if (!other.isNone() && other.view() != shared[static_cast<usize>((i * 31) % kShared)]) {
                    mismatches.fetch_add(1, std::memory_order_relaxed);
                }
            }
            for (int i = 0; i < kUniquePerThread; ++i) {
                const std::string s = "stress/unique/" + std::to_string(t) + "/" + std::to_string(i);
                uniqueIds[static_cast<usize>(t)][static_cast<usize>(i)] = Name(s).id();
            }
            // Case-insensitive interning with random casing: one canonical id per key.
            for (int i = 0; i < 1000; ++i) {
                std::string key = "Stress.Folded.Key" + std::to_string(i);
                for (char& ch : key) {
                    if ((rng() & 1u) != 0 && ch >= 'a' && ch <= 'z') {
                        ch = static_cast<char>(ch - 'a' + 'A');
                    }
                }
                foldedIds[static_cast<usize>(t)][static_cast<usize>(i)] = Name(key, NameCase::Insensitive).id();
            }
        });
    }
    go.store(true, std::memory_order_release);
    for (std::thread& th : threads) {
        th.join();
    }

    CHECK_EQ(mismatches.load(), 0);
    // Every thread observed the same id for the same string.
    int idDisagreements = 0;
    for (int t = 1; t < kThreads; ++t) {
        idDisagreements += sharedIds[static_cast<usize>(t)] != sharedIds[0] ? 1 : 0;
        idDisagreements += foldedIds[static_cast<usize>(t)] != foldedIds[0] ? 1 : 0;
    }
    CHECK_EQ(idDisagreements, 0);
    // Distinct strings got distinct ids (no collision, no duplicate registration).
    std::unordered_set<u32> all(sharedIds[0].begin(), sharedIds[0].end());
    for (int t = 0; t < kThreads; ++t) {
        all.insert(uniqueIds[static_cast<usize>(t)].begin(), uniqueIds[static_cast<usize>(t)].end());
    }
    CHECK_EQ(all.size(), static_cast<usize>(kShared + kThreads * kUniquePerThread));
    CHECK(all.count(0) == 0);
    // Folded keys: canonical id per key, all keys distinct, each equalsIgnoreCase its lowercase form.
    std::unordered_set<u32> folded(foldedIds[0].begin(), foldedIds[0].end());
    CHECK_EQ(folded.size(), usize{1000});
    CHECK(Name::fromId(foldedIds[0][7]).equalsIgnoreCase(Name("stress.folded.key7")));
    // Views remain valid and correct after the storm.
    for (int i = 0; i < kShared; i += 997) {
        CHECK_EQ(Name::fromId(sharedIds[3][static_cast<usize>(i)]).view(), std::string_view(shared[static_cast<usize>(i)]));
    }
}

int main(int argc, char** argv) { return cysokl::test::runAll("cpu_and_hash", argc, argv); }
