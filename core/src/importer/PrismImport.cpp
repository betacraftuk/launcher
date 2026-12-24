#include "PrismImport.hpp"

#include <algorithm>
#include <fstream>
#include <sstream>
#include <stdexcept>

#include "../Logger.hpp"
#include "../java/JavaList.hpp"
#include "../loader/Loader.hpp"
#include "../util/FileSystem.hpp"
#include "../util/StringUtils.hpp"
#include "../version/VersionList.hpp"
#include "PrismInstallation.hpp"
#include "PrismSource.hpp"

namespace core {
const std::map<std::string, std::string> PrismImport::versionIds{
    {"1.19_deep_dark_experimental_snapshot-1", "1.19-exp1"},
    {"1.18_experimental-snapshot-7", "1.18-exp7"},
    {"1.18_experimental-snapshot-6", "1.18-exp6"},
    {"1.18_experimental-snapshot-5", "1.18-exp5"},
    {"1.18_experimental-snapshot-4", "1.18-exp4"},
    {"1.18_experimental-snapshot-3", "1.18-exp3"},
    {"1.18_experimental-snapshot-2", "1.18-exp2"},
    {"1.18_experimental-snapshot-1", "1.18-exp1"},
    {"1.16_combat-6", "combat8c"},
    {"1.16_combat-5", "combat8b"},
    {"1.16_combat-4", "combat8"},
    {"1.16_combat-3", "combat7c"},
    {"1.16_combat-2", "combat7b"},
    {"1.16_combat-1", "combat7"},
    {"1.16_combat-0", "combat6"},
    {"1.15_combat-6", "combat5"},
    {"1.15_combat-1", "combat4"},
    {"1.14_combat-3", "combat3"},
    {"1.14_combat-0", "combat2"},
    {"1.14_combat-212796", "combat1"},
    {"1.2", "1.2-pre"},
    {"b1.8-pre1-2", "b1.8-pre1-091358"},
    {"b1.2_02", "b1.2_02-launcher"},
    {"a1.2.0", "a1.2.0_02-launcher"},
    {"a1.1.0", "a1.1.0-101847-launcher"},
    {"a1.0.14", "a1.0.14-1659-launcher"},
    {"a1.0.4", "a1.0.4-launcher"},
    {"c0.0.13a_03", "c0.0.13a_03-renew"}
};

bool PrismImport::canImport(const std::string &file) {
    return PrismSource(file).isValid();
}

std::string PrismImport::unescape(const std::string &value) {
    std::string input = value;
    if (input.size() >= 2 && input.front() == '"' && input.back() == '"') {
        input = input.substr(1, input.size() - 2);
    }

    std::string output;
    for (size_t i = 0; i < input.size(); i++) {
        if (input[i] != '\\' || i + 1 == input.size()) {
            output += input[i];
            continue;
        }
        switch (input[++i]) {
            case 'n': output += '\n'; break;
            case 't': output += '\t'; break;
            case 'r': output += '\r'; break;
            default: output += input[i]; break;
        }
    }
    return output;
}

std::map<std::string, std::string> PrismImport::parseConfig(const std::string &text) {
    std::map<std::string, std::string> config;
    std::istringstream stream(text);
    std::string line;
    std::string section;

    const auto trim = [](const std::string &value) {
        const auto begin = value.find_first_not_of(" \t\r");
        const auto end = value.find_last_not_of(" \t\r");
        return begin == std::string::npos ? std::string() : value.substr(begin, end - begin + 1);
    };

    while (std::getline(stream, line)) {
        line = trim(line);
        if (line.empty() || line[0] == ';' || line[0] == '#') {
            continue;
        }
        if (line.front() == '[' && line.back() == ']') {
            section = line.substr(1, line.size() - 2);
            continue;
        }
        if (!section.empty() && section != "General") {
            continue;
        }

        const auto separator = line.find('=');
        if (separator == std::string::npos) {
            continue;
        }
        config[trim(line.substr(0, separator))] = unescape(trim(line.substr(separator + 1)));
    }
    return config;
}

std::string PrismImport::resolveMinecraftVersion(const std::string &id) {
    if (VersionList::_manifestCache == nullptr) {
        VersionList::fetch();
    }
    if (VersionList::_manifestCache == nullptr) {
        return "";
    }

    std::string mapped = id;
    const std::string unobfuscated = "_unobfuscated";
    const auto known = versionIds.find(id);
    if (known != versionIds.end()) {
        mapped = known->second;
    } else if (stringutils::ends_with(id, unobfuscated)) {
        mapped = id.substr(0, id.size() - unobfuscated.size()) + "-unobf";
    }

    const auto resolved = VersionList::_manifestCache->resolve(mapped);
    return resolved.empty() ? VersionList::_manifestCache->resolve(id) : resolved;
}

std::string PrismImport::getMinecraftVersion(const nlohmann::json &pack) {
    if (!pack.contains("components") || !pack["components"].is_array()) {
        return "";
    }

    std::string version;
    for (const auto &component : pack["components"]) {
        if (component.value("uid", "") == "net.minecraft") {
            version = component.value("version", "");
        }
    }
    return version;
}

bool PrismImport::readPatch(const PrismSource &source, const std::string &uid, std::string &text) {
    return source.read("patches/" + uid + ".json", text);
}

bool PrismImport::isLoaderComponent(const std::string &uid) {
    return uid == "net.minecraft" || uid == "org.lwjgl" || uid == "org.lwjgl3" || uid == "net.minecraftforge" || uid == "net.neoforged"
        || stringutils::starts_with(uid, "net.fabricmc.") || stringutils::starts_with(uid, "net.legacyfabric.")
        || stringutils::starts_with(uid, "net.ornithemc.") || uid.find("babric") != std::string::npos;
}

std::string PrismImport::getFabricFamily(const PrismSource &source, const nlohmann::json &components) {
    std::string haystack;
    for (const auto &component : components) {
        const auto uid = component.value("uid", "");
        if (uid == "net.minecraft" || stringutils::starts_with(uid, "org.lwjgl")) {
            continue;
        }

        std::string patch;
        readPatch(source, uid, patch);
        haystack += uid + " " + component.value("cachedName", "") + " " + patch + " ";
    }
    std::transform(haystack.begin(), haystack.end(), haystack.begin(), ::tolower);

    if (haystack.find("ornithe") != std::string::npos) {
        return "ornithe";
    }
    if (haystack.find("babric") != std::string::npos) {
        return "babric";
    }
    if (haystack.find("legacyfabric") != std::string::npos || haystack.find("legacy fabric") != std::string::npos) {
        return "legacyfabric";
    }
    return "fabric";
}

std::string PrismImport::resolveLoaderVersion(const std::string &uid, const std::string &minecraftVersion, const std::string &version) {
    for (const auto &candidate : Loader::getVersions(uid, minecraftVersion)) {
        if (candidate == version || stringutils::ends_with(candidate, "-" + version)
            || candidate.find("-" + version + "-") != std::string::npos) {
            return candidate;
        }
    }
    return "";
}

void PrismImport::applyConfig(Instance &instance, const std::map<std::string, std::string> &config) {
    const auto get = [&config](const std::string &key) {
        const auto it = config.find(key);
        return it == config.end() ? std::string() : it->second;
    };
    const auto getInt = [&get](const std::string &key, const int fallback) {
        try {
            return std::stoi(get(key));
        } catch (const std::exception &) {
            return fallback;
        }
    };

    if (get("OverrideMemory") == "true") {
        const auto maxMemory = getInt("MaxMemAlloc", instance.getMaxMemory());
        instance.setMaxMemory(maxMemory);
        instance.setMinMemory(std::min(getInt("MinMemAlloc", instance.getMinMemory()), maxMemory));
    }
    if (get("OverrideJavaArgs") == "true") {
        instance.setJvmArguments(get("JvmArgs"));
    }
    if (get("OverrideWindow") == "true") {
        instance.setWidth(getInt("MinecraftWinWidth", instance.getWidth()));
        instance.setHeight(getInt("MinecraftWinHeight", instance.getHeight()));
        instance.setMaximized(get("LaunchMaximized") == "true");
    }
    if (get("JoinServerOnLaunch") == "true" && !get("JoinServerOnLaunchAddress").empty()) {
        const auto address = get("JoinServerOnLaunchAddress");
        const auto separator = address.rfind(':');
        instance.setJoinServer(true);
        instance.setServerIp(address.substr(0, separator));
        instance.setServerPort(separator == std::string::npos ? "" : address.substr(separator + 1));
    }

    try {
        instance.addTotalPlayTime(std::stoull(get("totalTimePlayed")));
    } catch (const std::exception &) {
    }
}

bool PrismImport::isLegacyFix(const std::string &value) {
    std::string lower = value;
    std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);
    return lower.find("legacyfix") != std::string::npos;
}

