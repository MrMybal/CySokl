// CySokl - FileSystemRegression.cpp
// Path (lexical) and FileSystem (real files in a scratch directory).
//
// Copyright (c) 2026 MrMybal CyberAlien - MIT License
#include "TestHarness.h"

#include "cysokl/containers/HashMap.h"
#include "cysokl/io/FileSystem.h"
#include "cysokl/io/Path.h"
#include "cysokl/platform/Platform.h"
#include "cysokl/types/Uuid.h"

#include <string>
#include <string_view>

using namespace cysokl;

namespace {

using std::string_view;

/// A fresh directory for one test, removed when the test ends.
class Scratch {
public:
    Scratch() {
        root_ = fs::temporaryDirectory() / "CySoklTests" / string_view(Uuid::generateV4().toString());
        CHECK(fs::createDirectories(root_).ok());
    }
    ~Scratch() { CHECK(fs::removeAll(root_).ok()); }
    const Path& root() const { return root_; }

private:
    Path root_;
};

Vector<u8> bytesOf(string_view text) {
    Vector<u8> bytes;
    for (const char c : text) {
        bytes.push_back(static_cast<u8>(c));
    }
    return bytes;
}

string_view textOf(const Vector<u8>& bytes) {
    return string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size());
}

const char kAccented[] = "caf\xC3\xA9 \xE6\xBC\xA2"; // "café 漢"

} // namespace

// --- Path --------------------------------------------------------------------------------------

CYSOKL_TEST(Path_TidiesItsText) {
    CHECK(Path("a/b/c") == "a/b/c");
    CHECK(Path("a//b///c") == "a/b/c");
    CHECK(Path("a/b/") == "a/b");
    CHECK(Path("/") == "/");
    CHECK(Path("///") == "/" || Path("///") == "//"); // POSIX: "/"; Windows keeps the share marker
    CHECK(Path("").empty());
    CHECK(Path(static_cast<const char*>(nullptr)).empty());
    CHECK(Path("./a") == "./a"); // lexical tidying only: "." stays until normalized()
#if CYSOKL_OS_WINDOWS
    CHECK(Path("a\\b\\c") == "a/b/c");
    CHECK(Path("C:\\Games\\Saved\\") == "C:/Games/Saved");
    CHECK(Path("C:\\") == "C:/");
    CHECK(Path("\\\\server\\share\\dir\\") == "//server/share/dir");
#else
    CHECK(Path("a\\b") == "a\\b"); // a backslash is an ordinary character
#endif
}

CYSOKL_TEST(Path_Roots) {
    CHECK(Path("/usr/lib").root() == string_view("/"));
    CHECK(Path("/usr/lib").isAbsolute());
    CHECK(Path("usr/lib").root().empty());
    CHECK(Path("usr/lib").isRelative());
    CHECK(Path("").isRelative());
#if CYSOKL_OS_WINDOWS
    CHECK(Path("C:/Games").root() == string_view("C:/"));
    CHECK(Path("C:/Games").isAbsolute());
    CHECK(Path("C:Games").root() == string_view("C:"));
    CHECK(Path("C:Games").isRelative()); // relative to the current directory of drive C
    CHECK(Path("//server/share/dir").root() == string_view("//server/share/"));
    CHECK(Path("//server/share/dir").isAbsolute());
    CHECK(Path("//server/share").isAbsolute()); // a share is a root, with or without its separator
#else
    CHECK(Path("C:/Games").isRelative()); // no drives outside Windows
#endif
}

CYSOKL_TEST(Path_FilenameStemExtension) {
    const Path p("Saved/Slots/archive.tar.gz");
    CHECK(p.filename() == string_view("archive.tar.gz"));
    CHECK(p.stem() == string_view("archive.tar"));
    CHECK(p.extension() == string_view(".gz"));

    CHECK(Path("a/.profile").extension().empty()); // a leading dot is not an extension
    CHECK(Path("a/.profile").stem() == string_view(".profile"));
    CHECK(Path("a/noextension").extension().empty());
    CHECK(Path("a/trailing.").extension() == string_view("."));
    CHECK(Path("a/..").extension().empty());
    CHECK(Path("a/.").extension().empty());
    CHECK(Path("file.txt").filename() == string_view("file.txt"));
    CHECK(Path("/").filename().empty());
    CHECK(Path("").filename().empty());
    CHECK(Path("/top").filename() == string_view("top"));
#if CYSOKL_OS_WINDOWS
    CHECK(Path("C:/").filename().empty());
    CHECK(Path("C:file.txt").filename() == string_view("file.txt"));
    CHECK(Path("//server/share/").filename().empty());
#endif
}

