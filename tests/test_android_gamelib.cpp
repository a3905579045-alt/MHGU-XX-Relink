// Host regression test: private staging must not replace a working library on a failed copy.
#include "android_files.h"
#include <SDL3/SDL.h>
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <sys/stat.h>

static std::string read(const std::string &path) {
    std::ifstream f(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}

static void write(const std::string &path, const std::string &bytes) {
    std::ofstream f(path, std::ios::binary);
    f.write(bytes.data(), bytes.size());
    assert(f.good());
}

int main(int argc, char **argv) {
    assert(argc == 2);
    auto root = std::filesystem::absolute(argv[1]) / "gamelib-stage-test";
    std::filesystem::create_directories(root);
    auto source = (root / "source.so").string(), dest = (root / "private.so").string();
    char why[1024];
    std::string elf(150000, 'a');
    elf.replace(0, 4, "\x7f" "ELF");
    elf[4] = 2; elf[5] = 1; elf[16] = 3; elf[17] = 0;
#ifdef __aarch64__
    elf[18] = (char)183;
#else
    elf[18] = 62;
#endif
    elf[19] = 0;
    write(source, elf);
    bool staged = android_gamelib_stage(source.c_str(), dest.c_str(), why, sizeof why);
    if (!staged) SDL_Log("%s", why);
    assert(staged);
    assert(why[0] == 0 && read(dest) == elf && read(source) == elf);
#ifndef _WIN32
    struct stat st;
    assert(!stat(dest.c_str(), &st) && !(st.st_mode & 0222));
#endif
    elf.back() = 'b';
    write(source, elf);
    assert(android_gamelib_stage(source.c_str(), dest.c_str(), why, sizeof why));
    assert(read(dest) == elf);  // replace the old read-only inode on POSIX
    assert(!android_gamelib_stage((source + ".missing").c_str(), dest.c_str(), why, sizeof why));
    assert(why[0] && read(dest) == elf);
    write(source, "not ELF");
    assert(!android_gamelib_stage(source.c_str(), dest.c_str(), why, sizeof why));
    assert(read(dest) == elf);
    auto wrong = elf;
    wrong[18] = 0;
    write(source, wrong);
    assert(!android_gamelib_stage(source.c_str(), dest.c_str(), why, sizeof why));
    assert(read(dest) == elf);
    write(source, elf);
    assert(!android_gamelib_stage(source.c_str(), std::string(1300, 'x').c_str(), why, sizeof why));
    assert(!android_gamelib_stage(source.c_str(), (root / "missing" / "file.so").string().c_str(), why, sizeof why));
    assert(!android_gamelib_stage(source.c_str(), root.string().c_str(), why, sizeof why));  // rename fails
    assert(read(dest) == elf && !std::filesystem::exists(dest + ".part"));
    // Only these test-created files are removed; no game or save folder is touched.
    chmod(dest.c_str(), 0600);
    std::filesystem::remove(source);
    std::filesystem::remove(dest);
    std::filesystem::remove(root);
    SDL_Log("android game library staging: passed");
}
