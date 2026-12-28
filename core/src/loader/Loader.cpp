#include "Loader.hpp"

#include <algorithm>
#include <fstream>
#include <set>

#include "../Logger.hpp"
#include "../network/Http.hpp"
#include "../util/FileSystem.hpp"
#include "../util/HttpCache.hpp"
#include "../util/JsonUtils.hpp"
#include "../util/StringUtils.hpp"
#include "../version/VersionList.hpp"
#include "BetaEvolutions.hpp"
#include "ForgeInstaller.hpp"

#ifndef LOADERS_URL
#define LOADERS_URL META_URL "/launcher/loaders/"
#endif

#define FABRIC_META "https://meta.fabricmc.net/v2/versions/loader/"
#define LEGACY_FABRIC_META "https://meta.legacyfabric.net/v2/versions/loader/"
#define BABRIC_META "https://meta.babric.glass-launcher.net/v2/versions/loader/"
#define ORNITHE_META "https://meta.ornithemc.net/v3/versions/gen2/fabric-loader/"
#define ORNITHE_LIBRARIES "https://meta.ornithemc.net/v3/versions/gen2/libraries/"
#define ORNITHE_INTERMEDIARY "https://meta.ornithemc.net/v3/versions/gen2/intermediary/"
#define FORGE_META "https://files.minecraftforge.net/net/minecraftforge/forge/maven-metadata.json"
#define FORGE_PROMOTIONS "https://files.minecraftforge.net/net/minecraftforge/forge/promotions_slim.json"
#define FORGE_MAVEN "https://maven.minecraftforge.net/net/minecraftforge/forge/"
#define NEOFORGE_META "https://maven.neoforged.net/api/maven/versions/releases/net/neoforged/neoforge"
#define NEOFORGE_MAVEN "https://maven.neoforged.net/releases/net/neoforged/neoforge/"
#define MOJANG_LIBRARIES "https://libraries.minecraft.net/"

