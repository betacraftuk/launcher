#pragma once

#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "../Game.hpp"

namespace core {
class Loader {
public:
    struct Info {
        std::string uid;
        std::string name;
    };

    enum ComponentRole { LOADER, MAPPINGS, LIBRARY };

    struct Component {
        std::string id;
        std::string name;
        std::string version;
        ComponentRole role;
        bool installed;
    };

    static std::vector<Info> list();
    static std::string getName(const std::string &uid);
    static std::string getMinecraftVersion(const std::string &uid, const std::string &minecraftVersion);
    static std::vector<std::string> getVersions(const std::string &uid, const std::string &minecraftVersion);
    static std::string getRecommended(const std::string &uid, const std::string &requestedVersion);
    static std::string getDisplayVersion(const std::string &minecraftVersion, const std::string &version);
    static std::vector<Component> getComponents(const std::string &uid, const std::string &requestedVersion, std::string version);
    static std::string getLibraryId(const nlohmann::json &lib);

    static std::string prepare(Game::LaunchContext &data);
    static std::string finish(Game::LaunchContext &data);

    static void merge(nlohmann::json &version, const nlohmann::json &profile, bool keepNatives = false);
    static void normalizeLibrariesForge(nlohmann::json &libraries, bool probeRepositories = false);
    static void normalizeLibraries(nlohmann::json &libraries, bool probeRepositories = false);
    static std::string getMavenPath(const std::string &coordinate);
    static std::string getJarModPath(const nlohmann::json &jarMod);
    static std::string getFileCachePath(const nlohmann::json &file);
    static std::string getFilePath(const Game::LaunchContext &data, const nlohmann::json &file);
    static std::string getAutoVersionPath(const std::string &uid, const std::string &minecraftVersion);
    static std::string getProfilePath(const std::string &uid, const std::string &minecraftVersion, const std::string &version);
    static bool fetchJson(const std::string &url, const std::string &cacheFile, nlohmann::json &out);
    static bool download(const std::string &url, const std::string &dest);
    static bool urlExists(const std::string &url);

private:
    static void placeFiles(const Game::LaunchContext &data);
    static std::string resolveProfile(const std::string &uid, const std::string &minecraftVersion, const std::string &version,
        nlohmann::json &profile);
    static std::string getFabricMeta(const std::string &uid);
    static std::string resolveFabric(const std::string &uid, const std::string &minecraftVersion, const std::string &version,
        nlohmann::json &profile);
    static std::string resolveLegacyForge(const std::string &minecraftVersion, const std::string &version, nlohmann::json &profile);
    static std::string resolveHosted(const std::string &uid, const std::string &minecraftVersion, const std::string &version,
        nlohmann::json &profile);
    static nlohmann::json getHostedVersions(const std::string &uid);
    static std::vector<std::string> fetchVersions(const std::string &uid, const std::string &minecraftVersion);
    static bool isLegacyForge(const std::string &minecraftVersion);
    static std::string getNeoForgeMinecraftVersion(const std::string &version);
};
} // namespace core
