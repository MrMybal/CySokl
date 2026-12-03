// CySokl - StringRegression.cpp
// String / BasicString<A>: inline storage, growth, aliasing, allocator rules, formatting.
//
// Copyright (c) 2026 MrMybal CyberAlien - MIT License
#include "TestHarness.h"

#include "cysokl/containers/HashMap.h"
#include "cysokl/containers/Vector.h"
#include "cysokl/hash/Hasher.h"
#include "cysokl/text/FixedString.h"
#include "cysokl/text/String.h"

#include <string>
#include <string_view>

using namespace cysokl;

namespace {

/// Counts what goes through it, and checks that every block comes back with its own size.
class CountingAllocator final : public Allocator {
public:
    void* allocate(usize size, usize alignment) noexcept override {
        ++allocations;
        liveBytes += size;
        return alignedAlloc(size, alignment);
    }
    void deallocate(void* ptr, usize size, usize) noexcept override {
        if (ptr == nullptr) {
            return;
        }
        ++deallocations;
        liveBytes -= size;
        alignedFree(ptr);
    }
    const char* name() const noexcept override { return "Counting"; }

    usize allocations = 0;
    usize deallocations = 0;
    usize liveBytes = 0;
};

using CountedString = BasicString<AllocatorRef>;

const char kLong[] = "a text that is clearly longer than fifteen bytes";

} // namespace

CYSOKL_TEST(String_EmptyAndInline) {
    String s;
    CHECK(s.empty());
    CHECK_EQ(s.size(), usize(0));
    CHECK(s.isInline());
    CHECK_EQ(s.capacity(), String::kInlineCapacity);
    CHECK_EQ(std::string_view(s.c_str()), std::string_view(""));

    s = "fifteen bytes!!";
    CHECK_EQ(s.size(), usize(15));
    CHECK(s.isInline()); // exactly the inline capacity: still no allocation
    CHECK(s == "fifteen bytes!!");
    CHECK_EQ(s.c_str()[15], '\0');

    s.append('x'); // one byte too many
    CHECK(!s.isInline());
    CHECK_EQ(s.size(), usize(16));
    CHECK(s == "fifteen bytes!!x");
    CHECK_EQ(s.c_str()[16], '\0');
}

CYSOKL_TEST(String_ConstructionForms) {
    CHECK(String("abc") == "abc");
    CHECK(String(std::string_view("abcdef", 3)) == "abc");
    CHECK(String(static_cast<const char*>(nullptr)).empty());
    CHECK(String(4, 'z') == "zzzz");
    CHECK(String(40, 'z').size() == 40);
    const String formatted = String::format("%s-%03d", "id", 7);
    CHECK(formatted == "id-007");
    // A long format goes straight to the heap with the right length.
    const String longFormatted = String::format("%s|%s", kLong, kLong);
    CHECK_EQ(longFormatted.size(), 2 * (sizeof(kLong) - 1) + 1);
    CHECK(longFormatted.endsWith(kLong));
}

CYSOKL_TEST(String_CopyAndMove) {
    for (const char* text : {"short", kLong}) {
        const String original(text);
        String copy(original);
        CHECK(copy == original);
        CHECK(copy.data() != original.data()); // a real copy
        String moved(std::move(copy));
        CHECK(moved == text);
        CHECK(copy.empty() && copy.isInline()); // the source is left empty and usable
        copy = "reused";
        CHECK(copy == "reused");

        String assigned("previous content that is long enough to be on the heap");
        assigned = original;
        CHECK(assigned == text);
        assigned = std::move(moved);
        CHECK(assigned == text);
        CHECK(moved.empty());
    }
    String self("self");
    String& alias = self;
    self = alias; // self-assignment
    CHECK(self == "self");
    self = std::move(alias);
    CHECK(self == "self");
}