CYSOKL_TEST(Path_Parent) {
    CHECK(Path("a/b/c").parent() == "a/b");
    CHECK(Path("a").parent().empty());
    CHECK(Path("").parent().empty());
    CHECK(Path("/a").parent() == "/");
    CHECK(Path("/").parent() == "/"); // the parent of a root is that root
    CHECK(Path("/a/b").parent().parent() == "/");
#if CYSOKL_OS_WINDOWS
    CHECK(Path("C:/Games/Saved").parent() == "C:/Games");
    CHECK(Path("C:/Games").parent() == "C:/");
    CHECK(Path("C:/").parent() == "C:/");
    CHECK(Path("//server/share/dir").parent() == "//server/share/");
#endif
}

CYSOKL_TEST(Path_Join) {
    CHECK(Path("a") / "b" == Path("a/b"));
    CHECK(Path("a/") / "b/" == Path("a/b"));
    CHECK(Path("") / "b" == Path("b"));
    CHECK(Path("a") / "" == Path("a"));
    CHECK(Path("/") / "b" == Path("/b"));
    CHECK(Path("a") / "/etc" == Path("/etc")); // an absolute path replaces the base
    CHECK(Path("a") / "b" / "c.txt" == Path("a/b/c.txt"));
    Path p("root");
    p /= "x";
    p /= "y/z";
    CHECK(p == "root/x/y/z");
#if CYSOKL_OS_WINDOWS
    CHECK(Path("C:/") / "Games" == Path("C:/Games"));
    CHECK(Path("C:") / "Games" == Path("C:Games")); // stays relative to the drive
    CHECK(Path("C:/Games") / "D:/Other" == Path("D:/Other"));
#endif
}

CYSOKL_TEST(Path_ReplaceExtension) {
    CHECK(Path("a/file.txt").replaceExtension("bak") == "a/file.bak");
    CHECK(Path("a/file.txt").replaceExtension(".bak") == "a/file.bak");
    CHECK(Path("a/file.txt").replaceExtension("") == "a/file");
    CHECK(Path("a/file").replaceExtension("txt") == "a/file.txt");
    CHECK(Path("a/archive.tar.gz").replaceExtension("zip") == "a/archive.tar.zip");
    CHECK(Path("a/.profile").replaceExtension("bak") == "a/.profile.bak");
    CHECK(Path("/").replaceExtension("txt") == "/"); // no filename: nothing to change
    CHECK(Path("a/..").replaceExtension("txt") == "a/..");
}

CYSOKL_TEST(Path_Normalized) {
    CHECK(Path("a/./b/../c").normalized() == "a/c");
    CHECK(Path("./a").normalized() == "a");
    CHECK(Path("a/..").normalized() == "."); // the current directory, not an empty path
    CHECK(Path("a/../..").normalized() == ".."); // climbs above a relative start: kept
    CHECK(Path("../../a").normalized() == "../../a");
    CHECK(Path("/a/../..").normalized() == "/"); // nothing above a root
    CHECK(Path("/a/b/../../c").normalized() == "/c");
    CHECK(Path("").normalized().empty());
    CHECK(Path("/").normalized() == "/");
#if CYSOKL_OS_WINDOWS
    CHECK(Path("C:/a/../b").normalized() == "C:/b");
    CHECK(Path("C:/..").normalized() == "C:/");
    CHECK(Path("//server/share/a/..").normalized() == "//server/share/");
#endif
}

CYSOKL_TEST(Path_CompareAndHash) {
    CHECK(Path("a/b") == Path("a//b/"));
    CHECK(Path("a/b") != Path("a/B")); // case-sensitive everywhere
    CHECK(Path("a") < Path("b"));
    HashMap<Path, int> map;
    map.insert(Path("Saved/Slot1"), 1);
    CHECK(map.find(string_view("Saved/Slot1")) != nullptr);
    CHECK(map.find(string_view("Saved/Slot2")) == nullptr);
}

