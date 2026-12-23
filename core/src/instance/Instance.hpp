#pragma once

#include <nlohmann/json.hpp>

#include "../java/Java.hpp"
#include "ghc/filesystem.hpp"
#include "util/FileSystem.hpp"

namespace core {
class Instance {
public:
    enum JarType { MOD = 0, CUSTOM = 1 };

    struct CustomComponent {
        std::string file;
        bool enabled;
    };

    struct Jar {
        std::string name;
        std::string version;
        std::string uid;
        JarType type;
        bool active;

        std::string getPath(const std::string &instancePath) const {
            switch (this->type) {
                case MOD: return instancePath + "jarmods/" + this->uid + ".jar";
                case CUSTOM: return instancePath + "libraries/" + this->uid + ".jar";
            }
            return "";
        }
    };

    Instance() = default;

    Instance(const std::string &path, const std::string &group_name);
    Instance(const std::string &name, const std::string &group_name, const std::string &version);

    void update();
    nlohmann::json toJson() const;
    bool create();

    std::string getPath() const { return this->path; }
    std::string getDirectory() const;
    std::string getGameDirectory() const { return getDirectory() + "minecraft/"; }
    std::string getIcon() const;
    std::string getGroup() const { return this->group; }

    int getFormatVersion() const { return this->data.at("file_version"); }
    int getWidth() const { return this->data.at("width"); }
    int getHeight() const { return this->data.at("height"); }
    int getMinMemory() const;
    int getMaxMemory() const;
    bool enablesMemorySettings() const;
    bool isMaximized() const { return this->data.at("maximized"); }
    bool isFullscreen() const { return this->data.at("fullscreen"); }
    bool showsGameLog() const { return this->data.value("game_log", true); }
    bool joinsServer() const { return this->data.at("join_server"); }
    bool isIntelPerformanceEnabled() const { return this->data["jvm_arg_settings"].value("intel_performance", true); }
    bool isOpenModulesEnabled() const { return this->data["jvm_arg_settings"].value("open_modules", true); }
    bool usesDefaultJava() const { return this->getJava() == nullptr; }
    bool usesNewlinesInArgs() const { return this->data.value("jvm_args_newlines", false); }
    bool hasCustomJson() const { return FileSystem::exists(this->getDirectory() + "client.json"); }

    std::string getName() const { return this->data.at("name"); }
    std::string getVersion() const { return this->data.at("version"); }
    std::string getServerIp() const { return this->data.at("server_ip"); }
    std::string getServerPort() const { return this->data.at("server_port"); }
    std::string getAccountId() const { return this->data.value("account_uuid", ""); }
    std::string getCustomPVN() const { return this->data.value("pvn", ""); }
    nlohmann::json getDiscordRpc() const { return this->data.value("discord_rpc", nlohmann::json()); }
    std::shared_ptr<Java> getJava() const;
    std::vector<std::string> getJvmArguments() const;
    std::vector<std::string> getRawJvmArguments() const;
    bool enablesJvmArguments() const;
    uint64_t getTotalPlayTime() const { return this->data.value("total_play_time", static_cast<uint64_t>(0)); }
    uint64_t getLastPlayTime() const { return this->data.value("last_play_time", static_cast<uint64_t>(0)); }
    std::vector<Jar> getJars();
    std::string getBaseJar() const;
    nlohmann::json getVersionJson() const;
    bool isComponentEnabled(const std::string &id) const;
    std::string getComponentVersion(const std::string &id) const;
    bool hasLoader() const { return !this->getLoaderUid().empty(); }
    std::string getLoaderUid() const;
    std::string getLoaderVersion() const;
    std::vector<std::string> getDisabledLoaderComponents() const;
    std::vector<CustomComponent> getCustomComponents() const;
    std::string getCustomComponentsDirectory() const { return this->getDirectory() + "components/"; }

    void setWidth(int width);
    void setHeight(int height);
    void setMinMemory(int memory);
    void setMaxMemory(int memory);
    void setMemorySettingsEnabled(bool enabled);
    void setMaximized(bool maximized);
    void setFullscreen(bool fullscreen);
    void setShowsGameLog(bool showsGameLog);
    void setJoinServer(bool joinServer);
    void setName(const std::string &name);
    void setPath(const std::string &path) { this->path = path; }
    void setVersion(const std::string &version);
    void setServerIp(const std::string &serverIp);
    void setServerPort(const std::string &serverPort);
    void setAccountId(const std::string &accountId);
    void setCustomPVN(const std::string &pvn);
    void setDiscordRpc(const nlohmann::json &discordRpc);
    void setJava(const Java *java);
    void setJvmArguments(const std::string &jvmArgs);
    void setUsesNewlinesInArgs(bool usesNewlines);
    void setJvmArgumentsEnabled(bool enabled);
    void addTotalPlayTime(uint64_t seconds);
    void addLastPlayTime(uint64_t seconds);
    void resetLastPlayTime();
    void setJars(const std::vector<Jar> &jars);
    void resetVersionJson() const;
    void setCustomVersionJson() const;
    void setComponentEnabled(const std::string &id, bool enabled);
    void setComponentVersion(const std::string &id, const std::string &version);
    void setLoader(const std::string &uid, const std::string &version);
    void removeLoader();
    void setDisabledLoaderComponents(const std::vector<std::string> &ids);
    void setCustomComponents(const std::vector<CustomComponent> &components);

    static std::string getDefaultPath(const std::string &name);
    static std::string generatePath();
    static bool validateName(const std::string &name);

private:
    void cleanComponent(const std::string &id);
    void readJars();
    void writeJars();

    std::string path;
    std::string group;
    nlohmann::json data;
    std::vector<Jar> jars;
};
} // namespace core