CYSOKL_TEST(String_AppendGrowsAndKeepsContent) {
    String s;
    std::string reference;
    for (int i = 0; i < 2000; ++i) {
        const char c = static_cast<char>('a' + i % 26);
        s.append(c);
        reference.push_back(c);
        if (i % 7 == 0) {
            s.append("--");
            reference += "--";
        }
    }
    CHECK_EQ(s.size(), reference.size());
    CHECK(s.view() == std::string_view(reference));
    CHECK(s.capacity() >= s.size());
    CHECK_EQ(s.c_str()[s.size()], '\0');

    s += "tail";
    s += '!';
    CHECK(s.endsWith("tail!"));
    s.append(3, '.');
    CHECK(s.endsWith("tail!..."));
    s.append(std::string_view()); // nothing
    CHECK(s.endsWith("tail!..."));
}

CYSOKL_TEST(String_SelfAliasing) {
    // Appending a string to itself must survive the reallocation it causes.
    String s("0123456789");
    s.append(s.view());
    CHECK(s == "01234567890123456789");
    s.append(s.view().substr(5, 10));
    CHECK(s == "012345678901234567895678901234");

    // Assigning a part of itself.
    String t(kLong);
    t.assign(t.view().substr(2, 4));
    CHECK(t == "text");
    t.assign(t.view());
    CHECK(t == "text");

    // Inserting a part of itself.
    String u("abcdef");
    u.insert(1, u.view().substr(3));
    CHECK(u == "adefbcdef");
}

CYSOKL_TEST(String_InsertErase) {
    String s("hello world");
    s.insert(5, ",");
    CHECK(s == "hello, world");
    s.insert(0, ">> ");
    CHECK(s == ">> hello, world");
    s.insert(s.size(), " <<");
    CHECK(s == ">> hello, world <<");
    s.insert(3, kLong); // forces growth in the middle
    CHECK(s.startsWith(">> a text"));
    CHECK(s.endsWith("byteshello, world <<"));

    String e("0123456789");
    e.erase(2, 3);
    CHECK(e == "0156789");
    e.erase(4); // to the end
    CHECK(e == "0156");
    e.erase(0, 1);
    CHECK(e == "156");
    e.erase(10, 5); // past the end: nothing
    CHECK(e == "156");
    e.erase(1, 100); // count larger than what remains
    CHECK(e == "1");
    e.erase(0);
    CHECK(e.empty());
}

CYSOKL_TEST(String_ResizeTruncateReserve) {
    String s("abc");
    s.resize(6, '.');
    CHECK(s == "abc...");
    s.resize(2);
    CHECK(s == "ab");
    s.truncate(10); // longer than the text: nothing
    CHECK(s == "ab");
    s.truncate(1);
    CHECK(s == "a");
    s.popBack();
    CHECK(s.empty());

    s.reserve(100);
    CHECK(s.capacity() >= 100);
    CHECK(!s.isInline());
    const char* buffer = s.data();
    for (int i = 0; i < 100; ++i) {
        s.append('x');
    }
    CHECK(s.data() == buffer); // reserved room: no reallocation
    s.clear();
    CHECK(s.empty());
    CHECK(s.data() == buffer); // clear keeps the buffer

    // Writing through data(), then declaring the length.
    std::memcpy(s.data(), "raw", 3);
    s.setLength(3);
    CHECK(s == "raw");

    s.shrinkToFit(); // three bytes fit inside the object again
    CHECK(s.isInline());
    CHECK(s == "raw");
    String big(kLong);
    big.reserve(500);
    big.shrinkToFit();
    CHECK_EQ(big.capacity(), big.size());
    CHECK(big == kLong);
}

CYSOKL_TEST(String_FormatAndUtf8) {
    String s("value=");
    CHECK(s.appendFormat("%d", 42));
    CHECK(s == "value=42");
    CHECK(s.appendFormat(" %s", kLong)); // grows inside appendFormat
    CHECK(s.endsWith(kLong));
    CHECK_EQ(s.size(), std::strlen("value=42 ") + sizeof(kLong) - 1);
    CHECK(s.appendFormat("%s", "")); // an empty result is fine
    CHECK(s.endsWith(kLong));

    String u;
    u.appendCodePoint(U'e');
    u.appendCodePoint(U'é');     // 2 bytes
    u.appendCodePoint(U'漢');     // 3 bytes
    u.appendCodePoint(U'\U0001F600'); // 4 bytes
    CHECK_EQ(u.size(), usize(10));
    CHECK(isValidUtf8(u));
    CHECK_EQ(utf8CodePointCount(u), usize(4));
}

