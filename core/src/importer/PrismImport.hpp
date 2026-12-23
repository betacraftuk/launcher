#pragma once

#include <map>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "../instance/Instance.hpp"
#include "InstanceImport.hpp"

namespace core {
class PrismInstallation;
class PrismSource;

class PrismImport {
public:
    static bool canImport(const std::string &file);
    static ImportResult importFiles(const std::string &file, const PrismInstallation *installation = nullptr);
    static std::map<std::string, std::string> parseConfig(const std::string &text);
    static std::string getMinecraftVersion(const nlohmann::json &pack);

private:
    static void importContents(Instance &instance, const PrismSource &source, const nlohmann::json &components,
        std::map<std::string, std::string> &config, const PrismInstallation *installation, ImportResult &result);
    static std::string unescape(const std::string &value);
    static std::string resolveMinecraftVersion(const std::string &id);
    static std::string getFabricFamily(const PrismSource &source, const nlohmann::json &components);
    static std::string resolveLoaderVersion(const std::string &uid, const std::string &minecraftVersion, const std::string &version);
    static bool isLoaderComponent(const std::string &uid);
    static bool readPatch(const PrismSource &source, const std::string &uid, std::string &text);
    static void applyConfig(Instance &instance, const std::map<std::string, std::string> &config);
    static bool isLegacyFix(const std::string &value);
    static std::string findLegacyFixJar(const PrismSource &source);
    static std::string removeLegacyFixAgent(Instance &instance);
    static void importLegacyFix(Instance &instance, const PrismSource &source, const std::string &jarEntry, const std::string &agentPath);
    static void setJvmArguments(Instance &instance, const std::vector<std::string> &args);
    static void applyJava(Instance &instance, const std::string &path);
    static bool hasLocalFiles(const nlohmann::json &patch);
    static bool importJar(const PrismSource &source, const nlohmann::json &data, Instance::Jar &jar, const std::string &directory);

    static const std::map<std::string, std::string> versionIds;
};
} // namespace core