// --- FileSystem --------------------------------------------------------------------------------

CYSOKL_TEST(FileSystem_WellKnownPlaces) {
    const Path executable = fs::executablePath();
    CHECK(!executable.empty());
    CHECK(executable.isAbsolute());
    CHECK(fs::isFile(executable));
    CHECK(fs::isDirectory(executable.parent()));
    CHECK(fs::isDirectory(fs::currentDirectory()));
    CHECK(fs::currentDirectory().isAbsolute());
    CHECK(fs::isDirectory(fs::temporaryDirectory()));
    CHECK(fs::absolute("x/../y") == fs::currentDirectory() / "y");
    CHECK(fs::absolute("").empty());
}

CYSOKL_TEST(FileSystem_DirectoriesAndStat) {
    const Scratch scratch;
    const Path nested = scratch.root() / "a" / kAccented / "c";
    CHECK(!fs::exists(nested));
    CHECK(fs::stat(nested).code() == ErrorCode::NotFound);
    CHECK(fs::createDirectories(nested).ok());
    CHECK(fs::isDirectory(nested));
    CHECK(!fs::isFile(nested));
    CHECK(fs::createDirectories(nested).ok()); // already there: still a success
    CHECK(fs::stat(nested).value().type == fs::FileType::Directory);
    CHECK_EQ(fs::stat(nested).value().size, u64(0));

    // A file in the way of a directory is an error, not a silent success.
    const Path file = scratch.root() / "file.bin";
    CHECK(fs::writeFile(file, bytesOf("12345")).ok());
    CHECK(fs::createDirectories(file).failed());
    CHECK(fs::createDirectories(file / "below").failed());

    const fs::FileInfo info = fs::stat(file).value();
    CHECK(info.type == fs::FileType::File);
    CHECK_EQ(info.size, u64(5));
    CHECK(info.modifiedTimeNs > 1700000000LL * 1000000000LL); // after 2023: a real clock
    CHECK(fs::stat("").code() == ErrorCode::InvalidArgument);
    CHECK(fs::createDirectories("").code() == ErrorCode::InvalidArgument);
}

CYSOKL_TEST(FileSystem_ReadAndWriteWholeFiles) {
    const Scratch scratch;
    String name(kAccented);
    name += ".txt";
    const Path file = scratch.root() / name.view();

    CHECK(fs::writeFile(file, bytesOf("first content")).ok());
    Vector<u8> bytes;
    CHECK(fs::readFile(file, bytes).ok());
    CHECK(textOf(bytes) == string_view("first content"));

    CHECK(fs::writeFile(file, bytesOf("short")).ok()); // replaces, does not append
    String text("previous");
    CHECK(fs::readTextFile(file, text).ok());
    CHECK(text == "short");

    CHECK(fs::writeFile(file, Span<const u8>()).ok()); // an empty file is a file
    CHECK(fs::readFile(file, bytes).ok());
    CHECK(bytes.empty());
    CHECK(fs::isFile(file));

    // Bytes survive untouched, including zeros and every value.
    Vector<u8> every;
    for (int repeat = 0; repeat < 300; ++repeat) {
        for (int value = 0; value < 256; ++value) {
            every.push_back(static_cast<u8>(value));
        }
    }
    CHECK(fs::writeFile(file, Span<const u8>(every.data(), every.size())).ok());
    CHECK(fs::readFile(file, bytes).ok());
    CHECK_EQ(bytes.size(), every.size());
    CHECK(std::memcmp(bytes.data(), every.data(), every.size()) == 0);

    bytes.push_back(1);
    CHECK(fs::readFile(scratch.root() / "absent", bytes).code() == ErrorCode::NotFound);
    CHECK(bytes.empty()); // a failed read leaves nothing behind
    CHECK(fs::readFile(scratch.root(), bytes).failed()); // a directory is not a file
    CHECK(fs::writeFile(scratch.root() / "no-such-dir" / "x", bytesOf("x")).code() == ErrorCode::NotFound);
}