CYSOKL_TEST(String_SearchAndCompare) {
    const String s("Source/Base/Foundation");
    CHECK(s.startsWith("Source/"));
    CHECK(s.endsWith("Foundation"));
    CHECK(s.contains("Base"));
    CHECK(!s.contains("Math"));
    CHECK_EQ(s.find("Base"), usize(7));
    CHECK_EQ(s.find('/'), usize(6));
    CHECK_EQ(s.rfind('/'), usize(11));
    CHECK_EQ(s.find("absent"), String::npos);
    CHECK(s.substr(7, 4) == std::string_view("Base"));
    CHECK(s.substr(100).empty());
    CHECK(s[0] == 'S' && s.front() == 'S' && s.back() == 'n');

    CHECK(String("a") < String("b"));
    CHECK(String("ab") > String("a"));
    CHECK(String("same") == std::string_view("same"));
    CHECK(String("same") != "other");
    CHECK(String("x") == FixedString<7>("x").view());
    int counted = 0;
    for (const char c : String("abc")) {
        counted += c;
    }
    CHECK_EQ(counted, 'a' + 'b' + 'c');
}

CYSOKL_TEST(String_HashesLikeAStringView) {
    const String s(kLong);
    CHECK_EQ(hashOf(s), hashOf(std::string_view(kLong)));
    HashMap<String, int> map;
    map.insert(String("alpha"), 1);
    map.insert(String(kLong), 2);
    CHECK(map.find(std::string_view("alpha")) != nullptr);
    CHECK(map.find(std::string_view(kLong)) != nullptr);
    CHECK(map.find(std::string_view("beta")) == nullptr);
}

CYSOKL_TEST(String_UsesItsAllocator) {
    CountingAllocator heap;
    {
        CountedString s(heap);
        s = "short";
        CHECK_EQ(heap.allocations, usize(0)); // inline: the allocator is not touched
        s = kLong;
        CHECK_EQ(heap.allocations, usize(1));
        CHECK(heap.liveBytes >= sizeof(kLong));

        CountedString copy(s); // the copy uses the same allocator
        CHECK(&copy.allocator().get() == static_cast<Allocator*>(&heap));
        CHECK_EQ(heap.allocations, usize(2));

        CountedString moved(std::move(copy)); // a move allocates nothing
        CHECK_EQ(heap.allocations, usize(2));
        CHECK(moved == kLong);

        // Copy assignment keeps the destination's allocator; move assignment brings its own.
        CountingAllocator other;
        CountedString target(other);
        target = s;
        CHECK(&target.allocator().get() == static_cast<Allocator*>(&other));
        CHECK_EQ(other.allocations, usize(1));
        target = std::move(moved);
        CHECK(&target.allocator().get() == static_cast<Allocator*>(&heap));
        CHECK_EQ(other.allocations, other.deallocations); // its own block went back to `other`
        CHECK_EQ(other.liveBytes, usize(0));

        s.shrinkToFit();
        s.reserve(4000);
        s.shrinkToFit();
        s.clear();
        s.shrinkToFit(); // empty: back inside the object
        CHECK(s.isInline());
    }
    // Every block came back, with the size it was allocated with.
    CHECK_EQ(heap.allocations, heap.deallocations);
    CHECK_EQ(heap.liveBytes, usize(0));
}

CYSOKL_TEST(String_InContainersAndSwap) {
    Vector<String> list;
    for (int i = 0; i < 100; ++i) {
        list.push_back(String::format("item %d %s", i, i % 2 == 0 ? "" : kLong));
    }
    CHECK_EQ(list.size(), usize(100));
    CHECK(list[0] == "item 0 ");
    CHECK(list[99].endsWith(kLong)); // survived every reallocation of the vector

    String a("first");
    String b(kLong);
    swap(a, b);
    CHECK(a == kLong);
    CHECK(b == "first");
    a.swap(a);
    CHECK(a == kLong);
}

int main(int argc, char** argv) { return cysokl::test::runAll("string", argc, argv); }
