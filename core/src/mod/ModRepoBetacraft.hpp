#pragma once

#include <string>
#include <vector>

namespace core {
struct ModVersion {
    int id = -1;
    int mod_id = -1;
    std::string name;
    std::string version;
    std::string game_version;
    std::string download_url;
    std::string client_classes;
    std::string server_classes;
    std::string resources_dir;
    std::string minecraft_dir;
    std::string path;
    std::vector<ModVersion> requirements;
};

class Mod {
public:
    Mod(const int id, std::string name, std::string description) : id(id), name(std::move(name)), description(std::move(description)) {}

    static std::vector<Mod> list(const std::string &version);
    static std::vector<ModVersion> list_installed(const std::string &instance_path);
    static void list_add(const ModVersion &mod, const std::string &mod_path, const std::string &instance_path);
    static void list_remove(const std::string &instance_path, const std::string &mod_path);
    static void list_installed_move(std::vector<ModVersion> &mods, const std::string &instance_path);
    static void add(const std::string &mod_path, const std::string &instance_path, const std::string &game_version);
    static void download(const ModVersion &version, const std::string &instance_path, const std::string &game_version);
    static void install(const std::vector<ModVersion> &installed, const std::string &instance_dir, const std::string &game_version);
    static void replace_jar(const std::string &jar_path, const std::string &instance_path);

private:
    int id;
    std::string name;
    std::string description;
    std::vector<ModVersion> versions;
};
} // namespace core
