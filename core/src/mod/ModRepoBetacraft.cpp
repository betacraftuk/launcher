#include "ModRepoBetacraft.hpp"

#include <nlohmann/json.hpp>

#include "../Logger.hpp"
#include "../network/Http.hpp"
#include "../util/FileSystem.hpp"

namespace core {
const std::string MOD_LIST_ENDPOINT = "https://api.betacraft.uk/v2/mod_list";

std::vector<Mod> Mod::list(const std::string &version) {
    std::vector<Mod> mod_list;

    const std::string endpoint = MOD_LIST_ENDPOINT + "?game_version=" + version;
    Http::Result result = Http::get(endpoint);

    nlohmann::json json;
    if (!Http::parseJson(result, json) || !json.is_array()) {
        return mod_list;
    }

    try {
        for (const auto &item : json) {
            Mod mod(item["id"], item["name"], item["description"]);

            for (const auto &version_item : item["versions"]) {
                ModVersion mod_version;
                mod_version.id = version_item["id"];
                mod_version.mod_id = version_item["modid"];
                mod_version.name = mod.name;
                mod_version.version = version_item["version"];
                mod_version.game_version = version_item["gameversion"];
                mod_version.download_url = version_item["downloadurl"];
                mod_version.client_classes = version_item["client_classes"];
                mod_version.server_classes = version_item["server_classes"];
                mod_version.resources_dir = version_item["resources_dir"];
                mod_version.minecraft_dir = version_item["minecraft_dir"];

                for (const auto &req_item : version_item["requirements"]) {
                    ModVersion req_version;
                    req_version.id = req_item["id"];
                    req_version.mod_id = req_item["modid"];
                    req_version.name = req_item["name"];
                    req_version.version = req_item["version"];
                    req_version.game_version = req_item["gameversion"];
                    req_version.download_url = req_item["downloadurl"];
                    req_version.client_classes = req_item["client_classes"];
                    req_version.server_classes = req_item["server_classes"];
                    req_version.resources_dir = req_item["resources_dir"];
                    req_version.minecraft_dir = req_item["minecraft_dir"];

                    mod_version.requirements.push_back(req_version);
                }

                mod.versions.push_back(mod_version);
            }

            mod_list.push_back(mod);
        }
    } catch (const nlohmann::json::exception &e) {
        Logger::log("mods", "Invalid mod list from %: %", {endpoint, e.what()});
    }

    return mod_list;
}

std::vector<ModVersion> Mod::list_installed(const std::string &instance_path) {
    std::vector<ModVersion> mods;

    std::ifstream file(instance_path);
    nlohmann::json j;
    file >> j;

    if (!j.contains("mods")) {
        return mods;
    }

    for (const auto &item : j["mods"]) {
        ModVersion mod;
        mod.name = item.at("name");
        mod.version = item.at("version");
        mod.path = item.at("path");
        mod.client_classes = item.at("client_classes");
        mod.resources_dir = item.at("resources_dir");
        mods.push_back(mod);
    }

    return mods;
}

bool list_installed_exists(const std::string &instance_path, const std::string &name, const std::string &version) {
    auto installed = Mod::list_installed(instance_path);
    return std::any_of(installed.begin(), installed.end(), [&name, &version](const ModVersion &mod) {
        return mod.name == name && mod.version == version;
    });
}

void Mod::list_add(const ModVersion &mod, const std::string &mod_path, const std::string &instance_path) {
    std::ifstream file(instance_path);
    nlohmann::json j;
    file >> j;

    nlohmann::json mod_json;
    mod_json["name"] = mod.name;
    mod_json["path"] = mod_path;
    mod_json["version"] = mod.version;
    mod_json["client_classes"] = mod.client_classes;
    mod_json["resources_dir"] = mod.resources_dir;

    if (j.contains("mods") && j["mods"].is_array()) {
        j["mods"].push_back(mod_json);
    } else {
        j["mods"] = nlohmann::json::array({mod_json});
    }

    std::ofstream out_file(instance_path);
    out_file << j.dump(4);
}

void Mod::list_remove(const std::string &instance_path, const std::string &mod_path) {
    std::ifstream file(instance_path);
    nlohmann::json j;
    file >> j;

    if (j.contains("mods") && j["mods"].is_array()) {
        auto &mods = j["mods"];
        mods.erase(std::remove_if(mods.begin(),
                       mods.end(),
                       [&mod_path](const nlohmann::json &mod) { return mod.contains("path") && mod["path"] == mod_path; }),
            mods.end());
    }

    std::ofstream out_file(instance_path);
    out_file << j.dump(4);
}

void Mod::list_installed_move(std::vector<ModVersion> &mods, const std::string &instance_path) {
    std::ifstream file(instance_path);
    nlohmann::json j;
    file >> j;

    j["mods"] = nlohmann::json::array();
    std::ofstream out_file(instance_path);
    out_file << j.dump(4);

    for (const auto &mod : mods) {
        add(mod.path, instance_path, mod.game_version);
    }
}

void Mod::add(const std::string &mod_path, const std::string &instance_path, const std::string &game_version) {
    std::string filename = mod_path.substr(mod_path.find_last_of('/') + 1);
    filename = filename.substr(0, filename.size() - 4); // remove .zip

    const std::string directory = "libraries/" + game_version + "/" + filename + "/";
    FileSystem::makePath(directory, false);
    FileSystem::extract(mod_path, directory);

    ModVersion mod;
    mod.name = filename;
    mod.version = "";
    mod.client_classes = ".";
    mod.resources_dir = "";

    list_add(mod, directory, instance_path);
}

void downloadVersion(const ModVersion &version, const std::string &instance_path, const std::string &game_version) {
    std::string download_url = version.download_url;
    std::string filename = download_url.substr(download_url.find_last_of('/') + 1);

    // Remove '?dl=1' if present
    if (filename.size() > 5 && filename.substr(filename.size() - 5) == "?dl=1") {
        filename = filename.substr(0, filename.size() - 5);
    }

    std::string directory = "libraries/" + game_version + "/" + version.name + "/" + version.version + "/";
    std::string path = directory + filename;

    if (!FileSystem::isDir(directory)) {
        if (!Http::download(version.download_url, path).ok()) {
            FileSystem::removeDir(directory);
            return;
        }

        FileSystem::extract(path, directory);
        remove(path.c_str());
    }

    Mod::list_add(version, directory, instance_path);
}

void Mod::download(const ModVersion &version, const std::string &instance_path, const std::string &game_version) {
    if (!list_installed_exists(instance_path, version.name, version.version)) {
        downloadVersion(version, instance_path, game_version);
    }

    if (!version.requirements.empty()) {
        for (const auto &req : version.requirements) {
            if (!list_installed_exists(instance_path, req.name, req.version)) {
                downloadVersion(req, instance_path, game_version);
            }
        }
    }
}

void install_mod(const ModVersion &version, const std::string &instance_dir, const std::string &jar_dir) {
    std::string path;

    if (!version.client_classes.empty()) {
        if (version.client_classes == ".") {
            FileSystem::copyDir(version.path, jar_dir);
        } else {
            path = version.path + version.client_classes;
            FileSystem::copyDir(path, jar_dir);
        }
    }

    if (!version.resources_dir.empty()) {
        path = version.path + version.resources_dir;
        const std::string r_path = instance_dir + ".minecraft/resources/";

        FileSystem::makePath(r_path, false);
        FileSystem::copyDir(path, r_path);
    }
}

void Mod::install(const std::vector<ModVersion> &installed, const std::string &instance_dir, const std::string &game_version) {
    const std::string jar_dir_path = instance_dir + "temp/";
    std::string jar_path = "versions/" + game_version + ".jar";
    const std::string meta_inf_path = jar_dir_path + "META-INF/";

    FileSystem::makePath(jar_dir_path, false);
    FileSystem::extract(jar_path, jar_dir_path);
    FileSystem::removeDir(meta_inf_path);

    for (auto &mod : installed) {
        install_mod(mod, instance_dir, jar_dir_path);
    }

    jar_path = instance_dir + "bc_instance.jar";

    if (FileSystem::exists(jar_path)) {
        remove(jar_path.c_str());
    }

    FileSystem::archive(jar_dir_path, jar_path);
    FileSystem::removeDir(jar_dir_path);
}

void Mod::replace_jar(const std::string &jar_path, const std::string &instance_path) {
    std::string replace_dir = instance_path;
    replace_dir.erase(replace_dir.size() - 16); // remove bc_instance.json
    replace_dir += "bc_replace/";

    if (FileSystem::isDir(replace_dir)) {
        FileSystem::removeDir(replace_dir);
    }

    FileSystem::extract(jar_path, replace_dir);

    const std::string jar_name = jar_path.substr(jar_path.find_last_of('/') + 1);

    ModVersion mod;
    mod.name = jar_name;
    mod.version = "";
    mod.client_classes = ".";
    mod.resources_dir = "";

    list_add(mod, replace_dir, instance_path);
}
} // namespace core
