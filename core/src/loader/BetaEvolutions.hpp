#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace core {
// Beta Evolutions is a complete replacement client for Beta 1.7.3, published on the RetroMC Nexus.
// Builds from 2.0.7 on carry their own library list in launcher-manifest.json at the root of the jar.
class BetaEvolutions {
public:
    static const char *const MINECRAFT_VERSION;

    static std::vector<std::string> getVersions();
    static std::string resolve(const std::string &version, nlohmann::json &profile);

private:
    struct Build {
        std::string version;
        std::string url;
        std::string sha1;
        uint64_t size;
    };

    static std::vector<Build> fetchBuilds();
    static std::string applyManifest(const nlohmann::json &manifest, nlohmann::json &profile);
    static std::string getCoordinate(const std::string &path);
    static bool matchesPlatform(const nlohmann::json &entry);
};
} // namespace core