namespace core {
std::vector<Loader::Info> Loader::list() {
    return {{"fabric", "Fabric"}, {"legacyfabric", "Legacy Fabric"}, {"babric", "Babric"}, {"ornithe", "Ornithe"}, {"forge", "Forge"},
        {"neoforge", "NeoForge"}, {"risugami", "ModLoader"}, {"betaevolutions", "Beta Evolutions"}};
}

std::string Loader::getFabricMeta(const std::string &uid) {
    if (uid == "fabric") {
        return FABRIC_META;
    }
    if (uid == "legacyfabric") {
        return LEGACY_FABRIC_META;
    }
    if (uid == "babric") {
        return BABRIC_META;
    }
    if (uid == "ornithe") {
        return ORNITHE_META;
    }
    return "";
}

std::string Loader::getName(const std::string &uid) {
    for (const auto &info : list()) {
        if (info.uid == uid) {
            return info.name;
        }
    }
    return uid;
}

bool Loader::fetchJson(const std::string &url, const std::string &cacheFile, nlohmann::json &out) {
    std::string body;
    if (!HttpCache::get(url, cacheFile, body, 5000, 600)) {
        return false;
    }

    try {
        out = nlohmann::json::parse(body);
        return true;
    } catch (const nlohmann::json::exception &e) {
        Logger::log("loader", "Failed to parse %: %", {url, e.what()});
        return false;
    }
}

bool Loader::download(const std::string &url, const std::string &dest) {
    Http::DownloadOptions options;
    options.attempts = 3;
    return Http::download(url, dest, options).ok();
}

bool Loader::urlExists(const std::string &url) {
    return Http::head(url, 5000).status == 200;
}

bool Loader::isLegacyForge(const std::string &minecraftVersion) {
    return stringutils::version_less(minecraftVersion, "1.6");
}

std::string Loader::getNeoForgeMinecraftVersion(const std::string &version) {
    std::vector<std::string> parts;
    stringutils::split(version.substr(0, version.find('-')), '.', parts);
    if (parts.size() < 3 || !stringutils::is_number(parts[0])) {
        return "";
    }

    const int major = std::stoi(parts[0]);
    if (major >= 26) {
        if (parts.size() < 4) {
            return "";
        }
        return parts[0] + "." + parts[1] + (parts[2] == "0" ? "" : "." + parts[2]);
    }
    if (major >= 20) {
        return "1." + parts[0] + (parts[1] == "0" ? "" : "." + parts[1]);
    }
    return "";
}

nlohmann::json Loader::getHostedVersions(const std::string &uid) {
    nlohmann::json manifest;
    if (!fetchJson(LOADERS_URL + uid + ".json", "cache/launcher/loaders/" + uid + ".json", manifest) || !manifest.contains("versions") ||
        !manifest["versions"].is_array()) {
        return nlohmann::json::array();
    }
    return manifest["versions"];
}

std::string Loader::getMinecraftVersion(const std::string &uid, const std::string &minecraftVersion) {
    std::vector<std::string> replaced;
    if (VersionList::_manifestCache != nullptr) {
        replaced = VersionList::_manifestCache->getGroupNames(minecraftVersion);
    }
    if (replaced.empty() || !fetchVersions(uid, minecraftVersion).empty()) {
        return minecraftVersion;
    }
    for (const auto &id : replaced) {
        if (!fetchVersions(uid, id).empty()) {
            return id;
        }
    }
    return minecraftVersion;
}

std::vector<std::string> Loader::getVersions(const std::string &uid, const std::string &minecraftVersion) {
    return fetchVersions(uid, getMinecraftVersion(uid, minecraftVersion));
}

std::vector<std::string> Loader::fetchVersions(const std::string &uid, const std::string &minecraftVersion) {
    std::vector<std::string> versions;
    nlohmann::json manifest;
    const auto fabricMeta = getFabricMeta(uid);

    if (!fabricMeta.empty()) {
        nlohmann::json intermediary;
        if (uid == "ornithe"
            && (
                !fetchJson(ORNITHE_INTERMEDIARY + minecraftVersion, "cache/loaders/ornithe-intermediary-" + minecraftVersion + ".json", intermediary)
                || !intermediary.is_array()
                || intermediary.empty()
            )
        ) {
            return versions;
        }

        if (fetchJson(fabricMeta + minecraftVersion, "cache/loaders/" + uid + "-" + minecraftVersion + ".json", manifest) &&
            manifest.is_array()) {
            for (const auto &entry : manifest) {
                versions.push_back(entry.at("loader").value("version", ""));
            }
        }
    } else if (uid == "forge") {
        // Forge calls some releases "1.4.0" where the manifest says "1.4"
        // thx forge
        if (fetchJson(FORGE_META, "cache/loaders/forge.json", manifest)) {
            const auto key = manifest.contains(minecraftVersion) ? minecraftVersion : minecraftVersion + ".0";
            if (manifest.contains(key)) {
                versions = manifest[key].get<std::vector<std::string>>();
                // Forge 4.0.0 builds are for 1.3.1, but the maven files them under 1.3.2
                // another thx forge
                versions.erase(
                    std::remove_if(
                        versions.begin(), versions.end(),
                        [](const std::string &version) {
                            return stringutils::starts_with(version, "1.3.2-4.0.0.");
                        }
                    ),
                    versions.end()
                );
                std::reverse(versions.begin(), versions.end());
            }
        }
    } else if (uid == "neoforge") {
        if (fetchJson(NEOFORGE_META, "cache/loaders/neoforge.json", manifest) && manifest.contains("versions")) {
            for (const auto &entry : manifest["versions"]) {
                const auto version = entry.get<std::string>();
                if (getNeoForgeMinecraftVersion(version) == minecraftVersion) {
                    versions.push_back(version);
                }
            }
            std::sort(versions.begin(), versions.end(), [](const std::string &a, const std::string &b) {
                return stringutils::version_less(b, a);
            });
        }
    } else if (uid == "betaevolutions") {
        if (minecraftVersion == BetaEvolutions::MINECRAFT_VERSION) {
            versions = BetaEvolutions::getVersions();
        }
    } else {
        for (const auto &entry : getHostedVersions(uid)) {
            if (entry.value("minecraft", "") == minecraftVersion) {
                versions.push_back(entry.value("version", ""));
            }
        }
    }

    return versions;
}

std::string Loader::getRecommended(const std::string &uid, const std::string &requestedVersion) {
    const auto minecraftVersion = getMinecraftVersion(uid, requestedVersion);
    const auto versions = fetchVersions(uid, minecraftVersion);
    if (versions.empty()) {
        return "";
    }

    nlohmann::json manifest;
    const auto fabricMeta = getFabricMeta(uid);
    if (!fabricMeta.empty()) {
        if (fetchJson(fabricMeta + minecraftVersion, "cache/loaders/" + uid + "-" + minecraftVersion + ".json", manifest)) {
            for (const auto &entry : manifest) {
                if (entry.at("loader").value("stable", false)) {
                    return entry.at("loader").value("version", "");
                }
            }
        }
    } else if (uid == "forge") {
        if (fetchJson(FORGE_PROMOTIONS, "cache/loaders/forge-promotions.json", manifest) && manifest.contains("promos")) {
            const auto &promos = manifest["promos"];
            const auto forgeMinecraftVersion = versions.front().substr(0, versions.front().find('-'));
            for (const auto &suffix : {"-recommended", "-latest"}) {
                const auto key = forgeMinecraftVersion + suffix;
                if (!promos.contains(key)) {
                    continue;
                }
                const auto prefix = forgeMinecraftVersion + "-" + promos[key].get<std::string>();
                for (const auto &version : versions) {
                    if (version == prefix || stringutils::starts_with(version, prefix + "-")) {
                        return version;
                    }
                }
            }
        }
    } else if (uid == "neoforge") {
        for (const auto &version : versions) {
            if (version.find("-beta") == std::string::npos) {
                return version;
            }
        }
    } else if (uid != "betaevolutions") {
        for (const auto &entry : getHostedVersions(uid)) {
            if (entry.value("minecraft", "") == minecraftVersion && entry.value("recommended", false)) {
                return entry.value("version", "");
            }
        }
    }

    return versions.front();
}

std::string Loader::getLibraryId(const nlohmann::json &lib) {
    std::vector<std::string> parts;
    stringutils::split(lib.value("name", ""), ':', parts);
    return parts.size() < 2 ? "" : parts[0] + ":" + parts[1];
}

std::string Loader::getAutoVersionPath(const std::string &uid, const std::string &minecraftVersion) {
    return "versions/loaders/" + uid + "-" + minecraftVersion + ".auto";
}

std::vector<Loader::Component> Loader::getComponents(const std::string &uid, const std::string &requestedVersion, std::string version) {
    const auto minecraftVersion = getMinecraftVersion(uid, requestedVersion);
    if (version.empty()) {
        std::ifstream input(getAutoVersionPath(uid, minecraftVersion));
        std::getline(input, version);
    }
    if (version.empty()) {
        version = getRecommended(uid, minecraftVersion);
    }
    if (version.empty()) {
        return {};
    }

    const auto path = getProfilePath(uid, minecraftVersion, version);
    if (getFabricMeta(uid).empty()) {
        // forge profiles come from the installer
        // too heavy to fetch just for initial component display
        return {{uid, getName(uid), version, LOADER, FileSystem::exists(path)}};
    }

    nlohmann::json profile;
    if (!resolveProfile(uid, minecraftVersion, version, profile).empty()) {
        return {};
    }

    std::set<std::string> extraLibraries;
    nlohmann::json ornitheLibraries;
    if (uid == "ornithe") {
        jsonutils::readFile("cache/loaders/ornithe-libraries-" + minecraftVersion + ".json", ornitheLibraries);
    }
    if (ornitheLibraries.is_array()) {
        for (const auto &lib : ornitheLibraries) {
            extraLibraries.insert(getLibraryId(lib));
        }
    }

    std::vector<Component> components;
    for (const auto &lib : profile.value("libraries", nlohmann::json::array())) {
        std::vector<std::string> parts;
        stringutils::split(lib.value("name", ""), ':', parts);
        if (parts.size() < 3) {
            continue;
        }

        const auto id = parts[0] + ":" + parts[1];
        const auto artifact = lib.contains("downloads") ? lib["downloads"].value("artifact", nlohmann::json::object()) : nlohmann::json::object();
        const bool installed = FileSystem::exists(FileSystem::getLibraryDirectory() + artifact.value("path", getMavenPath(lib.value("name", ""))));
        if (id == "net.fabricmc:fabric-loader") {
            components.insert(components.begin(), {id, "Fabric Loader", parts[2], LOADER, installed});
        } else if (parts[1].find("intermediary") != std::string::npos) {
            components.push_back({id, parts[1], parts[2], MAPPINGS, installed});
        } else if (extraLibraries.count(id)) {
            components.push_back({id, parts[1], parts[2], LIBRARY, installed});
        }
    }
    return components;
}

std::string Loader::getDisplayVersion(const std::string &minecraftVersion, const std::string &version) {
    for (const auto &prefix : {minecraftVersion + "-", minecraftVersion + ".0-"}) {
        if (stringutils::starts_with(version, prefix)) {
            return version.substr(prefix.size());
        }
    }
    return version;
}

std::string Loader::getMavenPath(const std::string &coordinate) {
    std::string name = coordinate;
    std::string extension = "jar";
    const auto at = name.find('@');
    if (at != std::string::npos) {
        extension = name.substr(at + 1);
        name = name.substr(0, at);
    }

    std::vector<std::string> parts;
    stringutils::split(name, ':', parts);
    if (parts.size() < 3) {
        return "";
    }

    std::string group = parts[0];
    std::replace(group.begin(), group.end(), '.', '/');
    std::string path = group + "/" + parts[1] + "/" + parts[2] + "/" + parts[1] + "-" + parts[2];
    if (parts.size() >= 4) {
        path += "-" + parts[3];
    }
    return path + "." + extension;
}

std::string Loader::getJarModPath(const nlohmann::json &jarMod) {
    const auto url = jarMod.value("url", "");
    const auto sha1 = jarMod.value("sha1", "");
    std::string name = url.substr(url.find_last_of('/') + 1);
    if (!sha1.empty()) {
        name = sha1.substr(0, 8) + "-" + name;
    }
    return "versions/loaders/jarmods/" + name;
}

std::string Loader::getFileCachePath(const nlohmann::json &file) {
    return "versions/loaders/files/" + getJarModPath(file).substr(std::string("versions/loaders/jarmods/").size());
}

std::string Loader::getFilePath(const Game::LaunchContext &data, const nlohmann::json &file) {
    return data.instance->getGameDirectory() + file.value("path", "");
}

void Loader::placeFiles(const Game::LaunchContext &data) {
    if (!data.loader.contains("files")) {
        return;
    }

    for (const auto &file : data.loader["files"]) {
        const auto cache = getFileCachePath(file);
        const auto dest = getFilePath(data, file);
        if (!FileSystem::exists(cache) || (FileSystem::exists(dest) && FileSystem::getSize(dest) == FileSystem::getSize(cache))) {
            continue;
        }

        FileSystem::makePath(dest, true);
        std::error_code error;
        fs::remove(dest, error);
        fs::create_hard_link(cache, dest, error);
        if (error) {
            FileSystem::copy(cache, dest);
        }
    }
}

std::string Loader::getProfilePath(const std::string &uid, const std::string &minecraftVersion, const std::string &version) {
    return "versions/loaders/" + uid + "-" + minecraftVersion + "-" + version + ".json";
}

void Loader::normalizeLibrariesForge(nlohmann::json &libraries, const bool probeRepositories) {
    // drop Forge's LWJGL, it conflicts with our own
    const auto shouldBeRemoved = [](const nlohmann::json &lib) {
        if (!lib.contains("name")) {
            return false;
        }

        const auto &name = lib["name"].get<std::string>();

        return stringutils::starts_with(name, "org.lwjgl.lwjgl:") ||
                stringutils::starts_with(name, "net.java.jinput:") ||
                stringutils::starts_with(name, "net.java.jutils:");
    };

    for (auto it = libraries.begin(); it != libraries.end(); ) {
        if (shouldBeRemoved(*it)) {
            it = libraries.erase(it);
        } else {
            ++it;
        }
    }

    normalizeLibraries(libraries, probeRepositories);
}

void Loader::normalizeLibraries(nlohmann::json &libraries, const bool probeRepositories) {
    for (auto &lib : libraries) {
        if (lib.contains("downloads") || !lib.contains("name")) {
            continue;
        }

        const auto path = getMavenPath(lib["name"].get<std::string>());
        std::string base = lib.value("url", "");
        if (base.empty()) {
            base = MOJANG_LIBRARIES;
        }
        stringutils::replace(base, "http://files.minecraftforge.net/maven/", "https://maven.minecraftforge.net/");
        if (base.back() != '/') {
            base += "/";
        }

        std::string url = base + path;
        if (probeRepositories && !urlExists(url)) {
            for (const auto &mirror : {"https://maven.minecraftforge.net/", MOJANG_LIBRARIES, "https://repo1.maven.org/maven2/"}) {
                if (urlExists(mirror + path)) {
                    url = mirror + path;
                    break;
                }
            }
        }

        nlohmann::json artifact = {{"url", url}, {"path", path}};
        if (lib.contains("sha1")) {
            artifact["sha1"] = lib["sha1"];
        }
        if (lib.contains("size")) {
            artifact["size"] = lib["size"];
        }
        lib["downloads"]["artifact"] = artifact;
    }
}

static std::string libraryKey(const nlohmann::json &lib, std::string &version) {
    std::vector<std::string> parts;
    stringutils::split(lib.value("name", "").substr(0, lib.value("name", "").find('@')), ':', parts);
    if (parts.size() < 3) {
        return "";
    }
    version = parts[2];
    return parts[0] + ":" + parts[1] + (parts.size() >= 4 ? ":" + parts[3] : "");
}

void Loader::merge(nlohmann::json &version, const nlohmann::json &profile, const bool keepNatives) {
    if (!version.contains("libraries") || !version["libraries"].is_array()) {
        version["libraries"] = nlohmann::json::array();
    }

    auto &libraries = version["libraries"];
    nlohmann::json added = nlohmann::json::array();
    if (profile.contains("libraries")) {
        for (const auto &lib : profile["libraries"]) {
            if (lib.contains("natives") && !keepNatives) {
                continue;
            }

            std::string loaderVersion;
            const auto key = libraryKey(lib, loaderVersion);
            bool keepBase = false;
            if (!key.empty()) {
                for (auto it = libraries.begin(); it != libraries.end();) {
                    std::string baseVersion;
                    if (libraryKey(*it, baseVersion) != key) {
                        ++it;
                        continue;
                    }

                    if (baseVersion == loaderVersion) {
                        keepBase = true;
                        ++it;
                    } else {
                        it = libraries.erase(it);
                    }
                }
            }

            if (!keepBase) {
                added.push_back(lib);
            }
        }
    }
    libraries.insert(libraries.begin(), added.begin(), added.end());

    if (profile.contains("mainJar") && profile["mainJar"].is_object()) {
        version["mainJar"] = profile["mainJar"];
    }

    if (profile.contains("mainClass")) {
        version["mainClass"] = profile["mainClass"];
    }
    if (profile.contains("minecraftArguments")) {
        version["minecraftArguments"] = profile["minecraftArguments"];
    }
    if (profile.contains("logging")) {
        version["logging"] = profile["logging"];
    }
    if (profile.contains("arguments") && profile["arguments"].is_object()) {
        for (const auto &kind : profile["arguments"].items()) {
            auto &target = version["arguments"][kind.key()];
            if (!target.is_array()) {
                target = nlohmann::json::array();
            }

            for (const auto &argument : kind.value()) {
                if (kind.key() == "jvm" && argument.is_object() && std::find(target.begin(), target.end(), argument) != target.end()) {
                    continue;
                }

                target.push_back(argument);
            }
        }
    }
}

std::string Loader::resolveFabric(const std::string &uid, const std::string &minecraftVersion, const std::string &version,
    nlohmann::json &profile) {
    nlohmann::json source;
    const auto url = getFabricMeta(uid) + minecraftVersion + "/" + version + "/profile/json";
    if (!fetchJson(url, "cache/loaders/" + uid + "-profile.json", source) || !source.contains("mainClass")) {
        return "could not fetch " + getName(uid) + " " + version + " for " + minecraftVersion;
    }

    nlohmann::json libraries = source.value("libraries", nlohmann::json::array());
    nlohmann::json extraLibraries;
    if (uid == "ornithe" && fetchJson(ORNITHE_LIBRARIES + minecraftVersion, "cache/loaders/ornithe-libraries-" + minecraftVersion + ".json",
                                extraLibraries) && extraLibraries.is_array()) {
        libraries.insert(libraries.end(), extraLibraries.begin(), extraLibraries.end());
    }

    profile["libraries"] = nlohmann::json::array();
    for (const auto &lib : libraries) {
        if (!stringutils::starts_with(lib.value("name", ""), "org.lwjgl")) {
            profile["libraries"].push_back(lib);
        }
    }
    normalizeLibraries(profile["libraries"]);

    profile["mainClass"] = source["mainClass"];
    if (source.contains("logging")) {
        profile["logging"] = source["logging"];
    }

    if (source.contains("arguments") && source["arguments"].contains("jvm")) {
        for (const auto &argument : source["arguments"]["jvm"]) {
            if (argument.is_string() && stringutils::starts_with(argument.get<std::string>(), "-D") &&
                argument.get<std::string>().find("${") == std::string::npos) {
                profile["arguments"]["jvm"].push_back(argument);
            }
        }
    }
    return "";
}

std::string Loader::resolveLegacyForge(const std::string &minecraftVersion, const std::string &version, nlohmann::json &profile) {
    std::string universal;
    for (const auto &classifier : {"universal.zip", "client.zip"}) {
        const auto url = FORGE_MAVEN + version + "/forge-" + version + "-" + classifier;
        if (urlExists(url)) {
            universal = url;
            break;
        }
    }
    if (universal.empty()) {
        return "could not find Forge " + version + " on the Forge maven";
    }

    nlohmann::json extras;
    fetchJson(std::string(LOADERS_URL) + "forge-legacy.json", "cache/launcher/loaders/forge-legacy.json", extras);
    if (extras.is_object() && extras.contains(minecraftVersion)) {
        profile = extras[minecraftVersion];
    } else {
        Logger::log("loader", "No legacy Forge extras for %, FML may fail to fetch its libraries", {minecraftVersion});
    }

    if (!profile.contains("jarMods")) {
        profile["jarMods"] = nlohmann::json::array();
    }
    profile["jarMods"].push_back(nlohmann::json{{"url", universal}});
    if (profile.contains("libraries")) {
        normalizeLibrariesForge(profile["libraries"]);
    }
    return "";
}

std::string Loader::resolveHosted(const std::string &uid, const std::string &minecraftVersion, const std::string &version,
    nlohmann::json &profile) {
    for (const auto &entry : getHostedVersions(uid)) {
        if (entry.value("minecraft", "") != minecraftVersion || entry.value("version", "") != version) {
            continue;
        }

        profile = entry;
        profile.erase("minecraft");
        profile.erase("version");
        profile.erase("recommended");
        if (profile.contains("libraries")) {
            normalizeLibraries(profile["libraries"]);
        }
        return "";
    }
    return "could not find " + getName(uid) + " " + version + " for " + minecraftVersion;
}

std::string Loader::resolveProfile(const std::string &uid, const std::string &minecraftVersion, const std::string &version,
    nlohmann::json &profile) {
    const auto path = getProfilePath(uid, minecraftVersion, version);
    if (FileSystem::exists(path)) {
        jsonutils::readFile(path, profile);
        return "";
    }

    profile = nlohmann::json::object();
    std::string error;
    if (!getFabricMeta(uid).empty()) {
        error = resolveFabric(uid, minecraftVersion, version, profile);
    } else if (uid == "forge" && isLegacyForge(minecraftVersion)) {
        error = resolveLegacyForge(minecraftVersion, version, profile);
    } else if (uid == "forge") {
        error = ForgeInstaller::resolve(FORGE_MAVEN + version + "/forge-" + version + "-installer.jar", path, profile);
    } else if (uid == "neoforge") {
        error = ForgeInstaller::resolve(NEOFORGE_MAVEN + version + "/neoforge-" + version + "-installer.jar", path, profile);
    } else if (uid == "betaevolutions") {
        error = BetaEvolutions::resolve(version, profile);
    } else {
        error = resolveHosted(uid, minecraftVersion, version, profile);
    }

    if (error.empty()) {
        FileSystem::makePath(path, true);
        jsonutils::writeFile(path, profile);
    }
    return error;
}

std::string Loader::prepare(Game::LaunchContext &data) {
    if (data.loaderUid.empty()) {
        return "";
    }

    const auto minecraftVersion = getMinecraftVersion(data.loaderUid, data.instance->getVersion());
    data.loaderMinecraftVersion = minecraftVersion;
    const bool autoUpdate = data.loaderVersion.empty();
    if (autoUpdate) {
        data.loaderVersion = getRecommended(data.loaderUid, minecraftVersion);
    }
    if (data.loaderVersion.empty()) {
        return "no " + getName(data.loaderUid) + " version is available for " + minecraftVersion;
    }

    Logger::log("loader", "Preparing loader % %", {data.loaderUid, data.loaderVersion});
    const auto error = resolveProfile(data.loaderUid, minecraftVersion, data.loaderVersion, data.loader);
    if (!error.empty()) {
        return error;
    }
    if (autoUpdate) {
        std::ofstream(getAutoVersionPath(data.loaderUid, minecraftVersion)) << data.loaderVersion;
    }

    const auto disabled = data.instance->getDisabledLoaderComponents();
    if (!disabled.empty() && data.loader.contains("libraries")) {
        nlohmann::json libraries = nlohmann::json::array();
        for (const auto &lib : data.loader["libraries"]) {
            if (std::find(disabled.begin(), disabled.end(), getLibraryId(lib)) == disabled.end()) {
                libraries.push_back(lib);
            }
        }
        data.loader["libraries"] = libraries;
    }

    if (data.loader.contains("removeLibraries") && data.version.contains("libraries") && data.version["libraries"].is_array()) {
        auto &libraries = data.version["libraries"];
        for (auto it = libraries.begin(); it != libraries.end();) {
            const auto name = it->value("name", "");
            bool removed = false;
            for (const auto &prefix : data.loader["removeLibraries"]) {
                if (prefix.is_string() && stringutils::starts_with(name, prefix.get<std::string>())) {
                    removed = true;
                    break;
                }
            }
            it = removed ? libraries.erase(it) : it + 1;
        }
    }

    merge(data.version, data.loader);

    // TODO:
    //      Fabric's applet launcher expects named arguments where vanilla Minecraft.main takes positional ones
    //      LegacyFix bug?
    const std::string positional = "${auth_player_name} ${auth_session}";
    auto minecraftArguments = data.version.value("minecraftArguments", "");
    if (!getFabricMeta(data.loaderUid).empty() && stringutils::starts_with(minecraftArguments, positional)) {
        minecraftArguments.replace(0, positional.size(), "--username ${auth_player_name} --session ${auth_session}");
        data.version["minecraftArguments"] = minecraftArguments;
    }
    return "";
}

std::string Loader::finish(Game::LaunchContext &data) {
    if (!data.loader.is_object()) {
        return "";
    }

    placeFiles(data);
    if (!data.loader.contains("processors")) {
        return "";
    }

    const auto stamp = getProfilePath(data.loaderUid, data.loaderMinecraftVersion, data.loaderVersion) + ".done";
    if (FileSystem::exists(stamp)) {
        return "";
    }

    const auto error = ForgeInstaller::runProcessors(data);
    if (error.empty()) {
        FileSystem::create(stamp, "");
    }
    return error;
}
} // namespace core
