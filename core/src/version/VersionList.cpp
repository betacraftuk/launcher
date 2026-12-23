#include "VersionList.hpp"

#include <nlohmann/json.hpp>

#include "../Logger.hpp"
#include "../util/FileSystem.hpp"
#include "../util/HttpCache.hpp"

#ifndef MANIFEST_URL
#define MANIFEST_URL META_URL "/launcher/versions.json"
#endif

namespace core {
std::shared_ptr<VersionList::Manifest> VersionList::_manifestCache;

std::shared_ptr<VersionList::Manifest> VersionList::fetch() {
    std::string body;
    if (!HttpCache::get(MANIFEST_URL, "cache/launcher/versions.json", body)) {
        Logger::log("version", "Failed to fetch version list");
        return _manifestCache;
    }

    nlohmann::json manifestJson;
    try {
        manifestJson = nlohmann::json::parse(body);
    } catch (const nlohmann::json::exception &e) {
        Logger::log("version", "Failed to parse version list: %", {e.what()});
        return _manifestCache;
    }
    const auto manifest = std::make_shared<Manifest>();
    if (manifestJson.contains("latest")) {
        const auto &latest = manifestJson["latest"];
        manifest->release = latest.value("release", "");
        manifest->snapshot = latest.value("snapshot", "");
    }

    if (manifestJson.contains("versions") && manifestJson["versions"].is_array()) {
        for (const auto &group : manifestJson["versions"]) {
            const std::string groupId = group.value("id", "");
            const std::string defaultId = group.value("default", "");
            if (!group.contains("builds") || !group["builds"].is_array()) {
                continue;
            }

            for (auto it = group["builds"].rbegin(); it != group["builds"].rend(); ++it) {
                const auto &build = *it;
                VersionSnippet snippet{
                    build.value("id", ""),
                    build.value("url", ""),
                    build.value("sha1", ""),
                    build.value("releaseTime", group.value("releaseTime", "")),
                    group.value("type", ""),
                    group.value("phase", ""),
                    group.value("protocolVersion", "undefined"),
                    groupId,
                    build.value("id", "") == defaultId
                };
                manifest->versions.push_back(snippet);
            }

            if (group.contains("aliases") && group["aliases"].is_array()) {
                for (const auto &alias : group["aliases"]) {
                    if (alias.is_string()) {
                        manifest->aliases[alias.get<std::string>()] = groupId;
                    }
                }
            }
        }
    }

    std::reverse(manifest->versions.begin(), manifest->versions.end());
    _manifestCache = manifest;
    return _manifestCache;
}

VersionList::VersionSnippet *VersionList::Manifest::get(const std::string &id) {
    if (_manifestCache == nullptr) {
        return nullptr;
    }

    if (this->versions.empty()) {
        return nullptr;
    }

    const std::string buildId = resolve(id);
    const auto it = std::find_if(
        this->versions.begin(), this->versions.end(),
        [&buildId](const VersionSnippet &version) {
            return version.id == buildId;
        }
    );

    if (it == this->versions.end()) {
        return nullptr;
    }

    return &*it;
}

bool VersionList::Manifest::download(const std::string &id, Http::Result &result) {
    const std::string jsonLoc = "versions/" + id + ".json";

    const auto snippet = get(id);

    if (snippet == nullptr || snippet->url.empty()) {
        if (!FileSystem::exists(jsonLoc)) {
            return false;
        }

        // custom json
        return true;
    }

    const std::string url = snippet->url;
    if (!snippet->sha1.empty() && FileSystem::exists(jsonLoc) && FileSystem::getSha1(jsonLoc) == snippet->sha1) {
        return true;
    }

    Http::DownloadOptions options;
    options.sha1 = snippet->sha1;
    options.attempts = 3;
    result = Http::download(url, jsonLoc, options);
    return result.ok();
}

// Build id, group id (usually Mojang id) or an alias, returns the build id
std::string VersionList::Manifest::resolve(const std::string &id) const {
    std::string group = id;
    const auto alias = this->aliases.find(id);
    if (alias != this->aliases.end()) {
        group = alias->second;
    }

    for (const auto &snippet : this->versions) {
        if (snippet.id == id) {
            return id;
        }
    }
    for (const auto &snippet : this->versions) {
        if (snippet.group == group && snippet.isDefault) {
            return snippet.id;
        }
    }
    return "";
}

std::vector<std::string> VersionList::Manifest::getGroupNames(const std::string &id) const {
    std::vector<std::string> names;
    for (const auto &snippet : this->versions) {
        if (snippet.id != id) {
            continue;
        }
        if (!snippet.isDefault) {
            return names;
        }
        if (snippet.group != id) {
            names.push_back(snippet.group);
        }
        for (const auto &alias : this->aliases) {
            if (alias.second == snippet.group) {
                names.push_back(alias.first);
            }
        }
        break;
    }
    return names;
}

bool VersionList::Manifest::has(const std::string &id) {
    return std::find_if(
        this->versions.begin(),
        this->versions.end(),
        [&id](const VersionSnippet &snippet) { return snippet.id == id; }
    ) != this->versions.end();
}

std::map<std::string, VersionList::VersionSnippet> VersionList::Manifest::getVersionsByPVN(const std::string &pvn) const {
    std::map<std::string, VersionSnippet> result;
    for (const auto &snippet : this->versions) {
        if (snippet.pvn == pvn) {
            result.emplace(snippet.id, snippet);
        }
    }
    return result;
}
} // namespace core