CYSOKL_TEST(FileSystem_AtomicWrite) {
    const Scratch scratch;
    const Path file = scratch.root() / "slot.cysave";
    CHECK(fs::writeFileAtomic(file, bytesOf("version 1")).ok());
    CHECK(fs::writeFileAtomic(file, bytesOf("version 2 is longer")).ok());
    String text;
    CHECK(fs::readTextFile(file, text).ok());
    CHECK(text == "version 2 is longer");

    // Nothing temporary is left beside the file.
    Vector<fs::DirectoryEntry> entries;
    CHECK(fs::listDirectory(scratch.root(), entries).ok());
    CHECK_EQ(entries.size(), usize(1));
    CHECK(entries[0].name == "slot.cysave");

    // A failed atomic write leaves the old file untouched and no temporary file.
    CHECK(fs::writeFileAtomic(scratch.root() / "missing" / "slot.cysave", bytesOf("x")).failed());
    CHECK(fs::writeFileAtomic("", bytesOf("x")).code() == ErrorCode::InvalidArgument);
    CHECK(fs::listDirectory(scratch.root(), entries).ok());
    CHECK_EQ(entries.size(), usize(1));
}

CYSOKL_TEST(FileSystem_ListIsSortedAndComplete) {
    const Scratch scratch;
    for (const char* name : {"zeta.txt", "alpha.txt", "Mike.txt", "beta.bin"}) {
        CHECK(fs::writeFile(scratch.root() / name, bytesOf(name)).ok());
    }
    CHECK(fs::createDirectories(scratch.root() / "folder").ok());
    CHECK(fs::writeFile(scratch.root() / kAccented, bytesOf("12")).ok());

    Vector<fs::DirectoryEntry> entries;
    entries.push_back(fs::DirectoryEntry{}); // must be replaced, not appended to
    CHECK(fs::listDirectory(scratch.root(), entries).ok());
    CHECK_EQ(entries.size(), usize(6));
    for (usize i = 1; i < entries.size(); ++i) {
        CHECK(entries[i - 1].name.view() < entries[i].name.view()); // byte order, the same everywhere
    }
    CHECK(entries[0].name == "Mike.txt"); // capitals sort first in byte order
    bool sawFolder = false;
    bool sawAccented = false;
    for (const fs::DirectoryEntry& entry : entries) {
        if (entry.name == "folder") {
            sawFolder = entry.type == fs::FileType::Directory && entry.size == 0;
        }
        if (entry.name == kAccented) {
            sawAccented = entry.type == fs::FileType::File && entry.size == 2;
        }
    }
    CHECK(sawFolder);
    CHECK(sawAccented);

    CHECK(fs::listDirectory(scratch.root() / "folder", entries).ok());
    CHECK(entries.empty()); // an empty directory lists nothing
    CHECK(fs::listDirectory(scratch.root() / "absent", entries).code() == ErrorCode::NotFound);
    CHECK(fs::listDirectory(scratch.root() / "alpha.txt", entries).code() == ErrorCode::InvalidArgument);
}

CYSOKL_TEST(FileSystem_RemoveRenameCopy) {
    const Scratch scratch;
    const Path a = scratch.root() / "a.txt";
    const Path b = scratch.root() / "b.txt";
    CHECK(fs::writeFile(a, bytesOf("content of a")).ok());

    CHECK(fs::copyFile(a, b).ok());
    CHECK(fs::copyFile(a, b).code() == ErrorCode::AlreadyExists); // no overwrite unless asked
    CHECK(fs::writeFile(a, bytesOf("changed")).ok());
    CHECK(fs::copyFile(a, b, true).ok());
    String text;
    CHECK(fs::readTextFile(b, text).ok());
    CHECK(text == "changed");
    CHECK(fs::copyFile(scratch.root() / "absent", b, true).code() == ErrorCode::NotFound);

    // rename replaces an existing destination.
    CHECK(fs::writeFile(a, bytesOf("moved")).ok());
    CHECK(fs::rename(a, b).ok());
    CHECK(!fs::exists(a));
    CHECK(fs::readTextFile(b, text).ok());
    CHECK(text == "moved");
    CHECK(fs::rename(a, b).code() == ErrorCode::NotFound);

    CHECK(fs::remove(b).ok());
    CHECK(fs::remove(b).code() == ErrorCode::NotFound);

    // remove refuses a directory that is not empty; removeAll takes the whole tree.
    const Path tree = scratch.root() / "tree";
    CHECK(fs::createDirectories(tree / "x" / "y").ok());
    CHECK(fs::writeFile(tree / "x" / "y" / "deep.txt", bytesOf("deep")).ok());
    CHECK(fs::writeFile(tree / "top.txt", bytesOf("top")).ok());
    CHECK(fs::remove(tree).failed());
    CHECK(fs::isDirectory(tree));
    CHECK(fs::removeAll(tree).ok());
    CHECK(!fs::exists(tree));
    CHECK(fs::removeAll(tree).ok()); // nothing there: still a success
    CHECK(fs::removeAll("").code() == ErrorCode::InvalidArgument);
}