std::string PrismImport::findLegacyFixJar(const PrismSource &source) {
    for (const auto &entry : source.list("libraries")) {
        if (stringutils::ends_with(entry, ".jar") && isLegacyFix(fs::path(entry).filename().string())) {
            return entry;
        }
    }
    return "";
}

std::string PrismImport::removeLegacyFixAgent(Instance &instance) {
    std::string agentPath;
    std::vector<std::string> args;
    for (const auto &arg : instance.getJvmArguments()) {
        if (!stringutils::starts_with(arg, "-javaagent:") || !isLegacyFix(arg)) {
            args.push_back(arg);
            continue;
        }

        agentPath = arg.substr(std::string("-javaagent:").size());
        agentPath.erase(std::remove(agentPath.begin(), agentPath.end(), '"'), agentPath.end());
        std::string lower = agentPath;
        std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);
        const auto jarEnd = lower.rfind(".jar");
        if (jarEnd != std::string::npos) {
            agentPath = agentPath.substr(0, jarEnd + 4);
        }
    }
    setJvmArguments(instance, args);
    return agentPath;
}

void PrismImport::setJvmArguments(Instance &instance, const std::vector<std::string> &args) {
    bool newlines = instance.usesNewlinesInArgs();
    for (const auto &arg : args) {
        newlines = newlines || arg.find(' ') != std::string::npos;
    }

    std::string joined;
    for (const auto &arg : args) {
        if (arg.empty()) {
            continue;
        }

        if (!joined.empty()) {
            joined += newlines ? '\n' : ' ';
        }
        joined += arg;
    }
    instance.setUsesNewlinesInArgs(newlines);
    instance.setJvmArguments(joined);
}

