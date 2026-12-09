// SPDX-License-Identifier: MIT
// Tests for darksister.filetree: the file-tree model, the file operations and the trash.
#include <cstdlib>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
import std;
import darksister.filetree;
import darksister.util;
#include "check.hpp"

using namespace darksister;

namespace {

void testFileOps() {
    namespace fs = std::filesystem;
    fs::path base = fs::temp_directory_path() / ("darksister-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(base / "data");
    ::setenv("XDG_DATA_HOME", (base / "data").c_str(), 1);

    auto f = fsops::createFile(base, "src/a.txt");
    CHECK(f && fs::exists(base / "src/a.txt"));
    CHECK(!fsops::createFile(base, "src/a.txt"));            // already exists
    CHECK(!fsops::createFile(base, "../evil.txt"));          // path escape
    CHECK(!fsops::createFile(base, "/abs.txt"));
    CHECK(fsops::createFolder(base, "docs/deep").has_value() && fs::is_directory(base / "docs/deep"));

    CHECK(fsops::uniqueName(base / "src", "a.txt") == "a copy.txt");
    auto c1 = fsops::copyInto(base / "src/a.txt", base / "src");
    CHECK(c1 && c1->filename() == "a copy.txt");
    auto c2 = fsops::copyInto(base / "src/a.txt", base / "src");
    CHECK(c2 && c2->filename() == "a copy 2.txt");
    CHECK(!fsops::copyInto(base / "src", base / "src"));      // folder into itself
    auto cf = fsops::copyInto(base / "src", base / "docs");   // recursive folder copy
    CHECK(cf && fs::exists(base / "docs/src/a.txt"));

    auto r = fsops::rename(base / "src/a.txt", "b.txt");
    CHECK(r && fs::exists(base / "src/b.txt") && !fs::exists(base / "src/a.txt"));
    CHECK(!fsops::rename(base / "src/b.txt", "a copy.txt"));  // target exists
    CHECK(!fsops::rename(base / "src/b.txt", "x/y"));         // invalid name

    auto mv = fsops::moveInto(base / "src/b.txt", base / "docs");
    CHECK(mv && fs::exists(base / "docs/b.txt") && !fs::exists(base / "src/b.txt"));
    CHECK(!fsops::moveInto(base / "docs", base / "docs/deep"));  // into itself

    CHECK(fsops::trash(base / "docs/b.txt").has_value());
    CHECK(!fs::exists(base / "docs/b.txt"));
    CHECK(fs::exists(base / "data/Trash/files/b.txt"));
    auto info = readFile(base / "data/Trash/info/b.txt.trashinfo");
    CHECK(info && info->find("[Trash Info]") == 0 && info->find("DeletionDate=") != std::string::npos);
    CHECK(info && info->find("Path=" + fsops::percentEncode((base / "docs/b.txt").string())) != std::string::npos);

    {   // a file on another file system than the home Trash goes to that volume's .Trash-<uid>
        struct stat a{}, b{};
        if (::stat("/dev/shm", &a) == 0 && ::stat((base / "data").c_str(), &b) == 0 && a.st_dev != b.st_dev) {
            const std::string name = "ide-xdev-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".txt";
            const fs::path file = fs::path("/dev/shm") / name, trashDir = fs::path("/dev/shm") / (".Trash-" + std::to_string(::getuid()));
            std::ofstream(file) << "x";
            CHECK(fsops::trash(file).has_value() && !fs::exists(file));
            CHECK(fs::exists(trashDir / "files" / name));
            auto xi = readFile(trashDir / "info" / (name + ".trashinfo"));
            CHECK(xi && xi->find("Path=" + name) != std::string::npos);   // relative to the volume's top
            std::error_code xec;
            fs::remove(trashDir / "files" / name, xec);
            fs::remove(trashDir / "info" / (name + ".trashinfo"), xec);
        }
    }

    CHECK(fsops::removeForever(base / "docs").has_value() && !fs::exists(base / "docs"));
    CHECK(fsops::isInside(base, base / "src") && !fsops::isInside(base / "src", base));

    FileTree ex;
    std::string err;
    CHECK(ex.open(base, err));
    CHECK(!ex.rows().empty() && ex.rows().front().node->dir);       // folders sort first
    auto* node = ex.reveal(base / "src/a copy.txt");
    CHECK(node && node->name == "a copy.txt");
    CHECK(ex.indexOfSelected() >= 0);

    fs::remove_all(base);
}

void testOwnTrashDir() {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "darksister-trashdir-test";
    fs::remove_all(dir);
    fs::create_directories(dir / "real");
    fs::create_symlink(dir / "real", dir / "link");
    CHECK(fsops::ownTrashDir(dir / "real"));          // a real folder of ours
    CHECK(fsops::ownTrashDir(dir / "missing"));       // not there yet: we may create it
    CHECK(!fsops::ownTrashDir(dir / "link"));         // a symlink could point anywhere
    // somebody else's folder: "/" belongs to root, which is not us unless the tests run as root (a CI container), where we hand
    // a folder to the user "nobody" instead
    if (::getuid() != 0) CHECK(!fsops::ownTrashDir("/"));
    else {
        fs::create_directories(dir / "other");
        if (::chown((dir / "other").c_str(), 65534, static_cast<gid_t>(-1)) == 0) CHECK(!fsops::ownTrashDir(dir / "other"));
    }
    fs::remove_all(dir);
}

}  // namespace

void runFileTreeTests() {
    testFileOps();
    testOwnTrashDir();
}
