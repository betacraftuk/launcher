#include "BetaEvolutions.hpp"

#include <algorithm>
#include <cctype>
#include <set>

#include "../Logger.hpp"
#include "../network/Http.hpp"
#include "../util/FileSystem.hpp"
#include "../util/StringUtils.hpp"
#include "Loader.hpp"

#define NEXUS_SEARCH                                                                                                                       \
    "https://repository.johnymuffin.com/service/rest/v1/search?repository=maven-releases&group=org.retromc&name=beta-evolutions-v2"       \
    "&sort=version&direction=desc"
#define MANIFEST_ENTRY "launcher-manifest.json"

namespace core {
const char *const BetaEvolutions::MINECRAFT_VERSION = "b1.7.3";

static const size_t MAX_MANIFEST_BYTES = 4 * 1024 * 1024;
static const int MAX_PAGES = 20;

std::vector<BetaEvolutions::Build> BetaEvolutions::fetchBuilds() {
    std::vector<Build> builds;
    std::string token;

    for (int page = 0; page < MAX_PAGES; page++) {
        nlohmann::json response;
        const auto url = std::string(NEXUS_SEARCH) + (token.empty() ? "" : "&continuationToken=" + token);
        if (!Loader::fetchJson(url, "cache/loaders/betaevolutions-" + std::to_string(page) + ".json", response) || !response.is_object()) {
            break;
        }

        for (const auto &item : response.value("items", nlohmann::json::array())) {
            const auto version = item.value("version", "");
            if (version.empty() || !item.contains("assets")) {
                continue;
            }

            // the plain jar is the client, classified jars are sources and the like
            for (const auto &asset : item["assets"]) {
                const auto maven = asset.value("maven2", nlohmann::json::object());
                if (maven.value("extension", "") != "jar" || !maven.value("classifier", "").empty()) {
                    continue;
                }

                const auto checksum = asset.value("checksum", nlohmann::json::object());
                Build build{version, asset.value("downloadUrl", ""), checksum.value("sha1", ""), asset.value("fileSize", static_cast<uint64_t>(0))};
                if (!build.url.empty() && !build.sha1.empty()) {
                    builds.push_back(build);
                }
                break;
            }
        }

        if (!response.contains("continuationToken") || !response["continuationToken"].is_string()) {
            break;
        }
        token = response["continuationToken"].get<std::string>();
    }

    std::sort(builds.begin(), builds.end(), [](const Build &a, const Build &b) {
        return stringutils::version_less(b.version, a.version);
    });
    return builds;
}

std::vector<std::string> BetaEvolutions::getVersions() {
    std::vector<std::string> versions;
    for (const auto &build : fetchBuilds()) {
        versions.push_back(build.version);
    }
    return versions;
}

// "org/lwjgl/lwjgl/3.4.1/lwjgl-3.4.1-natives-linux.jar" -> "org.lwjgl:lwjgl:3.4.1:natives-linux"
// Empty when the path is not a plain maven layout, since the launcher locates libraries by coordinate.
std::string BetaEvolutions::getCoordinate(const std::string &path) {
    std::vector<std::string> parts;
    stringutils::split(path, '/', parts);
    if (parts.size() < 4 || path.find(':') != std::string::npos || path.find('\\') != std::string::npos) {
        return "";
    }
    for (const auto &part : parts) {
        if (part.empty() || part == "." || part == "..") {
            return "";
        }
    }

    const auto &file = parts[parts.size() - 1];
    const auto &version = parts[parts.size() - 2];
    const auto &artifact = parts[parts.size() - 3];
    const auto stem = artifact + "-" + version;
    if (!stringutils::starts_with(file, stem) || !stringutils::ends_with(file, ".jar")) {
        return "";
    }

    std::string group;
    for (size_t i = 0; i + 3 < parts.size(); i++) {
        group += (i == 0 ? "" : ".") + parts[i];
    }

    auto coordinate = group + ":" + artifact + ":" + version;
    const auto rest = file.substr(stem.size(), file.size() - stem.size() - std::string(".jar").size());
    if (!rest.empty()) {
        if (rest[0] != '-' || rest.size() < 2) {
            return "";
        }
        coordinate += ":" + rest.substr(1);
    }

    return Loader::getMavenPath(coordinate) == path ? coordinate : "";
}

bool BetaEvolutions::matchesPlatform(const nlohmann::json &entry) {
    const auto lower = [](std::string value) {
        std::transform(value.begin(), value.end(), value.begin(), [](unsigned char ch) { return std::tolower(ch); });
        return value;
    };

    const auto os = lower(entry.value("os", ""));
    if (!os.empty()) {
        std::string wanted = os;
        if (os.find("win") != std::string::npos) {
            wanted = "windows";
        } else if (os.find("mac") != std::string::npos || os.find("osx") != std::string::npos) {
            wanted = "macos";
        } else if (os.find("linux") != std::string::npos) {
            wanted = "linux";
        }
        if (wanted != FileSystem::getOs()) {
            return false;
        }
    }

    const auto arch = lower(entry.value("arch", ""));
    if (!arch.empty()) {
        std::string wanted = arch;
        if (arch == "arm64" || arch == "aarch64") {
            wanted = "aarch64";
        } else if (stringutils::starts_with(arch, "arm") || arch == "aarch32") {
            wanted = "arm";
        } else if (arch == "x86" || arch == "x86_32" || (arch.size() == 4 && arch[0] == 'i' && arch.substr(2) == "86")) {
            wanted = "x86_32";
        } else if (arch.find("64") != std::string::npos) {
            wanted = "x86_64";
        }
        if (wanted != FileSystem::getArch()) {
            return false;
        }
    }

    return true;
}

std::string BetaEvolutions::applyManifest(const nlohmann::json &manifest, nlohmann::json &profile) {
    nlohmann::json libraries = nlohmann::json::array();
    std::set<std::string> added;
    bool needsExtraction = false;

    for (const auto &list : {"libraries", "lwjgl", "files"}) {
        if (!manifest.contains(list) || !manifest[list].is_array()) {
            continue;
        }

        for (const auto &entry : manifest[list]) {
            if (!entry.is_object() || !matchesPlatform(entry)) {
                continue;
            }

            const auto path = entry.value("path", "");
            const auto url = entry.value("url", "");
            if (entry.value("extract", false)) {
                // LWJGL 2 style natives, the vanilla version already brings its own set
                needsExtraction = true;
                continue;
            }

            const auto coordinate = getCoordinate(path);
            if (coordinate.empty() || url.empty()) {
                Logger::log("loader", "Skipping Beta Evolutions library with an unusable path: %", {path});
                continue;
            }
            if (!added.insert(coordinate).second) {
                continue;
            }

            nlohmann::json artifact = {{"url", url}, {"path", path}};
            if (!entry.value("sha1", "").empty()) {
                artifact["sha1"] = entry["sha1"];
            }
            libraries.push_back({{"name", coordinate}, {"downloads", {{"artifact", artifact}}}});
        }
    }

    if (!libraries.empty()) {
        profile["libraries"] = libraries;
        if (!needsExtraction) {
            // the build ships its own LWJGL, the vanilla LWJGL 2 set must not share the classpath with it
            profile["removeLibraries"] = {"org.lwjgl.lwjgl:", "net.java.jinput:", "net.java.jutils:"};
        }
    }

    if (!manifest.contains("launch") || !manifest["launch"].is_object()) {
        return "";
    }

    const auto &launch = manifest["launch"];
    if (launch.contains("mainClass") && launch["mainClass"].is_string() && !launch["mainClass"].get<std::string>().empty()) {
        profile["mainClass"] = launch["mainClass"];
    }
    if (launch.contains("jvmArgs") && launch["jvmArgs"].is_array()) {
        for (const auto &argument : launch["jvmArgs"]) {
            if (argument.is_string() && !argument.get<std::string>().empty()) {
                profile["arguments"]["jvm"].push_back(argument);
            }
        }
    }
    if (launch.contains("gameArgs") && launch["gameArgs"].is_array() && !launch["gameArgs"].empty()) {
        std::string arguments;
        for (const auto &argument : launch["gameArgs"]) {
            if (!argument.is_string()) {
                continue;
            }
            auto value = argument.get<std::string>();
            stringutils::replace(value, "${username}", "${auth_player_name}");
            stringutils::replace(value, "${session}", "${auth_access_token}");
            arguments += (arguments.empty() ? "" : " ") + value;
        }
        if (!arguments.empty()) {
            profile["minecraftArguments"] = arguments;
        }
    }
    return "";
}

std::string BetaEvolutions::resolve(const std::string &version, nlohmann::json &profile) {
    const auto builds = fetchBuilds();
    const auto build = std::find_if(builds.begin(), builds.end(), [&version](const Build &candidate) {
        return candidate.version == version;
    });
    if (build == builds.end()) {
        return "could not find Beta Evolutions " + version;
    }

    nlohmann::json jarMod = {{"url", build->url}, {"sha1", build->sha1}};
    if (build->size > 0) {
        jarMod["size"] = build->size;
    }

    // the library list lives inside the client, so it has to be here before the profile can be built
    const auto jar = Loader::getJarModPath(jarMod);
    if (!FileSystem::exists(jar)) {
        FileSystem::makePath(jar, true);
        Http::DownloadOptions options;
        options.sha1 = build->sha1;
        options.size = build->size;
        options.attempts = 3;
        if (!Http::download(build->url, jar, options).ok()) {
            return "could not download Beta Evolutions " + version;
        }
    }

    profile["jarMods"] = nlohmann::json::array({jarMod});
    profile["mainClass"] = "net.minecraft.client.Minecraft";
    profile["minecraftArguments"] = "${auth_player_name} ${auth_access_token}";

    std::string raw;
    if (!FileSystem::readArchiveEntry(jar, MANIFEST_ENTRY, raw)) {
        // builds before 2.0.7 have no manifest and run on the vanilla libraries
        return "";
    }
    if (raw.size() > MAX_MANIFEST_BYTES) {
        return "Beta Evolutions " + version + " has an oversized " MANIFEST_ENTRY;
    }

    try {
        return applyManifest(nlohmann::json::parse(raw), profile);
    } catch (const nlohmann::json::exception &e) {
        Logger::log("loader", "Failed to parse " MANIFEST_ENTRY " from %: %", {jar, e.what()});
        return "Beta Evolutions " + version + " has an unreadable " MANIFEST_ENTRY;
    }
}
} // namespace core
