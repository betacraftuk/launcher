#pragma once

#include "account/Account.hpp"
#include "instance/Instance.hpp"
#include "network/Http.hpp"
#include "version/AssetIndex.hpp"

namespace core {
class Game {
public:
    struct Progress {
        uint32_t processedObjects;
        uint32_t totalObjects;
        uint64_t processedBytes;
        uint64_t totalBytes;
    };

    struct LaunchContext {
        bool initialized = false;
        std::shared_ptr<Instance> instance;
        std::shared_ptr<AssetIndex> assetIndex;
        std::shared_ptr<Account> account;
        std::shared_ptr<Java> java;
        nlohmann::json version; // TODO remove
        nlohmann::json loader;
        std::string loaderUid;
        std::string loaderVersion;
        std::string loaderMinecraftVersion;
        std::vector<std::string> jvmArgs;
        std::string clientJar;
        std::string serverIp;
        std::string serverPort;
        std::string nativesPath;
    };

    struct Downloadable {
        std::string url;
        std::string sha1;
        std::string destination;
        uint64_t size;
    };

    struct Extractable {
        std::string file;
        std::vector<std::string> exclude;
    };

    static Progress progress;
    static std::function<void()> progressCallback;

    static std::vector<Downloadable> toDownload;
    static std::vector<Extractable> toExtract;

    static bool featuresMatch(const nlohmann::json &features, const LaunchContext &context);

    static void setProgressCallback(const std::function<void()> &callback);
    static Progress getProgressSnapshot();
    static std::vector<std::string> prepareRunCommand(
        const std::shared_ptr<Instance> &instance, const std::string &server_ip, const std::string &server_port);
    static std::string getBaseJar(const std::shared_ptr<Instance> &instance, const nlohmann::json &version);

private:
    static void assembleClientJar(LaunchContext &data);
    static void clearNatives(const std::string &instanceDir);
    static void queueExtract(const std::string &file, const std::vector<std::string> &exclude);
    static void extractQueued(const std::string &nativesPath);
    static void queueDownload(const std::string &url, const std::string &dest, uint64_t size);
    static void queueDownload(const std::string &url, const std::string &dest, uint64_t size, const std::string &sha1);
    static bool isDownloaded(const Downloadable &item);
    static std::vector<Downloadable> collectPending();
    static bool downloadParallel(Http::Result &failure);
    static bool downloadItem(const Downloadable &item, Http::Result &result);
    static void queueClient(const LaunchContext &context);
    static void queueLoaderFiles(const LaunchContext &context);

    static bool isRuleMet(const nlohmann::json &rule, const LaunchContext &data);
    static bool shouldApply(const nlohmann::json &rules, const LaunchContext &data);
    static std::string getLibraryPath(const nlohmann::json &lib);
    static std::string getAssetsPath();
    static std::string compileClasspath(const LaunchContext &data);
    static void fillVariables(std::string &input, const LaunchContext &data);
    static std::string getNativeLibraryName(const nlohmann::json &map);
    static void queueLib(const nlohmann::json &lib);
    static void queueLibs(const LaunchContext &data);
    static void queueAssets(const AssetIndex &assetIndex);
    static void mapResources(const LaunchContext &data);
    static void cleanMappedResources(const LaunchContext &data);
    static void queueLogConfig(LaunchContext &context);
    static void appendMatchingArguments(const LaunchContext &data, const nlohmann::json &rules, std::vector<std::string> &gameArgs);
};
} // namespace core