CYSOKL_TEST(FileSystem_OpenFile) {
    const Scratch scratch;
    const Path path = scratch.root() / "stream.bin";
    fs::File file;
    CHECK(!file.isOpen());
    CHECK(file.size().code() == ErrorCode::InvalidState);
    CHECK(file.open(scratch.root() / "absent", fs::OpenMode::Read).code() == ErrorCode::NotFound);
    CHECK(file.open(scratch.root(), fs::OpenMode::Read).failed()); // a directory
    CHECK(!file.isOpen());

    CHECK(file.open(path, fs::OpenMode::Write).ok());
    CHECK(file.isOpen());
    CHECK(file.writeAll(fs::asBytes("0123456789")).ok());
    CHECK_EQ(file.position().value(), u64(10));
    CHECK_EQ(file.size().value(), u64(10));
    CHECK(file.flush().ok());
    CHECK(file.close().ok());
    CHECK(file.close().ok()); // closing twice is harmless
    CHECK(!file.isOpen());

    CHECK(file.open(path, fs::OpenMode::Append).ok());
    CHECK(file.writeAll(fs::asBytes("AB")).ok());
    CHECK(file.flush().ok());
    CHECK(file.close().ok());

    CHECK(file.open(path, fs::OpenMode::ReadWrite).ok());
    CHECK(file.seek(4).ok());
    CHECK(file.writeAll(fs::asBytes("xx")).ok()); // overwrites in place, keeps the rest
    CHECK(file.seek(0).ok());
    u8 buffer[32] = {};
    CHECK(file.readExact(Span<u8>(buffer, 12)).ok());
    CHECK(string_view(reinterpret_cast<const char*>(buffer), 12) == string_view("0123xx6789AB"));
    CHECK_EQ(file.read(Span<u8>(buffer, sizeof(buffer))).value(), usize(0)); // the end of the file
    CHECK(file.seek(8).ok());
    CHECK(file.readExact(Span<u8>(buffer, 10)).code() == ErrorCode::OutOfRange); // only 4 bytes left
    CHECK_EQ(file.read(Span<u8>()).value(), usize(0)); // an empty buffer reads nothing

    // Moving a File moves the handle.
    fs::File moved(std::move(file));
    CHECK(moved.isOpen());
    CHECK(!file.isOpen());
    CHECK_EQ(moved.size().value(), u64(12));
    fs::File other;
    other = std::move(moved);
    CHECK(other.isOpen() && !moved.isOpen());
    CHECK(other.close().ok());

    // Opening for writing empties an existing file.
    CHECK(other.open(path, fs::OpenMode::Write).ok());
    CHECK_EQ(other.size().value(), u64(0));
}

CYSOKL_TEST(FileSystem_LongPaths) {
    // Deeper than the classic 260-character limit of Windows.
    const Scratch scratch;
    Path deep = scratch.root();
    for (int i = 0; i < 12; ++i) {
        deep /= "a-directory-name-of-thirty-chars";
    }
    CHECK(deep.view().size() > 300);
    CHECK(fs::createDirectories(deep).ok());
    const Path file = deep / "file.txt";
    CHECK(fs::writeFileAtomic(file, bytesOf("deep")).ok());
    String text;
    CHECK(fs::readTextFile(file, text).ok());
    CHECK(text == "deep");
    Vector<fs::DirectoryEntry> entries;
    CHECK(fs::listDirectory(deep, entries).ok());
    CHECK_EQ(entries.size(), usize(1));
}

int main(int argc, char** argv) {
    return cysokl::test::runAll("filesystem", argc, argv);
}
