#include "JavaRepo.hpp"

#include <algorithm>
#include <cstdlib>
#include <fstream>

#include "../Logger.hpp"
#include "../network/Http.hpp"
#include "../util/FileSystem.hpp"
#include "../util/HttpCache.hpp"
#include "../util/JsonUtils.hpp"
#include "../util/StringUtils.hpp"

#ifndef JAVA_REPO_URL
#define JAVA_REPO_URL META_URL "/launcher/java-repo.json"
#endif

namespace core {
std::vector<JavaRepo> JavaRepo::list;
std::atomic<long long> JavaRepo::bytesDownloaded{-1};
std::atomic<long long> JavaRepo::bytesTotal{-1};
std::atomic_bool JavaRepo::downloadCanceled{false};

static void flattenRootDir(const std::string &pathDir) {
    std::vector<FileListEntry> files = FileSystem::getFiles(pathDir);
    if (files.size() != 1 || !files[0].directory) {
        return;
    }

    const fs::path insideDir = files[0].path;
    for (const auto &file : FileSystem::getFiles(insideDir.string())) {
        fs::rename(file.path, fs::path(pathDir) / file.name);
    }
    FileSystem::removeDir(insideDir.string());
}

static std::string getJavaBinaryPath(const std::string &pathDir) {
#ifdef _WIN32
    std::string pathBin = pathDir + "bin/javaw.exe";
    std::replace(pathBin.begin(), pathBin.end(), '\\', '/');
    return pathBin;
#elif defined(__APPLE__)
    const std::string macHomePath = pathDir + "Contents/Home/bin/java";
    if (FileSystem::exists(macHomePath)) {
        return macHomePath;
    }
    return pathDir + "bin/java";
#else
    return pathDir + "bin/java";
#endif
}

JavaRepo::JavaRepo(const nlohmann::json &java, const nlohmann::json &repo) :
    Java(java), resourceUrl(repo.value("url", "")), resourceSha1(repo.value("hash", "")), os(repo.value("os", "unknown")) {
    this->arch = repo.value("arch", "unknown");
    this->minOsVersion = repo.value("min_os_version", "");
    this->maxOsVersion = repo.value("max_os_version", "");
}

void JavaRepo::init(const std::string &pathToBuiltIn) {
    std::string body;
    if (HttpCache::get(JAVA_REPO_URL, "cache/launcher/java-repo.json", body, 3000, 3600)) {
        try {
            if (load(nlohmann::json::parse(body))) {
                return;
            }
        } catch (const nlohmann::json::exception &e) {
            Logger::log("java", "Failed to parse remote Java repo: %", {e.what()});
        }
    }

    Logger::log("java", "Using built-in Java repo");
    nlohmann::json builtIn;
    try {
        jsonutils::readFile(pathToBuiltIn, builtIn);
    } catch (const nlohmann::json::exception &e) {
        Logger::log("java", "Failed to parse built-in Java repo: %", {e.what()});
        return;
    }
    load(builtIn);
}

bool JavaRepo::load(const nlohmann::json &repoJson) {
    if (!repoJson.is_array()) {
        return false;
    }

    std::vector<JavaRepo> entries;
    for (const auto &javaJson : repoJson) {
        if (!javaJson.is_object() || !javaJson.contains("platforms") || !javaJson["platforms"].is_array()) {
            continue;
        }
        for (const auto &platform : javaJson["platforms"]) {
            if (platform.is_object()) {
                entries.push_back(JavaRepo(javaJson, platform));
            }
        }
    }

    if (entries.empty()) {
        return false;
    }

    list = entries;
    Logger::log("init", "Java repo: % entries", {std::to_string(list.size())});
    return true;
}

std::vector<JavaRepo> JavaRepo::getJavaRepo() {
    return list;
}

std::vector<JavaRepo> JavaRepo::getJavaRepoMatchingOS() {
    const std::vector<JavaRepo> total = getJavaRepo();
    const std::string osVersion = FileSystem::getOsVersion();
    std::vector<JavaRepo> matching;

    for (auto &java : total) {
        if (matchOS(java.os, java.arch) && java.matchOSVersion(osVersion)) {
            matching.push_back(java);
        }
    }

    return matching;
}

std::string JavaRepo::getExpectedDownloadPath() const {
    return "java/" + this->fullVersion + "-" + this->arch + "-" + this->vendor + "-" + this->os + "/";
}

std::string JavaRepo::download() const {
    size_t last_slash = this->resourceUrl.find_last_of('/');
    if (last_slash == std::string::npos) {
        Logger::log("java", "No slash at URL for Java (how?): %", {this->resourceUrl});
        return "";
    }
    std::string filename = this->resourceUrl.substr(last_slash + 1);
    std::string path_download = "java/" + filename;

    size_t last_dot = path_download.find_last_of('.');
    if (last_dot == std::string::npos) {
        Logger::log("java", "No dot at URL for Java (how?): %", {this->resourceUrl});
        return "";
    }
    std::string path_dir = this->getExpectedDownloadPath();
    std::string file_extension = path_download.substr(last_dot);

    if (file_extension.empty())
        return "";

    bool existsAlready = FileSystem::exists(path_dir + "Welcome.html");

    Http::DownloadOptions options;
    if (this->resourceSha1 != "TBA") {
        options.sha1 = this->resourceSha1;
    }
    options.attempts = 3;
    options.progress = [](const uint64_t downloaded, const uint64_t total) {
        bytesDownloaded.store(static_cast<long long>(downloaded));
        bytesTotal.store(static_cast<long long>(total));
        return !downloadCanceled.load();
    };
    const Http::Result result = Http::download(this->resourceUrl, path_download, options);

    bytesDownloaded.store(0);
    bytesTotal.store(0);

    if (!result.ok()) {
        if (result.error == Http::Error::CHECKSUM) {
            bytesDownloaded.store(-1);
            bytesTotal.store(-1);
        }
        return "";
    }

    FileSystem::makePath(path_dir, false);
    FileSystem::extract(path_download, path_dir);

    Logger::log("java", "Downloaded Java to %", {path_dir});

    ghc::filesystem::remove(path_download);

    flattenRootDir(path_dir);

    bytesDownloaded.store(-1);
    bytesTotal.store(-1);

    std::string path_bin = getJavaBinaryPath(path_dir);

#if defined(__linux__) || defined(__APPLE__)
    chmod(path_bin.c_str(), 0777);
#endif

    // Only revert if the installation didn't already exist... because otherwise things might take an unexpected turn
    if (downloadCanceled.load() && !existsAlready) {
        FileSystem::removeDir(path_dir);
        return "";
    }

    return path_bin;
}

bool JavaRepo::matchOS(const std::string &name, const std::string &arch) {
    return name == FileSystem::getOs() && arch == FileSystem::getArch();
}

int JavaRepo::compareVersions(const std::string &a, const std::string &b) {
    std::vector<std::string> partsA;
    std::vector<std::string> partsB;
    stringutils::split(a, '.', partsA);
    stringutils::split(b, '.', partsB);

    for (size_t i = 0; i < std::max(partsA.size(), partsB.size()); i++) {
        const int numA = i < partsA.size() ? std::atoi(partsA[i].c_str()) : 0;
        const int numB = i < partsB.size() ? std::atoi(partsB[i].c_str()) : 0;
        if (numA != numB) {
            return numA < numB ? -1 : 1;
        }
    }
    return 0;
}

bool JavaRepo::matchOSVersion(const std::string &version) const {
    if (version.empty()) {
        return true;
    }
    if (!this->minOsVersion.empty() && compareVersions(version, this->minOsVersion) < 0) {
        return false;
    }
    if (!this->maxOsVersion.empty() && compareVersions(version, this->maxOsVersion) > 0) {
        return false;
    }
    return true;
}
} // namespace core
