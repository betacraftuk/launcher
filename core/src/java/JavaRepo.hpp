#pragma once

#include <atomic>

#include <nlohmann/json.hpp>

#include "Java.hpp"

namespace core {
class JavaRepo : public Java {
public:
    JavaRepo(const nlohmann::json &java, const nlohmann::json &repo);

    static void init() { init("java/java_repo.json"); }
    static void init(const std::string &pathToBuiltIn);

    std::string download() const;
    std::string getUrl() const { return this->resourceUrl; }
    std::string getExpectedDownloadPath() const;

    static std::vector<JavaRepo> getJavaRepoMatchingOS();
    static std::vector<JavaRepo> getJavaRepo();

    static int compareVersions(const std::string &a, const std::string &b);

private:
    static bool load(const nlohmann::json &repoJson);
    static bool matchOS(const std::string &name, const std::string &arch);
    bool matchOSVersion(const std::string &version) const;

    std::string resourceUrl;
    std::string resourceSha1;
    std::string os;
    std::string minOsVersion;
    std::string maxOsVersion;

public:
    static std::atomic<long long> bytesDownloaded;
    static std::atomic<long long> bytesTotal;
    static std::atomic_bool downloadCanceled;

private:
    static std::vector<JavaRepo> list;
};
} // namespace core