void PrismImport::importLegacyFix(Instance &instance, const PrismSource &source, const std::string &jarEntry, const std::string &agentPath) {
    std::string contents;
    std::string filename;
    const auto localAgent = agentPath.empty() || fs::path(agentPath).is_absolute() ? agentPath : instance.getGameDirectory() + agentPath;
    if (!jarEntry.empty() && source.read(jarEntry, contents)) {
        filename = fs::path(jarEntry).filename().string();
    } else if (!localAgent.empty() && PrismSource::readFile(localAgent, contents)) {
        filename = fs::path(localAgent).filename().string();
    }

    if (contents.empty()) {
        Logger::log("import", "Replacing imported LF");
        return;
    }

    const auto directory = instance.getDirectory() + "agents/";
    const auto target = directory + filename;
    FileSystem::makePath(target, true);
    {
        std::ofstream output(target, std::ios::binary);
        output << contents;
    }

    std::string version;
    FileSystem::readArchiveEntry(target, "version.txt", version);
    const auto begin = version.find_first_not_of(" \t\r\nv");
    version = begin == std::string::npos ? std::string() : version.substr(begin);
    if (!stringutils::starts_with(version, "2.0")) {
        Logger::log("import", "Replacing imported LF '%'", {version});
        fs::remove_all(directory);
        return;
    }

    Logger::log("import", "Keeping imported LF '%'", {version});
    instance.setComponentEnabled("legacyfix", false);
    auto args = instance.getJvmArguments();
    args.push_back("-javaagent:" + FileSystem::getAbsolutePath(target));
    setJvmArguments(instance, args);
}

void PrismImport::applyJava(Instance &instance, const std::string &path) {
    auto java = JavaList::getByPath(path);
    if (java == nullptr) {
        java = JavaList::add(path);
        JavaList::update();
    }

    if (java != nullptr && java->getArch() == FileSystem::getArch()) {
        instance.setJava(java.get());
    }
}

