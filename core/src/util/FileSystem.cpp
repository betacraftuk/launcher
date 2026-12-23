#include "FileSystem.hpp"

#include "../Logger.hpp"
#include "Sha1Utils.hpp"
#include "StringUtils.hpp"

#if defined(_WIN32)
#define LIBARCHIVE_STATIC
#endif

#include <archive.h>
#include <fstream>
#include <functional>
#include <random>
#include <sstream>

#include <archive_entry.h>

#if defined(_WIN32)
#include <windows.h>
#elif defined(__APPLE__)
#include <sys/sysctl.h>
#else
#include <sys/utsname.h>
#endif
#include <nlohmann/json.hpp>

namespace core {
std::string FileSystem::applicationSupportPath;
bool FileSystem::portable = false;

void FileSystem::init() {
    // TODO: Make a setting for these paths
    makePath("instances/", false);
    makePath("versions/", false);
    makePath("libraries/", false);
    makePath("java/", false);

    makePath("cache/skins/", false);

    nlohmann::json instances;
    instances["selected"] = "";
    instances["registered"] = nlohmann::json::array();

    nlohmann::json settings;
    settings["language"] = "en-GB";
    settings["discord_rpc"]["enabled"] = true;
    settings["onboarding_completed"] = false;

    nlohmann::json accounts;
    accounts["selected"] = "";
    accounts["accounts"] = nlohmann::json::array();

    create("settings.json", settings.dump(4));
    create("accounts.json", accounts.dump(4));
    create("instances.json", instances.dump(4));

    remove("betacraft.log");

    Logger::log("init", "File system ready");
}

void FileSystem::clean() {
    removeDir("instances/");
    removeDir("versions/");
    removeDir("libraries/");
    removeDir("java/");

    remove("settings.json");
    remove("accounts.json");
    remove("java.json");
    remove("instances.json");
}

void FileSystem::create(const std::string &filepath, const std::string &data) {
    if (exists(filepath)) {
        return;
    }

    std::ofstream file(filepath);
    file << data;
}

void FileSystem::copy(const std::string &filepath, const std::string &destination) {
    std::ifstream source(filepath, std::ios::binary);
    std::ofstream target(destination, std::ios::binary);
    target << source.rdbuf();
}

uintmax_t FileSystem::getSize(const std::string &filepath) {
    return fs::file_size(filepath);
}

bool FileSystem::exists(const std::string &filepath) {
    return fs::exists(filepath);
}

std::vector<FileListEntry> FileSystem::getFiles(const std::string &path) {
    std::vector<FileListEntry> entries;

#if !defined(_WIN32)
    DIR *dir = opendir(path.c_str());
    if (dir == nullptr) {
        Logger::log("fs", "Failed opening % - %", {path, std::error_code(errno, std::generic_category()).message()});
        return entries;
    }

    errno = 0;
    for (dirent *entry = readdir(dir); entry != nullptr; entry = readdir(dir)) {
        const std::string name = entry->d_name;
        if (name == "." || name == "..") {
            continue;
        }

        const fs::path entryPath = fs::path(path) / name;

        struct stat linkInfo{};
        if (lstat(entryPath.string().c_str(), &linkInfo) != 0) {
            Logger::log("fs", "Failed reading % - %",
                {entryPath.string(), std::error_code(errno, std::generic_category()).message()});
            errno = 0;
            continue;
        }

        struct stat fileInfo{};
        if (stat(entryPath.string().c_str(), &fileInfo) != 0) {
            fileInfo = linkInfo;
        }

        FileListEntry fileEntry;
        fileEntry.path = entryPath;
        fileEntry.name = name;
        fileEntry.directory = S_ISDIR(fileInfo.st_mode);
        fileEntry.symlink = S_ISLNK(linkInfo.st_mode);
        fileEntry.size = fileEntry.directory ? 0 : static_cast<uintmax_t>(fileInfo.st_size);
        entries.push_back(fileEntry);

        errno = 0;
    }

    if (errno != 0) {
        Logger::log("fs", "Failed iterating % - %", {path, std::error_code(errno, std::generic_category()).message()});
    }

    closedir(dir);
    return entries;
#else
    std::error_code ec;
    fs::directory_iterator it(path, fs::directory_options::skip_permission_denied, ec);
    if (ec) {
        Logger::log("fs", "Failed opening % - %", {path, ec.message()});
        return entries;
    }

    const fs::directory_iterator end;
    for (; it != end; it.increment(ec)) {
        const auto &entry = *it;

        std::error_code entryEc;
        FileListEntry fileEntry;
        fileEntry.path = entry.path();
        fileEntry.name = entry.path().filename().string();
        fileEntry.directory = entry.is_directory(entryEc);
        if (entryEc) {
            Logger::log("fs", "Failed reading % - %", {entry.path().string(), entryEc.message()});
            entryEc.clear();
            continue;
        }

        fileEntry.symlink = entry.is_symlink(entryEc);
        if (entryEc) {
            Logger::log("fs", "Failed reading symlink status for % - %", {entry.path().string(), entryEc.message()});
            entryEc.clear();
            fileEntry.symlink = false;
        }

        fileEntry.size = 0;
        if (!fileEntry.directory) {
            fileEntry.size = entry.file_size(entryEc);
            if (entryEc) {
                Logger::log("fs", "Failed reading size for % - %", {entry.path().string(), entryEc.message()});
                entryEc.clear();
                fileEntry.size = 0;
            }
        }
        entries.push_back(fileEntry);
    }

    if (ec) {
        Logger::log("fs", "Failed iterating % - %", {path, ec.message()});
    }

    return entries;
#endif
}

std::string FileSystem::getAbsolutePath(const std::string &relative_path) {
    return fs::absolute(relative_path).string();
}

void FileSystem::createDir(const std::string &name) {
    fs::create_directory(name);
}

void FileSystem::removeDir(const std::string &path) {
    fs::remove_all(path);
}

void FileSystem::copyDir(const std::string &source, const std::string &destination) {
    fs::copy(source, destination, ghc::filesystem::copy_options::recursive | ghc::filesystem::copy_options::overwrite_existing);
}

bool FileSystem::isDir(const std::string &folder) {
    return fs::exists(folder) && fs::is_directory(folder);
}

bool FileSystem::makePath(const std::string &path, const bool onlyParents) {
    if (onlyParents) {
        return fs::create_directories(fs::path(path).parent_path());
    }
    return fs::create_directories(path);
}

std::string FileSystem::getMinecraftDirectory() {
    std::string mcdir;
#ifdef __APPLE__
    mcdir = std::string(applicationSupportPath) + "minecraft/";
#elif __linux__
    struct passwd *pw = getpwuid(getuid());
    if (pw == nullptr || pw->pw_dir == nullptr) {
        return "";
    }
    mcdir = std::string(pw->pw_dir) + "/.minecraft/";
#elif _WIN32
    char *env = getenv("APPDATA");
    if (env == nullptr) {
        return "";
    }
    mcdir = std::string(env) + "/.minecraft/";
#endif
    return mcdir;
}

std::string FileSystem::getGameDataDirectory() {
    if (portable) {
        return getWorkingDirectory();
    }
    return getMinecraftDirectory();
}

std::string FileSystem::getLibraryDirectory() {
    return getGameDataDirectory() + "libraries/";
}

std::string FileSystem::getWorkingDirectory() {
    std::string path = fs::current_path().string();

    if (isDir(path) && path.back() != '/') {
        path += '/';
    }

    return path;
}

std::string FileSystem::getRandomUuid() {
    const char v[] = {'0', '1', '2', '3', '4', '5', '6', '7', '8', '9', 'a', 'b', 'c', 'd', 'e', 'f'};
    std::random_device rd;
    std::mt19937 rng(rd());
    std::uniform_int_distribution<> dist(0, 15);

    std::ostringstream oss;
    for (int i = 0; i < 36; ++i) {
        if (i == 8 || i == 13 || i == 18 || i == 23) {
            oss << '-';
        } else {
            oss << v[dist(rng)];
        }
    }

    return oss.str();
}

std::string FileSystem::getSha1(const std::string &path) {
    return SHA1::from_file(path);
}

void error(const std::initializer_list<std::string> args) {
    Logger::log("fs", "% failed: %", args);
}

std::string archiveError(archive *a) {
    const char *message = archive_error_string(a);
    return message != nullptr ? message : "unknown error (" + std::to_string(archive_errno(a)) + ")";
}

int64_t copy_data(archive *ar, archive *aw, const bool toFS) {
    const void *buff;
    size_t size;
    int64_t offset;

    for (;;) {
        int64_t r = archive_read_data_block(ar, &buff, &size, &offset);
        if (r == ARCHIVE_EOF)
            return ARCHIVE_OK;
        if (r < ARCHIVE_OK)
            return r;

        if (toFS) {
            r = archive_write_data_block(aw, buff, size, offset);
        } else {
            r = archive_write_data(aw, buff, size);
        }

        if (r < ARCHIVE_OK) {
            error({"copy_data", archiveError(aw)});
            return r;
        }
    }
}

void FileSystem::extract(const std::string &filepath, const std::string &dest, const std::vector<std::string> &exclude) {
    archive_entry *entry;

    int flags = ARCHIVE_EXTRACT_TIME;
    flags |= ARCHIVE_EXTRACT_PERM;
    flags |= ARCHIVE_EXTRACT_ACL;
    flags |= ARCHIVE_EXTRACT_FFLAGS;

    struct archive *a = archive_read_new();
    archive_read_support_format_all(a);
    archive_read_support_filter_all(a);

    struct archive *ext = archive_write_disk_new();
    archive_write_disk_set_options(ext, flags);
    archive_write_disk_set_standard_lookup(ext);

    if (const int err = archive_read_open_filename(a, filepath.c_str(), 10240)) {
        error({"extract", "couldn't open '" + filepath + "': " + std::to_string(err)});
        archive_read_free(a);
        archive_write_free(ext);
        return;
    }

    auto shouldSkip = [&](const std::string &entryPath) {
        return std::any_of(exclude.begin(), exclude.end(), [&entryPath](const std::string &toExclude) {
            return stringutils::starts_with(entryPath, toExclude);
        });
    };

    while (true) {
        long r = archive_read_next_header(a, &entry);

        if (r == ARCHIVE_EOF) {
            break;
        }

        if (r < ARCHIVE_OK) {
            error({"extract", archiveError(a)});
        }

        if (r < ARCHIVE_WARN) {
            error({"extract", archiveError(a)});
            archive_read_free(a);
            archive_write_free(ext);
            return;
        }

        const char *entryName = archive_entry_pathname(entry);
        if (entryName == nullptr) {
            error({"extract", "archive entry has no path"});
            continue;
        }
        std::string entryPath = entryName;
        fs::path relativePath(entryPath);
        if (relativePath.is_absolute()) {
            error({"extract", "skipping absolute path '" + entryPath + "'"});
            continue;
        }
        bool unsafePath = false;
        for (const auto &part : relativePath) {
            if (part.string() == "..") {
                unsafePath = true;
                break;
            }
        }
        if (unsafePath) {
            error({"extract", "skipping parent path '" + entryPath + "'"});
            continue;
        }
        std::string newPath = dest + "/" + entryPath;
        archive_entry_set_pathname(entry, newPath.c_str());

        if (shouldSkip(entryPath)) {
            continue;
        }

        r = archive_write_header(ext, entry);

        if (r < ARCHIVE_OK) {
            error({"extract", archiveError(ext)});
        } else if (archive_entry_size(entry) > 0) {
            r = copy_data(a, ext, true);
            if (r < ARCHIVE_OK) {
                error({"extract", archiveError(a)});
            }

            if (r < ARCHIVE_WARN) {
                error({"extract", archiveError(a)});
                archive_read_free(a);
                archive_write_free(ext);
                return;
            }
        }

        r = archive_write_finish_entry(ext);
        if (r < ARCHIVE_OK) {
            error({"extract", archiveError(ext)});
        }

        if (r < ARCHIVE_WARN) {
            error({"extract", archiveError(ext)});
            archive_read_free(a);
            archive_write_free(ext);
            return;
        }
    }

    archive_read_close(a);
    archive_read_free(a);
    archive_write_close(ext);
    archive_write_free(ext);
}

static bool forEachArchiveEntry(const std::string &filepath, const std::function<bool(archive *, const std::string &)> &callback) {
    archive *a = archive_read_new();
    archive_read_support_format_zip(a);
    if (archive_read_open_filename(a, filepath.c_str(), 10240) != ARCHIVE_OK) {
        error({"forEachArchiveEntry", "couldn't open '" + filepath + "'"});
        archive_read_free(a);
        return false;
    }

    archive_entry *entry;
    while (archive_read_next_header(a, &entry) == ARCHIVE_OK) {
        const char *name = archive_entry_pathname(entry);
        if (name == nullptr || archive_entry_filetype(entry) != AE_IFREG) {
            continue;
        }
        if (!callback(a, name)) {
            break;
        }
    }

    archive_read_free(a);
    return true;
}

static std::string readCurrentEntry(archive *a) {
    std::string out;
    char buffer[16384];
    la_ssize_t read;
    while ((read = archive_read_data(a, buffer, sizeof(buffer))) > 0) {
        out.append(buffer, static_cast<size_t>(read));
    }
    return out;
}

bool FileSystem::listArchiveEntries(const std::string &filepath, std::vector<std::string> &entries) {
    return forEachArchiveEntry(filepath, [&entries](struct archive *, const std::string &name) {
        entries.push_back(name);
        return true;
    });
}

bool FileSystem::readArchiveEntry(const std::string &filepath, const std::string &entry, std::string &out) {
    bool found = false;
    forEachArchiveEntry(filepath, [&](struct archive *a, const std::string &name) {
        if (name != entry) {
            return true;
        }
        out = readCurrentEntry(a);
        found = true;
        return false;
    });
    return found;
}

bool FileSystem::scanArchive(const std::string &filepath,
    const std::function<bool(const std::string &name, const std::function<std::string()> &read)> &callback) {
    return forEachArchiveEntry(filepath, [&callback](struct archive *a, const std::string &name) {
        return callback(name, [a] {
            return readCurrentEntry(a);
        });
    });
}

bool FileSystem::extractArchiveEntries(const std::string &filepath, const std::string &prefix, const std::string &dest) {
    return forEachArchiveEntry(filepath, [&](struct archive *a, const std::string &name) {
        if (!stringutils::starts_with(name, prefix) || name.find("..") != std::string::npos) {
            return true;
        }
        const auto target = dest + "/" + name.substr(prefix.size());
        makePath(target, true);
        std::ofstream output(target, std::ios::binary);
        output << readCurrentEntry(a);
        return true;
    });
}

void archive_directory(const std::string &directory, const std::string &base_path, archive *a) {
    char buff[8192];

    for (const auto &entry : fs::recursive_directory_iterator(directory)) {
        const auto &path = entry.path();
        auto relative_path = fs::relative(path, base_path);

        archive_entry *archive_entry = archive_entry_new();
        archive_entry_set_pathname(archive_entry, relative_path.string().c_str());
        archive_entry_set_size(archive_entry, fs::file_size(path));
        archive_entry_set_filetype(archive_entry, fs::is_directory(path) ? AE_IFDIR : AE_IFREG);
        archive_entry_set_perm(archive_entry, 0644);
        archive_write_header(a, archive_entry);

        if (fs::is_regular_file(path)) {
            std::ifstream file(path.c_str(), std::ios::binary);
            while (file.read(buff, sizeof(buff))) {
                archive_write_data(a, buff, file.gcount());
            }
            archive_write_data(a, buff, file.gcount());
        }

        archive_entry_free(archive_entry);
    }
}

void FileSystem::archive(const std::string &directory, const std::string &file_name) {
    struct archive *a = archive_write_new();
    archive_write_add_filter_none(a);
    archive_write_set_format_zip(a);
    archive_write_open_filename(a, file_name.c_str());

    archive_directory(directory, directory, a);

    archive_write_close(a);
    archive_write_free(a);
}

void FileSystem::rearchive(const std::vector<std::string> &sources, const std::string &dest, const std::vector<std::string> &exclude) {
    std::vector<std::string> srcs(sources);
    std::reverse(srcs.begin(), srcs.end());

    archive_entry *entry;

    struct archive *da = archive_write_new();
    archive_write_set_format_zip(da);
    archive_write_open_filename(da, dest.c_str());

    auto shouldSkip = [&](const std::string &entryPath) {
        return std::any_of(exclude.begin(), exclude.end(), [&entryPath](const std::string &toExclude) {
            return stringutils::starts_with(entryPath, toExclude);
        });
    };

    std::vector<std::string> processedPaths;
    for (const std::string &src : srcs) {
        struct archive *sa = archive_read_new();
        archive_read_support_format_all(sa);
        archive_read_support_filter_all(sa);

        if (const int err = archive_read_open_filename(sa, src.c_str(), 10240)) {
            error({"rearchive", "couldn't open '" + src + "': " + std::to_string(err)});
            archive_read_free(sa);
            archive_write_free(da);
            return;
        }

        while (true) {
            long r = archive_read_next_header(sa, &entry);

            if (r == ARCHIVE_EOF) {
                break;
            }

            if (r < ARCHIVE_OK) {
                error({"rearchive", archiveError(sa)});
            }

            if (r < ARCHIVE_WARN) {
                error({"rearchive", archiveError(sa)});
                archive_read_free(sa);
                archive_write_free(da);
                return;
            }

            const char *entryName = archive_entry_pathname(entry);
            if (entryName == nullptr) {
                error({"rearchive", "archive entry has no path"});
                continue;
            }
            std::string entryPath = entryName;
            if (std::find(processedPaths.begin(), processedPaths.end(), entryPath) != processedPaths.end()) {
                continue;
            }

            if (shouldSkip(entryPath)) {
                continue;
            }

            r = archive_write_header(da, entry);

            if (r < ARCHIVE_OK) {
                error({"rearchive", archiveError(da)});
            } else if (archive_entry_size(entry) > 0) {
                r = copy_data(sa, da, false);
                if (r < ARCHIVE_OK) {
                    error({"rearchive", archiveError(sa)});
                }

                if (r < ARCHIVE_WARN) {
                    error({"rearchive", archiveError(sa)});
                    archive_read_free(sa);
                    archive_write_free(da);
                    return;
                }
            }

            r = archive_write_finish_entry(da);
            if (r < ARCHIVE_OK) {
                error({"rearchive", archiveError(da)});
            }

            if (r < ARCHIVE_WARN) {
                error({"rearchive", archiveError(da)});
                archive_read_free(sa);
                archive_write_free(da);
                return;
            }
            processedPaths.push_back(entryPath);
        }

        archive_read_close(sa);
        archive_read_free(sa);
    }

    archive_write_close(da);
    archive_write_free(da);
}

uint64_t FileSystem::now() {
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

std::string FileSystem::getPlatform() {
    const std::string arch = getArch();
    return getOs() + "-" + (arch == "x86_64" ? "amd64" : arch);
}

std::string FileSystem::getOs() {
#if defined(_WIN32)
    return "windows";
#elif defined(__linux__)
    return "linux";
#elif defined(__APPLE__)
    return "macos";
#elif defined(__FreeBSD__)
    return "freebsd";
#elif defined(__OpenBSD__)
    return "openbsd";
#else
    return "unknown";
#endif
}

// Windows - NT version
// macOS   - product version
// others  - kernel release
// empty when unknown
std::string FileSystem::getOsVersion() {
#if defined(_WIN32)
    typedef LONG(WINAPI * RtlGetVersionFn)(OSVERSIONINFOW *);
    const HMODULE ntdll = GetModuleHandleA("ntdll.dll");
    const RtlGetVersionFn rtlGetVersion = ntdll ? reinterpret_cast<RtlGetVersionFn>(GetProcAddress(ntdll, "RtlGetVersion")) : nullptr;
    if (rtlGetVersion == nullptr) {
        return "";
    }
    OSVERSIONINFOW info;
    ZeroMemory(&info, sizeof(info));
    info.dwOSVersionInfoSize = sizeof(info);
    if (rtlGetVersion(&info) != 0) {
        return "";
    }
    return std::to_string(info.dwMajorVersion) + "." + std::to_string(info.dwMinorVersion) + "." + std::to_string(info.dwBuildNumber);
#elif defined(__APPLE__)
    char buffer[64] = {0};
    size_t size = sizeof(buffer);
    if (sysctlbyname("kern.osproductversion", buffer, &size, nullptr, 0) == 0) {
        return buffer;
    }

    size = sizeof(buffer);
    if (sysctlbyname("kern.osrelease", buffer, &size, nullptr, 0) != 0) {
        return "";
    }
    const int darwin = std::atoi(buffer);
    return darwin >= 5 && darwin < 20 ? "10." + std::to_string(darwin - 4) : "";
#else
    struct utsname info;
    if (uname(&info) != 0) {
        return "";
    }
    const std::string release = info.release;
    const size_t end = release.find_first_not_of("0123456789.");
    return release.substr(0, end);
#endif
}

// order matters
std::string FileSystem::getArch() {
// Windows RT 8.1 - investigate whether MinGW can be used instead of MSVC
#if isARM32 // TODO: investigate whether separate v6 and v7 builds needed
    return "arm";
#elif isARM64 // MinGW does not support compiling for Windows ARM64 yet, so we use MSVC
    return "aarch64";
#elif isRISCV
    return "riscv64";
#elif isX86_64
    return "x86_64";
#elif isX86_32
    return "x86_32";
#elif isPPC64
    return "ppc64";
#elif isPPC32
    return "ppc32";
#elif isIA64 // Windows XP 64-bit Edition for Itanium systems, Windows Server 2003 & 2008
    return "ia64";
#else
    return "unknown";
#endif
}
} // namespace core
