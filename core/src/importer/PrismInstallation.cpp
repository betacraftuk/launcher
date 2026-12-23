#include "PrismInstallation.hpp"

#include <algorithm>

#include <nlohmann/json.hpp>

#include "../Logger.hpp"
#include "../util/FileSystem.hpp"
#include "../util/JsonUtils.hpp"
#include "../util/StringUtils.hpp"
#include "PrismImport.hpp"
#include "PrismSource.hpp"

namespace core {
PrismInstallation::PrismInstallation(const std::string &configPath) :
    configPath(configPath), root(fs::path(configPath).parent_path().string()) {
    std::string text;
    if (PrismSource::readFile(configPath, text)) {
        this->config = PrismImport::parseConfig(text);
    }
}

bool PrismInstallation::isInstallation(const std::string &configPath) {
    const auto filename = fs::path(configPath).filename().string();
    return (filename == "prismlauncher.cfg" || filename == "multimc.cfg") && fs::is_regular_file(configPath);
}

std::vector<std::string> PrismInstallation::getDefaultPaths() {
    const fs::path data(FileSystem::applicationSupportPath);
    std::vector<std::string> paths{(data / "PrismLauncher" / "prismlauncher.cfg").string()};
#if defined(__APPLE__)
    paths.push_back("/Applications/MultiMC.app/Data/multimc.cfg");
#elif defined(__linux__)
    const auto home = (data / ".." / "..").lexically_normal();
    paths.push_back((home / ".var/app/org.prismlauncher.PrismLauncher/data/PrismLauncher/prismlauncher.cfg").string());
    paths.push_back((data / "multimc" / "multimc.cfg").string());
#endif
    return paths;
}

bool PrismInstallation::isPrism() const {
    return fs::path(this->configPath).filename().string() == "prismlauncher.cfg";
}

std::string PrismInstallation::resolve(const std::string &path) const {
    const fs::path target(path);
    return (target.is_absolute() ? target : fs::path(this->root) / target).lexically_normal().string();
}

std::string PrismInstallation::getDirectory(const std::string &key, const std::string &fallback) const {
    const auto it = this->config.find(key);
    return this->resolve(it == this->config.end() || it->second.empty() ? fallback : it->second);
}

std::vector<PrismInstallation::Entry> PrismInstallation::getInstances() const {
    std::vector<Entry> instances;
    const auto directory = this->getDirectory("InstanceDir", "instances");
    if (!FileSystem::isDir(directory)) {
        return instances;
    }

    for (const auto &file : FileSystem::getFiles(directory)) {
        if (!file.directory) {
            continue;
        }

        const PrismSource source(file.path.string());
        std::string configText;
        std::string packText;
        if (!source.isValid() || !source.read("instance.cfg", configText) || !source.read("mmc-pack.json", packText)) {
            continue;
        }

        Entry entry;
        entry.path = file.path.string();
        entry.name = PrismImport::parseConfig(configText)["name"];
        if (entry.name.empty()) {
            entry.name = file.name;
        }

        try {
            entry.version = PrismImport::getMinecraftVersion(nlohmann::json::parse(packText));
        } catch (const nlohmann::json::exception &) {
            Logger::log("migration", "Found invalid MultiMC/Prism instance at: %", {entry.path});
            continue;
        }

        instances.push_back(entry);
    }

    std::sort(instances.begin(), instances.end(), [](const Entry &a, const Entry &b) {
        return stringutils::version_less(a.name, b.name);
    });
    return instances;
}

std::string PrismInstallation::getGroup(const std::string &instancePath) const {
    const auto id = fs::path(instancePath).filename().string();

    try {
        nlohmann::json json;
        jsonutils::readFile((fs::path(instancePath).parent_path() / "instgroups.json").string(), json);

        const auto groups = json.is_object() ? json.value("groups", nlohmann::json::object()) : nlohmann::json::object();
        for (auto it = groups.begin(); it != groups.end(); ++it) {
            const auto members = it.value().value("instances", nlohmann::json::array());
            if (std::find(members.begin(), members.end(), nlohmann::json(id)) != members.end()) {
                return it.key();
            }
        }
    } catch (const nlohmann::json::exception &e) {
        Logger::log("migration", "Failed to read MultiMC/Prism groups: %", {e.what()});
    }
    return "";
}

std::string PrismInstallation::getIcon(const std::string &key) const {
    if (key.empty()) {
        return "";
    }

    const auto directory = fs::path(this->getDirectory("IconsDir", "icons"));
    for (const auto &extension : {"", ".png", ".jpg", ".jpeg", ".gif", ".bmp", ".webp"}) {
        const auto icon = (directory / (key + extension)).string();
        if (fs::is_regular_file(icon)) {
            return icon;
        }
    }
    return "";
}

std::string PrismInstallation::getJava(const std::map<std::string, std::string> &instanceConfig) const {
    const auto enabled = instanceConfig.find("OverrideJavaLocation");
    const auto path = instanceConfig.find("JavaPath");
    if (enabled == instanceConfig.end() || enabled->second != "true" || path == instanceConfig.end() || path->second.empty()) {
        return "";
    }

    const auto java = this->resolve(path->second);
    const auto managed = fs::path(this->root + "/").lexically_normal().string();
    return fs::is_regular_file(java) && !stringutils::starts_with(java, managed) ? java : "";
}

void PrismInstallation::applyDefaults(std::map<std::string, std::string> &instanceConfig) const {
    const std::map<std::string, std::vector<std::string>> settings{
        {"OverrideMemory", {"MinMemAlloc", "MaxMemAlloc"}},
        {"OverrideJavaArgs", {"JvmArgs"}},
        {"OverrideWindow", {"MinecraftWinWidth", "MinecraftWinHeight", "LaunchMaximized"}}
    };

    for (const auto &setting : settings) {
        if (instanceConfig[setting.first] == "true") {
            continue;
        }

        for (const auto &key : setting.second) {
            const auto it = this->config.find(key);
            instanceConfig[key] = it == this->config.end() ? "" : it->second;
        }
        instanceConfig[setting.first] = "true";
    }
}
} // namespace core