bool PrismImport::hasLocalFiles(const nlohmann::json &patch) {
    if (patch.contains("+agents")) {
        return true;
    }

    for (const auto &key : {"libraries", "+libraries"}) {
        if (!patch.contains(key) || !patch[key].is_array()) {
            continue;
        }

        for (const auto &library : patch[key]) {
            if (library.value("MMC-hint", "") == "local") {
                return true;
            }
        }
    }
    return false;
}

bool PrismImport::importJar(const PrismSource &source, const nlohmann::json &data, Instance::Jar &jar, const std::string &directory) {
    const auto filename = data.value("MMC-filename", "");
    const std::string folder = jar.type == Instance::CUSTOM ? "libraries/" : "jarmods/";
    std::string contents;
    if (filename.empty() || !source.read(folder + filename, contents)) {
        return false;
    }

    jar.uid = fs::path(filename).stem().string();
    jar.name = data.value("MMC-displayname", jar.name);
    if (jar.name.empty()) {
        jar.name = jar.uid;
    }

    const auto target = jar.getPath(directory);
    FileSystem::makePath(target, true);
    std::ofstream output(target, std::ios::binary);
    output << contents;
    return output.good();
}

ImportResult PrismImport::importFiles(const std::string &file, const PrismInstallation *installation) {
    ImportResult result;

    const PrismSource source(file);
    std::string configText;
    std::string packText;
    if (!source.isValid() || !source.read("instance.cfg", configText) || !source.read("mmc-pack.json", packText)) {
        result.error = ImportResult::UNSUPPORTED_FORMAT;
        return result;
    }

    nlohmann::json pack;
    try {
        pack = nlohmann::json::parse(packText);
        result.minecraftVersion = getMinecraftVersion(pack);
    } catch (const nlohmann::json::exception &) {
        result.error = ImportResult::UNSUPPORTED_FORMAT;
        return result;
    }
    if (!pack.contains("components") || !pack["components"].is_array()) {
        result.error = ImportResult::UNSUPPORTED_FORMAT;
        return result;
    }

    const auto minecraftVersion = resolveMinecraftVersion(result.minecraftVersion);
    if (minecraftVersion.empty()) {
        result.error = ImportResult::UNKNOWN_VERSION;
        return result;
    }

    auto config = parseConfig(configText);
    if (installation != nullptr) {
        installation->applyDefaults(config);
    }

    const auto name = config["name"].empty() ? source.getName() : config["name"];
    Instance instance(name, "", minecraftVersion);
    applyConfig(instance, config);
    try {
        instance.create();
    } catch (const std::exception &) {
        result.error = ImportResult::FAILED;
        return result;
    }

    try {
        importContents(instance, source, pack["components"], config, installation, result);
    } catch (const std::exception &e) {
        Logger::log("import", "Failed to import '%': %", {file, e.what()});
        FileSystem::removeDir(instance.getDirectory());
        result.error = ImportResult::FAILED;
        return result;
    }

    for (const auto &component : result.unsupportedComponents) {
        Logger::log("import", "Skipped unsupported component '%' while importing '%'", {component, file});
    }

    if (!result.missingLoaderVersion.empty()) {
        Logger::log("import", "Loader version % not found while importing '%'", {result.missingLoaderVersion, file});
    }

    Logger::log("import", "Imported '%' to '%' (Minecraft % -> %)",
        {file, instance.getPath(), result.minecraftVersion, minecraftVersion});
    result.instancePath = instance.getPath();
    return result;
}

