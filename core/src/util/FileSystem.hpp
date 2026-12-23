#pragma once

#include <functional>
#include <string>
#include <vector>
#define WIN32_LEAN_AND_MEAN
#include <ghc/filesystem.hpp>
#ifdef __linux__
#include <pwd.h>
#include <unistd.h>
#endif

#if defined(__arm__) || defined(_M_ARM)
#define isARM32 1
#else
#define isARM32 0
#endif

#if defined(__aarch64__) || defined(_M_ARM64)
#define isARM64 1
#else
#define isARM64 0
#endif

#if defined(__riscv)
#define isRISCV 1
#else
#define isRISCV 0
#endif

#if defined(__i386__) || defined(i386) || defined(_M_IX86)
#define isX86_32 1
#else
#define isX86_32 0
#endif

#if defined(__ppc64__) || defined(__PPC64__) || defined(__powerpc64__)
#define isPPC64 1
#else
#define isPPC64 0
#endif

#if defined(__ppc__) || defined(__PPC__) || defined(__powerpc__) || defined(__POWERPC__)
#define isPPC32 1
#else
#define isPPC32 0
#endif

#if defined(__amd64__) || defined(__x86_64__) || defined(_M_X64)
#define isX86_64 1
#else
#define isX86_64 0
#endif

#if defined(__ia64__) || defined(_M_IA64)
#define isIA64 1
#else
#define isIA64 0
#endif

namespace fs = ghc::filesystem;
namespace core {
struct FileListEntry {
    ghc::filesystem::path path;
    std::string name;
    bool directory;
    bool symlink;
    uintmax_t size;
};

class FileSystem {
public:
    static void init();
    static void clean();

    static void create(const std::string &filepath, const std::string &data);
    static void copy(const std::string &filepath, const std::string &destination);
    static uintmax_t getSize(const std::string &filepath);
    static bool exists(const std::string &filepath);
    static std::vector<FileListEntry> getFiles(const std::string &path);

    static std::string getAbsolutePath(const std::string &relative_path);

    static void createDir(const std::string &name);
    static void removeDir(const std::string &path);
    static void copyDir(const std::string &source, const std::string &destination);
    static bool isDir(const std::string &folder);
    static std::string getMinecraftDirectory();
    static std::string getGameDataDirectory();
    static std::string getLibraryDirectory();
    static std::string getWorkingDirectory();

    static bool makePath(const std::string &path, bool onlyParents = false);

    static std::string getRandomUuid();
    static std::string getOs();
    static std::string getArch();
    static std::string getOsVersion();
    static std::string getPlatform();

    static void archive(const std::string &directory, const std::string &file_name);
    static void rearchive(const std::vector<std::string> &sources, const std::string &dest, const std::vector<std::string> &exclude = {});
    static void extract(const std::string &filepath, const std::string &dest, const std::vector<std::string> &exclude = {});
    static bool listArchiveEntries(const std::string &filepath, std::vector<std::string> &entries);
    static bool readArchiveEntry(const std::string &filepath, const std::string &entry, std::string &out);
    static bool scanArchive(const std::string &filepath,
        const std::function<bool(const std::string &name, const std::function<std::string()> &read)> &callback);
    static bool extractArchiveEntries(const std::string &filepath, const std::string &prefix, const std::string &dest);

    static std::string getSha1(const std::string &path);

    static uint64_t now();

    static std::string applicationSupportPath;
    static bool portable;
};
} // namespace core
