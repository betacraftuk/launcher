#include "ComponentList.hpp"

#include <algorithm>
#include <iterator>
#include <regex>

#include "../Logger.hpp"
#include "../util/FileSystem.hpp"
#include "../util/HttpCache.hpp"
#include "../util/JsonUtils.hpp"
#include "../util/StringUtils.hpp"
#include "../version/VersionList.hpp"
#include "CustomComponent.hpp"

#ifndef PATCHES_URL
#define PATCHES_URL META_URL "/launcher/patches.json"
#endif

#ifndef LEGACY_PATCHES_URL
#define LEGACY_PATCHES_URL META_URL "/patches.json"
#endif

namespace core {
ComponentList::MavenName ComponentList::parseMavenName(const nlohmann::json &lib) {
    MavenName result;
    if (!lib.contains("name") || !lib["name"].is_string()) {
        return result;
    }

    std::vector<std::string> parts;
    stringutils::split(lib["name"].get<std::string>(), ':', parts);
    if (parts.size() < 3) {
        return result;
    }

    result.group = parts[0];
    result.artifact = parts[1];
    result.version = parts[2];
    if (parts.size() >= 4) {
        result.classifier = parts[3];
    }
    result.valid = true;
    return result;
}

std::string ComponentList::getLibraryPath(const nlohmann::json &lib) {
    const auto name = parseMavenName(lib);
    if (!name.valid) {
        return "";
    }

    std::string groupPath = name.group;
    std::replace(groupPath.begin(), groupPath.end(), '.', '/');

    std::string path = groupPath + "/" + name.artifact + "/" + name.version + "/" + name.artifact + "-" + name.version;
    if (!name.classifier.empty()) {
        path += "-" + name.classifier;
    }
    path += ".jar";
    return path;
}

bool ComponentList::regexMatches(const std::string &value, const std::string &pattern) {
    try {
        return std::regex_match(value, std::regex(pattern));
    } catch (const std::regex_error &e) {
        Logger::log("component", "Invalid component regex %: %", {pattern, e.what()});
        return false;
    }
}

bool ComponentList::matcherMatches(const std::string &value, const nlohmann::json &matcher) {
    if (matcher.is_string()) {
        return value == matcher.get<std::string>();
    }

    if (!matcher.is_object()) {
        return false;
    }

    if (matcher.contains("exact")) {
        return matcher["exact"].is_string() && value == matcher["exact"].get<std::string>();
    }

    if (matcher.contains("any")) {
        auto candidates = matcher["any"];
        if (!candidates.is_array()) {
            return false;
        }

        for (const auto &candidate : candidates) {
            if (candidate.is_string() && value == candidate.get<std::string>()) {
                return true;
            }
        }

        return false;
    }

    if (matcher.contains("regex")) {
        const auto &regexMatcher = matcher["regex"];
        if (regexMatcher.is_string()) {
            return regexMatches(value, regexMatcher.get<std::string>());
        }

        if (!regexMatcher.is_array()) {
            return false;
        }

        for (const auto &pattern : regexMatcher) {
            if (pattern.is_string() && regexMatches(value, pattern.get<std::string>())) {
                return true;
            }
        }

        return false;
    }

    return false;
}

bool ComponentList::numberMatcherMatches(const int value, const nlohmann::json &matcher) {
    if (!matcher.is_object()) {
        return false;
    }

    if (matcher.contains("min") && matcher["min"].is_number_integer() && value < matcher["min"].get<int>()) {
        return false;
    }
    if (matcher.contains("max") && matcher["max"].is_number_integer() && value > matcher["max"].get<int>()) {
        return false;
    }
    if (matcher.contains("exact") && matcher["exact"].is_number_integer()) {
        return value == matcher["exact"].get<int>();
    }

    return matcher.contains("min") || matcher.contains("max") || matcher.contains("exact");
}

std::string ComponentList::getVersionField(const Game::LaunchContext &data, const std::string &key) {
    if (data.version.contains(key) && data.version[key].is_string()) {
        return data.version[key].get<std::string>();
    }

    if (VersionList::_manifestCache == nullptr || data.instance == nullptr) {
        return "";
    }

    const auto snippet = VersionList::_manifestCache->get(data.version.value("id", data.instance->getVersion()));
    if (snippet == nullptr) {
        return "";
    }

    if (key == "id") {
        return snippet->id;
    }
    if (key == "phase") {
        return snippet->phase;
    }
    if (key == "pvn" || key == "protocolVersion") {
        return snippet->pvn;
    }
    if (key == "type") {
        return snippet->type;
    }
    if (key == "releaseTime") {
        return snippet->releaseTime;
    }
    if (key == "group") {
        return snippet->group;
    }

    return "";
}

bool ComponentList::libraryMatches(const nlohmann::json &lib, const nlohmann::json &match) {
    if (!match.is_object()) {
        return false;
    }

    const auto name = parseMavenName(lib);
    if (!name.valid) {
        return false;
    }

    if (match.contains("group") && !matcherMatches(name.group, match["group"])) {
        return false;
    }
    if (match.contains("artifact") && !matcherMatches(name.artifact, match["artifact"])) {
        return false;
    }
    if (match.contains("version") && !matcherMatches(name.version, match["version"])) {
        return false;
    }
    if (match.contains("classifier") && !matcherMatches(name.classifier, match["classifier"])) {
        return false;
    }

    return true;
}

bool ComponentList::versionMatches(const nlohmann::json &versionRule, const Game::LaunchContext &data) {
    if (!versionRule.is_object()) {
        return false;
    }

    for (const auto &entry : versionRule.items()) {
        const auto actual = getVersionField(data, entry.key());
        if (!matcherMatches(actual, entry.value())) {
            return false;
        }
    }

    return true;
}

std::string ComponentList::resolveLibraryReference(const std::string &reference, const Game::LaunchContext &data) {
    std::vector<std::string> parts;
    stringutils::split(reference, ':', parts);
    if (parts.size() < 2 || !data.version.contains("libraries") || !data.version["libraries"].is_array()) {
        return "";
    }

    for (const auto &lib : data.version["libraries"]) {
        const auto name = parseMavenName(lib);
        if (!name.valid || name.group != parts[0] || name.artifact != parts[1]) {
            continue;
        }

        if (parts.size() >= 3 && name.version != parts[2]) {
            continue;
        }

        const auto path = getLibraryPath(lib);
        if (path.empty()) {
            return "";
        }
        return FileSystem::getLibraryDirectory() + path;
    }

    return "";
}

std::string ComponentList::resolveLibraryReferences(const std::string &value, const Game::LaunchContext &data) {
    const std::string prefix = "${library:";
    std::string result = value;

    size_t start = result.find(prefix);
    while (start != std::string::npos) {
        const size_t end = result.find('}', start);
        if (end == std::string::npos) {
            break;
        }

        const size_t referenceStart = start + prefix.length();
        const auto reference = result.substr(referenceStart, end - referenceStart);
        const auto resolved = resolveLibraryReference(reference, data);
        if (!resolved.empty()) {
            result.replace(start, end - start + 1, resolved);
            start = result.find(prefix, start + resolved.length());
        } else {
            Logger::log("component", "Couldn't resolve component library reference: %", {reference});
            start = result.find(prefix, end + 1);
        }
    }

    return result;
}

nlohmann::json ComponentList::fetch(const bool useCached) {
    static nlohmann::json cached;
    if (useCached && !cached.is_null()) {
        return cached;
    }

    std::string body;
    if (HttpCache::get(PATCHES_URL, "cache/launcher/patches.json", body, 5000) ||
        HttpCache::get(LEGACY_PATCHES_URL, "cache/patches.json", body, 5000)) {
        try {
            cached = nlohmann::json::parse(body);
            return cached;
        } catch (const nlohmann::json::exception &e) {
            Logger::log("component", "Failed to parse cached component list: %", {e.what()});
        }
    }

    nlohmann::json local;
    jsonutils::readFile("components.json", local);
    return local;
}

const nlohmann::json *ComponentList::getComponents(const nlohmann::json &manifest) {
    if (!manifest.is_object()) {
        return nullptr;
    }
    if (manifest.contains("components") && manifest["components"].is_array()) {
        return &manifest["components"];
    }
    if (manifest.contains("patches") && manifest["patches"].is_array()) {
        return &manifest["patches"];
    }
    return nullptr;
}

const nlohmann::json *ComponentList::getOps(const nlohmann::json &component, const Instance &instance) {
    const auto id = component.value("id", "");
    if (component.contains("versions") && component["versions"].is_object()) {
        const auto &versions = component["versions"];
        auto version = instance.getComponentVersion(id);
        if (version.empty() || !versions.contains(version)) {
            version = component.value("latest", "");
        }
        if (versions.contains(version) && versions[version].contains("ops")) {
            return &versions[version]["ops"];
        }
    }

    if (component.contains("ops") && component["ops"].is_array()) {
        return &component["ops"];
    }
    return nullptr;
}

void ComponentList::apply(Game::LaunchContext &data, const std::string &stage, Result &result) {
    const auto manifest = fetch();
    const auto components = getComponents(manifest);
    if (components == nullptr) {
        return;
    }

    for (const auto &component : *components) {
        if (!component.is_object() || component.value("stage", "base") != stage) {
            continue;
        }

        if (!component.contains("ops") && !component.contains("versions")) {
            applyOp(component, data, result);
            continue;
        }

        const auto id = component.value("id", "");
        if (!data.instance->isComponentEnabled(id)) {
            Logger::log("component", "Component % disabled by instance", {id});
            continue;
        }

        if (!shouldApplyComponent(component, data)) {
            continue;
        }

        const auto ops = getOps(component, *data.instance);
        if (ops == nullptr) {
            continue;
        }

        Logger::log("component", "Applying component %", {id});
        for (const auto &op : *ops) {
            applyOp(op, data, result);
        }
    }
}

Game::LaunchContext ComponentList::makeContext(const std::shared_ptr<Instance> &instance, const std::string &minecraftVersion) {
    Game::LaunchContext data;
    data.instance = instance;
    data.version = instance->getVersionJson();
    if (!minecraftVersion.empty() && minecraftVersion != instance->getVersion()) {
        data.version = nlohmann::json::object();
        jsonutils::readFile("versions/" + minecraftVersion + ".json", data.version);
    }
    data.version["id"] = minecraftVersion.empty() ? instance->getVersion() : minecraftVersion;
    data.loaderUid = instance->getLoaderUid();
    data.loaderVersion = instance->getLoaderVersion();
    return data;
}

std::vector<ComponentList::Info> ComponentList::list(const std::shared_ptr<Instance> &instance, const std::string &minecraftVersion) {
    std::vector<Info> result;
    const auto manifest = fetch(true);
    const auto components = getComponents(manifest);
    if (components == nullptr) {
        return result;
    }

    const auto data = makeContext(instance, minecraftVersion);
    for (const auto &component : *components) {
        if (!component.is_object() || !component.contains("name") || !shouldApplyComponent(component, data)) {
            continue;
        }

        Info info;
        info.id = component.value("id", "");
        info.name = component.value("name", info.id);
        info.latest = component.value("latest", "");
        if (component.contains("versions") && component["versions"].is_object()) {
            for (const auto &version : component["versions"].items()) {
                info.versions.push_back(version.key());
            }
            std::sort(info.versions.begin(), info.versions.end(), [](const std::string &a, const std::string &b) {
                return stringutils::version_less(b, a);
            });
        }
        result.push_back(info);
    }
    return result;
}

bool ComponentList::isApplicable(const std::string &id, const std::shared_ptr<Instance> &instance, const std::string &minecraftVersion) {
    const auto manifest = fetch(true);
    const auto components = getComponents(manifest);
    if (components == nullptr) {
        return false;
    }

    const auto data = makeContext(instance, minecraftVersion);
    for (const auto &component : *components) {
        if (component.is_object() && component.value("id", "") == id) {
            return shouldApplyComponent(component, data);
        }
    }
    return false;
}

JavaDefault ComponentList::getRecommendedJava(const std::shared_ptr<Instance> &instance, const std::string &minecraftVersion,
    const std::string &loaderUid, const JavaDefault fallback) {
    int preferred = 0;
    const auto manifest = fetch(true);
    const auto components = getComponents(manifest);
    if (components != nullptr) {
        auto data = makeContext(instance, minecraftVersion);
        data.loaderUid = loaderUid;

        for (const auto &component : *components) {
            if (!component.is_object()
                || !data.instance->isComponentEnabled(component.value("id", ""))
                || !shouldApplyComponent(component, data)) {
                continue;
            }

            const auto ops = getOps(component, *data.instance);
            if (ops == nullptr) {
                continue;
            }

            for (const auto &op : *ops) {
                if (op.is_object() && op.value("op", "") == "javaVersion" && op.contains("value") && op["value"].is_number_integer()) {
                    preferred = op["value"].get<int>();
                }
            }
        }
    }

    const auto customJava = CustomComponent::getRecommendedJava(instance);
    if (customJava > 0) {
        preferred = customJava;
    }

    if (preferred <= 0) {
        return fallback;
    }

    for (const auto def : defaults) {
        if (def >= preferred) {
            return def;
        }
    }

    return defaults.back();
}

bool ComponentList::shouldApplyComponent(const nlohmann::json &component, const Game::LaunchContext &data) {
    if (!component.contains("rules")) {
        return true;
    }

    if (!component["rules"].is_array()) {
        return false;
    }

    std::string action = "disallow";
    for (const auto &rule : component["rules"]) {
        if (!rule.is_object()) {
            continue;
        }

        if (isRuleMet(rule, data)) {
            action = rule.value("action", "allow");
        }
    }

    return action == "allow";
}

bool ComponentList::isRuleMet(const nlohmann::json &rule, const Game::LaunchContext &data) {
    if (rule.contains("version") && !versionMatches(rule["version"], data)) {
        return false;
    }

    if (rule.contains("loader")) {
        const auto &loader = rule["loader"];
        const auto uid = data.loaderUid.empty() ? std::string("none") : data.loaderUid;
        if (loader.contains("uid") && !matcherMatches(uid, loader["uid"])) {
            return false;
        }
        if (loader.contains("version") && !matcherMatches(data.loaderVersion, loader["version"])) {
            return false;
        }
    }

    if (rule.contains("os")) {
        const auto &os = rule["os"];
        if (os.contains("name") && !matcherMatches(FileSystem::getOs(), os["name"])) {
            return false;
        }
        if (os.contains("arch") && !matcherMatches(FileSystem::getArch(), os["arch"])) {
            return false;
        }
    }

    return true;
}

void ComponentList::applyOp(const nlohmann::json &op, Game::LaunchContext &data, Result &result) {
    if (!op.is_object() || !op.contains("op") || !op["op"].is_string()) {
        return;
    }

    const auto opName = op["op"].get<std::string>();
    if (opName == "replaceAssetIndex") {
        if (!op.contains("assetIndex") || !op["assetIndex"].is_object()) {
            return;
        }

        if (op.contains("match")) {
            if (!op["match"].is_object()) {
                return;
            }

            if (op["match"].contains("id") && !matcherMatches(data.assetIndex->id, op["match"]["id"])) {
                return;
            }
        }

        data.version["assetIndex"] = op["assetIndex"];
        data.assetIndex = AssetIndex::load(op["assetIndex"]);
        return;
    }

    if (opName == "addLibrary") {
        if (!op.contains("library") || !op["library"].is_object()) {
            return;
        }

        if (!data.version.contains("libraries") || !data.version["libraries"].is_array()) {
            data.version["libraries"] = nlohmann::json::array();
        }

        data.version["libraries"].push_back(op["library"]);
        return;
    }

    if (opName == "replaceLibrary") {
        if (!op.contains("match") || !op.contains("library") || !op["library"].is_object()) {
            return;
        }

        if (!data.version.contains("libraries") || !data.version["libraries"].is_array()) {
            return;
        }

        bool replaced = false;
        for (auto &lib : data.version["libraries"]) {
            if (!libraryMatches(lib, op["match"])) {
                continue;
            }

            lib = op["library"];
            replaced = true;
        }

        if (!replaced) {
            Logger::log("component", "replaceLibrary matched no libraries: %", {op["match"].dump()});
        }
        return;
    }

    if (opName == "removeLibrary") {
        if (!op.contains("match") || !op["match"].is_object()) {
            return;
        }

        if (!data.version.contains("libraries") || !data.version["libraries"].is_array()) {
            return;
        }

        auto &libraries = data.version["libraries"];
        const auto oldSize = libraries.size();
        libraries.erase(
            std::remove_if(libraries.begin(), libraries.end(), [&](const nlohmann::json &lib) {
                return libraryMatches(lib, op["match"]);
            }),
            libraries.end()
        );

        if (libraries.size() == oldSize) {
            Logger::log("component", "removeLibrary matched no libraries: %", {op["match"].dump()});
        }
        return;
    }

    if (opName == "addJvmArg") {
        if (!op.contains("value") || (!op["value"].is_string() && !op["value"].is_array())) {
            return;
        }

        if (op.contains("match")) {
            if (!op["match"].is_object() || !op["match"].contains("java")) {
                return;
            }

            if (!numberMatcherMatches(data.java->getMajorVersion(), op["match"]["java"])) {
                return;
            }
        }

        if (op.contains("features")) {
            if (!op["features"].is_object()) {
                return;
            }

            if (!Game::featuresMatch(op["features"], data)) {
                return;
            }
        }

        if (op["value"].is_string()) {
            result.jvmArgs.push_back(resolveLibraryReferences(op["value"].get<std::string>(), data));
        } else if (op["value"].is_array()) {
            for (const auto &val : op["value"]) {
                if (!val.is_string()) {
                    continue;
                }

                result.jvmArgs.push_back(resolveLibraryReferences(val.get<std::string>(), data));
            }
        }
        return;
    }

    if (opName == "removeJvmArg") {
        if (!op.contains("value") || !op["value"].is_string()) {
            return;
        }

        const auto value = op["value"].get<std::string>();
        const auto removeNext = op.value("removeNext", false);
        ArgRemoval removal;
        removal.value = value;
        removal.removeNext = removeNext;
        result.jvmArgRemovals.push_back(removal);
        return;
    }

    if (opName == "addGameArg") {
        if (!op.contains("value") || (!op["value"].is_string() && !op["value"].is_array())) {
            return;
        }

        if (op.contains("features")) {
            if (!op["features"].is_object()) {
                return;
            }

            if (!Game::featuresMatch(op["features"], data)) {
                return;
            }
        }

        if (op["value"].is_string()) {
            result.gameArgs.push_back(resolveLibraryReferences(op["value"].get<std::string>(), data));
        } else if (op["value"].is_array()) {
            for (const auto &val : op["value"]) {
                if (!val.is_string()) {
                    continue;
                }

                result.gameArgs.push_back(resolveLibraryReferences(val.get<std::string>(), data));
            }
        }

        return;
    }

    if (opName == "removeGameArg") {
        if (!op.contains("value") || !op["value"].is_string()) {
            return;
        }

        const auto value = op["value"].get<std::string>();
        const auto removeNext = op.value("removeNext", false);
        ArgRemoval removal;
        removal.value = value;
        removal.removeNext = removeNext;
        result.gameArgRemovals.push_back(removal);
        return;
    }

    if (opName == "mainClass") {
        if (!op.contains("value") || !op["value"].is_string()) {
            return;
        }

        if (op.contains("match")) {
            if (!op["match"].is_object() || !op["match"].contains("mainClass")) {
                return;
            }

            const auto currentMainClass = data.version.value("mainClass", "");
            if (!matcherMatches(currentMainClass, op["match"]["mainClass"])) {
                return;
            }
        }

        data.version["mainClass"] = op["value"].get<std::string>();
        return;
    }

    if (opName == "javaVersion") {
        return;
    }

    Logger::log("component", "Unknown component op: %", {opName});
}

void ComponentList::applyArgRemovals(std::vector<std::string> &args, const std::vector<ArgRemoval> &removals) {
    for (const auto &removal : removals) {
        for (auto it = args.begin(); it != args.end();) {
            if (*it != removal.value) {
                ++it;
                continue;
            }

            auto end = std::next(it);
            if (removal.removeNext && end != args.end()) {
                ++end;
            }
            it = args.erase(it, end);
        }
    }
}
} // namespace core