void PrismImport::importContents(Instance &instance, const PrismSource &source, const nlohmann::json &components,
    std::map<std::string, std::string> &config, const PrismInstallation *installation, ImportResult &result) {
    const auto directory = instance.getDirectory();
    const auto minecraftVersion = instance.getVersion();

    std::vector<Instance::Jar> jars;
    std::vector<Instance::CustomComponent> customComponents;
    bool hasLegacyFix = false;
    for (const auto &component : components) {
        const auto uid = component.value("uid", "");
        const bool enabled = !component.value("disabled", false);

        if (uid == "net.minecraftforge" || uid == "net.neoforged" || uid == "net.fabricmc.fabric-loader") {
            if (!enabled) {
                continue;
            }

            const auto loaderUid = uid == "net.minecraftforge" ? "forge" : uid == "net.neoforged" ? "neoforge" : getFabricFamily(source, components);
            const auto version = component.value("version", "");
            const auto resolved = resolveLoaderVersion(loaderUid, minecraftVersion, version);
            if (resolved.empty()) {
                result.missingLoaderVersion = version;
            }
            instance.setLoader(loaderUid, resolved);
            continue;
        }
        const bool isBaseComponent = uid == "net.minecraft" || uid == "org.lwjgl" || uid == "org.lwjgl3";
        if (isLoaderComponent(uid) && !isBaseComponent) {
            continue;
        }

        std::string patchText;
        nlohmann::json patch;
        const bool hasPatch = readPatch(source, uid, patchText);
        if (isBaseComponent && !hasPatch) {
            continue;
        }

        if (isLegacyFix(uid + " " + component.value("cachedName", "") + " " + patchText)) {
            hasLegacyFix = true;
            continue;
        }

        if (!hasPatch) {
            result.unsupportedComponents.push_back(component.value("cachedName", uid));
            continue;
        }
        try {
            patch = nlohmann::json::parse(patchText);
        } catch (const nlohmann::json::exception &) {
            result.unsupportedComponents.push_back(component.value("cachedName", uid));
            continue;
        }

        if (patch.contains("jarMods") && patch["jarMods"].is_array()) {
            for (const auto &jarMod : patch["jarMods"]) {
                Instance::Jar jar{};
                jar.name = patch.value("name", "");
                jar.type = Instance::MOD;
                jar.active = enabled;
                if (!importJar(source, jarMod, jar, directory)) {
                    result.unsupportedComponents.push_back(patch.value("name", uid));
                    continue;
                }

                jars.push_back(jar);
            }
            continue;
        }

        if (patch.contains("mainJar") && patch["mainJar"].value("MMC-hint", "") == "local") {
            Instance::Jar jar{};
            jar.name = patch.value("name", "");
            jar.type = Instance::CUSTOM;
            jar.active = enabled;
            if (importJar(source, patch["mainJar"], jar, directory)) {
                jars.push_back(jar);
            } else {
                result.unsupportedComponents.push_back(patch.value("name", uid));
            }
            continue;
        }

        if (hasLocalFiles(patch)) {
            result.unsupportedComponents.push_back(patch.value("name", uid));
            continue;
        }

        const auto componentFile = uid + ".json";
        FileSystem::makePath(instance.getCustomComponentsDirectory() + componentFile, true);
        std::ofstream output(instance.getCustomComponentsDirectory() + componentFile, std::ios::binary);
        output << patchText;
        customComponents.push_back({componentFile, enabled});
    }

    const auto prefersMinecraft = installation != nullptr && installation->isPrism() && source.hasDirectory("minecraft");
    const auto hasDotMinecraft = source.hasDirectory(".minecraft") && !prefersMinecraft;
    auto gameDirectory = instance.getGameDirectory();
    gameDirectory.pop_back();
    FileSystem::makePath(gameDirectory);
    if (!source.extract(hasDotMinecraft ? ".minecraft" : "minecraft", gameDirectory)) {
        throw std::runtime_error("couldn't copy the game directory");
    }

    const auto iconKey = config["iconKey"];
    std::string icon;
    const auto hasIcon = installation != nullptr
        ? PrismSource::readFile(installation->getIcon(iconKey), icon)
        : !iconKey.empty() && source.read(iconKey + ".png", icon);
    if (hasIcon) {
        std::ofstream output(directory + "instance_icon.png", std::ios::binary);
        output << icon;
    }

    const auto javaPath = installation != nullptr ? installation->getJava(config) : std::string();
    if (!javaPath.empty()) {
        applyJava(instance, javaPath);
    }

    const auto agentPath = removeLegacyFixAgent(instance);
    if (hasLegacyFix || !agentPath.empty()) {
        importLegacyFix(instance, source, findLegacyFixJar(source), agentPath);
    }

    instance.setJars(jars);
    instance.setCustomComponents(customComponents);
    instance.update();
}
} // namespace core
