#include "Migration.hpp"

#include <algorithm>
#include <fstream>
#include <sstream>
#include <stdexcept>

#include <nlohmann/json.hpp>

#include "Logger.hpp"
#include "account/AccountList.hpp"
#include "account/MicrosoftAuth.hpp"
#include "importer/PrismImport.hpp"
#include "importer/PrismInstallation.hpp"
#include "instance/Instance.hpp"
#include "instance/InstanceList.hpp"
#include "java/JavaList.hpp"
#include "util/FileSystem.hpp"
#include "util/JsonUtils.hpp"
#include "util/StringUtils.hpp"
#include "version/Version.hpp"
#include "version/VersionList.hpp"

#ifdef __linux__
#include <pwd.h>
#include <unistd.h>
#endif

namespace core {

MigrationItem::MigrationItem(const std::string &id, const std::string &name, const std::string &path, bool selected) :
    id(id), name(name), path(path), selected(selected) {}

MigrationItem::MigrationItem(const std::string &id, const std::string &name, const std::string &uuid, const std::string &refreshToken,
    const bool selected) : id(id), name(name), path(uuid), refreshToken(refreshToken), selected(selected) {}

MigrationProgress::MigrationProgress(int current, int total, const std::string &message, const bool fail) :
    current(current), total(total), message(message), fail(fail) {}

std::string joinPath(const std::string &base, const std::string &child) {
    return (fs::path(base) / child).string();
}

std::string v1BetacraftRoot() {
#if __APPLE__
    return FileSystem::applicationSupportPath + "betacraft";
#elif __linux__
    return FileSystem::applicationSupportPath.substr(0, FileSystem::applicationSupportPath.length() - strlen("/.local/share/")) +
           ".betacraft";
#else
    return FileSystem::applicationSupportPath + ".betacraft";
#endif
}

std::string v2BetacraftRoot() {
#if defined(__APPLE__) || defined(__linux__)
    return FileSystem::applicationSupportPath + "betacraft";
#else
    return FileSystem::applicationSupportPath + ".betacraft";
#endif
}

std::string itemNameFromPath(const std::string &path) {
    const std::string fileName = fs::path(path).filename().string();
    return fileName.empty() ? path : fileName;
}

void collectInstancesFromRegistered(const nlohmann::json &registered, std::vector<MigrationItem> &items) {
    if (!registered.is_object()) {
        return;
    }

    auto processPathArray = [&items](const nlohmann::json &instancePathArray) {
        for (const auto &entry : instancePathArray) {
            if (!entry.is_string()) {
                continue;
            }
            const std::string path = entry.get<std::string>();
            if (!FileSystem::exists(path)) {
                Logger::log("migration", "Non-existent Betacraft v2 instance in settings.json: %", {path});
                continue;
            }

            try {
                nlohmann::json instanceJson;
                jsonutils::readFile(path, instanceJson);
                const auto name = instanceJson.at("name").get<std::string>();
                const auto version = instanceJson.value("version", "");

                items.emplace_back(path, name, path, true);
                items.back().version = version;
            } catch (const nlohmann::json::exception &e) {
                Logger::log("migration", "Found invalid Betacraft v2 instance json at '%': %", {path, e.what()});
            }
        }
    };

    if (registered.contains("standalone") && registered["standalone"].is_array()) {
        processPathArray(registered["standalone"]);
    }

    if (registered.contains("grouped") && registered["grouped"].is_array()) {
        for (const auto &entry : registered["grouped"]) {
            if (entry.is_object() && entry.contains("instances") && entry["instances"].is_array()) {
                processPathArray(entry["instances"]);
            }
        }
    }
}

std::vector<MigrationItem> PreviousLauncherMigration::readV2Instances() const {
    std::vector<MigrationItem> items;

    for (auto &location : _locations) {
        if (!isInstallation(location)) {
            continue;
        }

        std::ifstream file(location);
        if (!file) {
            continue;
        }

        nlohmann::json json;
        try {
            file >> json;
        } catch (...) {
            continue;
        }

        collectInstancesFromRegistered(json.value("instance", nlohmann::json::array()), items);
    }

    return items;
}

std::vector<MigrationItem> PreviousLauncherMigration::readPrismInstances() const {
    std::vector<MigrationItem> items;

    for (const auto &location : _locations) {
        if (!isInstallation(location)) {
            continue;
        }

        for (const auto &instance : PrismInstallation(location).getInstances()) {
            items.emplace_back(instance.path, instance.name, instance.path, true);
            items.back().location = location;
            items.back().version = instance.version;
        }
    }

    return items;
}

std::vector<MigrationItem> PreviousLauncherMigration::discoverMicrosoftAccounts() const {
    std::vector<MigrationItem> items;
    if (_source == MigrationSource::MultiMcPrism) {
        return items;
    }

    for (auto &location : _locations) {
        if (!isInstallation(location)) {
            continue;
        }

        const auto accFile = fs::path(location).parent_path() / "accounts.json";
        std::ifstream file(accFile.string());
        if (!file) {
            continue;
        }

        nlohmann::json json;
        try {
            file >> json;
        } catch (...) {
            continue;
        }

        if (!json.contains("accounts") || !json["accounts"].is_array()) {
            continue;
        }

        for (const auto &account : json["accounts"]) {
            if (!account.is_object()) {
                continue;
            }

            std::string type;
            if (account.contains("account_type")) {
                if (account["account_type"].is_string()) {
                    type = account["account_type"].get<std::string>();
                } else if (account["account_type"].is_number_integer()) {
                    const auto intType = account["account_type"].get<int>();
                    type = intType == 1 ? "MICROSOFT" : "OFFLINE";
                }
            }

            if (type.empty() || type != "MICROSOFT") {
                continue;
            }

            if (!(account.contains("uuid") || account.contains("local_uuid")) || !account.contains("username") ||
                !account.contains("refresh_token")) {
                continue;
            }

            try {
                const std::string uuid = account.value("uuid", account.value("local_uuid", ""));
                const std::string username = account["username"].get<std::string>();
                const std::string refreshToken = account["refresh_token"].get<std::string>();
                items.emplace_back(uuid.empty() ? username : uuid, username.empty() ? uuid : username, uuid, refreshToken, true);
            } catch (const nlohmann::json::exception &e) {
                Logger::log("migration", "Found invalid Microsoft account in '%': %", {accFile.string(), e.what()});
            }
        }
    }

    return items;
}

std::string readV1InstanceValue(const std::string &path, const std::string &key) {
    std::ifstream stream(path);
    std::string line;
    while (getline(stream, line)) {
        std::vector<std::string> kv;
        stringutils::splitKV(line, ':', kv);
        if (kv.size() >= 2 && kv.at(0) == key) {
            return kv.at(1);
        }
    }

    return {};
}

std::vector<MigrationItem> PreviousLauncherMigration::readV1InstancesFallback() const {
    std::vector<MigrationItem> items;
    for (auto &location : _locations) {
        if (!isInstallation(location)) {
            continue;
        }

        const fs::path instancesDir = fs::path(location).parent_path() / "instances";
        if (!fs::exists(instancesDir) || !fs::is_directory(instancesDir)) {
            continue;
        }

        for (const auto &entry : fs::directory_iterator(instancesDir, fs::directory_options::skip_permission_denied)) {
            if (fs::is_directory(entry.path())) {
                continue;
            }
            if (entry.path().extension().string() != ".txt") {
                continue;
            }

            items.emplace_back(entry.path().string(), entry.path().stem().string(), entry.path().string(), true);
            items.back().version = readV1InstanceValue(entry.path().string(), "version");
        }
    }

    return items;
}

std::string makeProgressMessage(const std::string &prefix, const std::string &value) {
    std::ostringstream stream;
    stream << prefix << value;
    return stream.str();
}

PreviousLauncherMigration::PreviousLauncherMigration(MigrationSource source) : _source(source) {
    _locations = defaultLocations();
}

void PreviousLauncherMigration::addLocation(const std::string &location) {
    _locations.push_back(location);
}

void PreviousLauncherMigration::removeLocation(const std::string &location) {
    _locations.erase(std::remove(_locations.begin(), _locations.end(), location), _locations.end());
}

void PreviousLauncherMigration::clearLocations() {
    _locations.clear();
}

MigrationSource PreviousLauncherMigration::source() const {
    return _source;
}

std::string PreviousLauncherMigration::sourceName() const {
    switch (_source) {
        case MigrationSource::LauncherV1: return "Betacraft v1";
        case MigrationSource::LauncherV2_2023: return "Betacraft v2";
        case MigrationSource::MultiMcPrism: return "MultiMC / Prism";
    }

    return {};
}

std::string PreviousLauncherMigration::markerPath() const {
    switch (_source) {
        case MigrationSource::LauncherV1: return joinPath(joinPath(v1BetacraftRoot(), "launcher"), "launcher.settings");
        case MigrationSource::LauncherV2_2023: return joinPath(v2BetacraftRoot(), "settings.json");
        case MigrationSource::MultiMcPrism: return PrismInstallation::getDefaultPaths().front();
    }

    return {};
}

std::vector<std::string> PreviousLauncherMigration::defaultLocations() const {
    std::vector<std::string> found;
    if (_source == MigrationSource::MultiMcPrism) {
        for (const auto &path : PrismInstallation::getDefaultPaths()) {
            if (isInstallation(path)) {
                found.push_back(path);
            }
        }
    }

    return found.empty() ? std::vector<std::string>{markerPath()} : found;
}

std::vector<std::string> PreviousLauncherMigration::locations() const {
    return _locations;
}

std::string PreviousLauncherMigration::locationsStr() const {
    if (_locations.empty()) {
        return "";
    }

    std::string locsStr;
    for (auto &loc : _locations) {
        locsStr += "\n" + loc;
    }
    return locsStr.substr(1);
}

std::string PreviousLauncherMigration::filter() const {
    switch (_source) {
        case MigrationSource::LauncherV1: return "launcher.settings";
        case MigrationSource::LauncherV2_2023: return "settings.json";
        case MigrationSource::MultiMcPrism: return "prismlauncher.cfg multimc.cfg";
    }

    return {};
}

bool PreviousLauncherMigration::isInstallation(const std::string &location) const {
    if (!fs::exists(location)) {
        return false;
    }

    if (_source == MigrationSource::MultiMcPrism) {
        return PrismInstallation::isInstallation(location);
    }

    if (_source != MigrationSource::LauncherV2_2023) {
        return true;
    }

    nlohmann::json json;
    try {
        jsonutils::readFile(location, json);
    } catch (...) {
        return false;
    }
    return json.is_object() && json.contains("instance");
}

bool PreviousLauncherMigration::isAvailable() const {
    for (auto &location : _locations) {
        if (isInstallation(location)) {
            return true;
        }
    }
    return false;
}

std::vector<MigrationItem> PreviousLauncherMigration::discoverInstances() const {
    switch (_source) {
        case MigrationSource::LauncherV1: return readV1InstancesFallback();
        case MigrationSource::LauncherV2_2023: return readV2Instances();
        case MigrationSource::MultiMcPrism: return readPrismInstances();
    }

    return {};
}

void removeOriginal(const std::string &directory) {
    Logger::log("migration", "Removing original Betacraft instance %", {directory});
    try {
        FileSystem::removeDir(directory);
    } catch (const std::exception &e) {
        Logger::log("migration", "Failed to remove original Betacraft instance '%': %", {directory, e.what()});
    }
}

int parseMemory(const std::string &value) {
    int memory;
    try {
        memory = std::stoi(value);
    } catch (const std::exception &) {
        Logger::log("migration", "Ignoring invalid memory amount '%'", {value});
        return -1;
    }

    if (stringutils::ends_with(value, "G")) {
        return memory * 1024;
    }
    return stringutils::ends_with(value, "M") ? memory : -1;
}

std::string filterJvmArgs(Instance &newInstance, const std::string &jvmArgs, const char combine) {
    std::vector<std::string> args;
    stringutils::split(jvmArgs, combine, args);
    std::string newArgs;
    for (auto &arg : args) {
        if (stringutils::starts_with(arg, "-Xmx")) {
            const int maxMem = parseMemory(arg.substr(std::strlen("-Xmx")));
            if (maxMem < 0) {
                continue; // skip invalid
            }
            newInstance.setMaxMemory(maxMem);
            if (newInstance.getMinMemory() > maxMem) {
                newInstance.setMinMemory(maxMem);
            }
        } else if (stringutils::starts_with(arg, "-Xms")) {
            const int minMem = parseMemory(arg.substr(std::strlen("-Xms")));
            if (minMem < 0) {
                continue; // skip invalid
            }
            newInstance.setMinMemory(minMem);
            if (newInstance.getMaxMemory() < minMem) {
                newInstance.setMaxMemory(minMem);
            }
        } else if (arg == "-XX:HeapDumpPath=java.exe_minecraft.exe.heapdump") {
            // drop
        } else if (stringutils::starts_with(arg, "-Dhttp.proxyHost=betacraft") || stringutils::starts_with(arg, "-Dhttp.proxyPort=117")) {
            // drop
        } else {
            newArgs += combine + arg;
        }
    }
    return newArgs;
}

void migrateV1Instance(const MigrationPlan &plan, const MigrationItem &instance, std::string &newDirectory) {
    std::ifstream instanceConfigStream(instance.path);

    std::string name;
    std::string gameDir;
    std::string version;
    std::string widthStr;
    std::string heightStr;
    std::string jvmArgs;
    std::string javaPath;
    std::string addonsStr;

    std::string line;
    while (getline(instanceConfigStream, line)) {
        std::vector<std::string> kv;
        stringutils::splitKV(line, ':', kv);

        if (kv.size() < 2) {
            continue;
        }

        if (kv.at(0) == "launchArgs") {
            jvmArgs = kv.at(1);
        } else if (kv.at(0) == "gameDir") {
            gameDir = kv.at(1);
        } else if (kv.at(0) == "version") {
            version = kv.at(1);
        } else if (kv.at(0) == "width") {
            widthStr = kv.at(1);
        } else if (kv.at(0) == "height") {
            heightStr = kv.at(1);
        } else if (kv.at(0) == "javaPath") {
            javaPath = kv.at(1);
        } else if (kv.at(0) == "addons") {
            addonsStr = kv.at(1);
        } else if (kv.at(0) == "name") {
            name = kv.at(1);
        }
    }

    int width;
    int height;
    try {
        width = std::stoi(widthStr);
    } catch (...) {
        Logger::log("migration", "Failed to read width '%' for instance '%'", {widthStr, instance.path});
        width = 854;
    }
    try {
        height = std::stoi(heightStr);
    } catch (...) {
        Logger::log("migration", "Failed to read height '%' for instance '%'", {heightStr, instance.path});
        height = 480;
    }

    std::vector<std::string> addons;
    stringutils::split(addonsStr, ',', addons);

    if (version.empty() || gameDir.empty() || name.empty()) {
        throw std::runtime_error("not a valid v1 instance config file");
    }

    fs::path launcherDir(v1BetacraftRoot());

    std::string baseVersion;
    std::string proxyArgs;
    std::string pvn;

    const std::string versionConfigPath = (launcherDir / "versions" / "jsons" / (version + ".info")).string();
    if (FileSystem::exists(versionConfigPath)) {
        std::ifstream versionConfigStream(versionConfigPath);

        while (getline(versionConfigStream, line)) {
            std::vector<std::string> kv;
            stringutils::splitKV(line, ':', kv);

            if (kv.size() < 2) {
                continue;
            }

            if (kv.at(0) == "proxy-args") {
                proxyArgs = kv.at(1);
            } else if (kv.at(0) == "base-version") {
                baseVersion = kv.at(1);
            } else if (kv.at(0) == "protocolVersion") {
                pvn = kv.at(1);
            }
        }
    }

    if (baseVersion.empty()) {
        baseVersion = version;
    }

    Instance newInstance(name, "", baseVersion);
    newDirectory = newInstance.getDirectory();
    newInstance.setWidth(width);
    newInstance.setHeight(height);

    auto newArgs = filterJvmArgs(newInstance, jvmArgs, ' ');

    if (!proxyArgs.empty()) {
        auto newProxyArgs = filterJvmArgs(newInstance, proxyArgs, ' ');
        newArgs += newProxyArgs;
    }

    for (auto &addon : addons) {
        if (addon == "Fullscreen") {
            newInstance.setFullscreen(true);
        } else if (addon == "ClassicNotPaid" || addon == "Demo" || addon == "UnlicensedCopy") {
            newArgs += " -Dlf.demo";
        }
    }

    if (!newArgs.empty()) {
        newInstance.setJvmArguments(newArgs.substr(1));
    }

    if (VersionList::_manifestCache == nullptr) {
        VersionList::fetch();
    }

    const std::string manifestVersion = VersionList::_manifestCache != nullptr ? VersionList::_manifestCache->resolve(baseVersion) : "";

    Http::Result unusedResponse;
    if (FileSystem::exists(javaPath)) {
        // TODO: in getByPath, make lookup of absolute paths match relative paths and v-v
        auto java = JavaList::getByPath(javaPath);
        if (java != nullptr) {
            bool setCustomJava = true;

            if (!manifestVersion.empty() && VersionList::_manifestCache->download(manifestVersion, unusedResponse)) {
                auto major = Version(manifestVersion).getRecommendedMajorJava();
                auto defJava = JavaList::getDefault(major);
                if (defJava != nullptr && FileSystem::getAbsolutePath(defJava->getPath()) == FileSystem::getAbsolutePath(javaPath)) {
                    setCustomJava = false;
                }
            }

            if (setCustomJava && java->getArch() == FileSystem::getArch()) {
                newInstance.setJava(java.get());
            }
        } else {
            java = JavaList::add(javaPath);
            if (java != nullptr) {
                JavaList::update();

                // only set when architecture matches. x86_32 java is a plague on v1
                if (java->getArch() == FileSystem::getArch()) {
                    newInstance.setJava(java.get());
                }
            }
        }
    }

    std::vector<Instance::Jar> jars;

    const std::string oldVerJar = (launcherDir / "versions" / (baseVersion + ".jar")).string();
    if (FileSystem::exists(oldVerJar) && FileSystem::getSize(oldVerJar) > 0) {
        auto setCustomJar = [&newInstance, &baseVersion, &oldVerJar, &jars]() {
            auto uid = baseVersion;

            const std::string potentialDest = newInstance.getDirectory() + "libraries/" + uid + ".jar";
            if (FileSystem::exists(potentialDest)) {
                uid = FileSystem::getRandomUuid();
            }

            const std::string newCustomJarPath = newInstance.getDirectory() + "libraries/" + uid + ".jar";

            FileSystem::makePath(newCustomJarPath, true);
            FileSystem::copy(oldVerJar, newCustomJarPath);

            Instance::Jar jar{};
            jar.active = true;
            jar.version = baseVersion;
            jar.uid = uid;
            jar.name = baseVersion + " (custom jar)";
            jar.type = Instance::JarType::CUSTOM;

            jars.push_back(jar);
        };

        // people often mod the version jar without renaming it, we want to account for that
        if (!manifestVersion.empty() && VersionList::_manifestCache->download(manifestVersion, unusedResponse)) {
            nlohmann::json vJson;
            jsonutils::readFile("versions/" + manifestVersion + ".json", vJson);
            if (vJson.is_object() && vJson.contains("downloads") && vJson["downloads"].is_object() &&
                vJson["downloads"].contains("client") && vJson["downloads"]["client"].is_object() &&
                vJson["downloads"]["client"].contains("sha1") && vJson["downloads"]["client"]["sha1"].is_string()) {
                auto expectedSha1 = vJson["downloads"]["client"]["sha1"].get<std::string>();

                auto oldVerJarSha1 = FileSystem::getSha1(oldVerJar);
                if (expectedSha1 != oldVerJarSha1) {
                    setCustomJar();
                }
            }
        } else {
            setCustomJar();
        }
    }

    if (baseVersion != version) {
        const std::string jarModPath = (launcherDir / "versions" / "mods" / (version + ".jar")).string();
        if (FileSystem::exists(jarModPath) && FileSystem::getSize(jarModPath) > 0) {
            auto uid = version;

            const std::string potentialDest = newInstance.getDirectory() + "jarmods/" + uid + ".jar";
            if (FileSystem::exists(potentialDest)) {
                uid = FileSystem::getRandomUuid();
            }

            const std::string newJarModPath = newInstance.getDirectory() + "jarmods/" + uid + ".jar";

            FileSystem::makePath(newJarModPath, true);
            FileSystem::copy(jarModPath, newJarModPath);

            Instance::Jar jar{};
            jar.active = true;
            jar.version = version;
            jar.uid = uid;
            jar.name = version + " (jar mod)";
            jar.type = Instance::JarType::MOD;

            jars.push_back(jar);
        }
    }

    newInstance.setVersion(manifestVersion.empty() ? "b1.7.3" : manifestVersion); // yolo

    newInstance.setJars(jars);

    newInstance.create();

    FileSystem::makePath(newInstance.getGameDirectory());

    const auto iconPath = launcherDir / "launcher" / "instances" / (name + ".png");
    if (fs::exists(iconPath)) {
        FileSystem::copy(iconPath.string(), newInstance.getDirectory() + "instance_icon.png");
    }

    const bool hasGameDir = FileSystem::exists(gameDir);
    if (hasGameDir) {
        FileSystem::copyDir(gameDir, newInstance.getGameDirectory());
    }

    InstanceList::addGroup(std::make_shared<InstanceGroup>(newInstance.getPath()));

    if (hasGameDir && plan.transferMode == InstanceTransferMode::Move) {
        removeOriginal(gameDir);
    }
}

void migrateV2Instance(const MigrationPlan &plan, const MigrationItem &instance, std::string &newDirectory) {
    nlohmann::json oldJson;
    jsonutils::readFile(instance.path, oldJson);

    if (!oldJson.is_object() || !oldJson.contains("name") || !oldJson.contains("version")) {
        throw std::runtime_error("not a valid v2 instance json");
    }

    Instance newInstance(oldJson["name"].get<std::string>(), "", oldJson["version"].get<std::string>());
    newDirectory = newInstance.getDirectory();
    newInstance.setWidth(oldJson.value("width", 854));
    newInstance.setHeight(oldJson.value("height", 480));
    newInstance.setFullscreen(oldJson.value("fullscreen", false));
    newInstance.setMaximized(oldJson.value("maximized", false));
    newInstance.setJoinServer(oldJson.value("join_server", false));
    newInstance.setServerIp(oldJson.value("server_ip", ""));
    newInstance.setServerPort(oldJson.value("server_port", ""));

    auto jvmArgs = oldJson.value("jvm_args", "");
    auto newArgs = filterJvmArgs(newInstance, jvmArgs, '\n');
    if (!newArgs.empty()) {
        newInstance.setJvmArguments(newArgs.substr(1));
        newInstance.setUsesNewlinesInArgs(true); // default for 2023 v2, unchangeable at the time
    }

    auto instanceDir = fs::path(instance.path).parent_path();

    if (oldJson.contains("mods")) {
        std::vector<Instance::Jar> jars;

        for (auto &modJson : oldJson["mods"]) {
            if (!modJson.is_object()) {
                continue;
            }

            auto name = modJson.value("name", "unknown mod");
            auto version = modJson.value("version", "");

            auto path = modJson.value("path", "");
            auto classDir = modJson.value("client_classes", "");
            auto resDir = modJson.value("resources_dir", "");

            fs::path oldWorkDir(v2BetacraftRoot());
            auto pathToMod = oldWorkDir / path;

            std::string pathToClasses;
            if (classDir == ".") {
                pathToClasses = pathToMod.string();
            } else {
                pathToClasses = (pathToMod / classDir).string();
            }

            if (name.empty()) {
                name = "unknown mod";
            }

            auto uid = name;

            auto isReplaceJar = stringutils::ends_with(path, "bc_replace/");
            auto newModDir = isReplaceJar ? "libraries/" : "jarmods/";

            const std::string potentialDest = newInstance.getDirectory() + newModDir + uid + ".jar";
            if (FileSystem::exists(potentialDest)) {
                uid = FileSystem::getRandomUuid();
            }

            const std::string newJarModPath = newInstance.getDirectory() + newModDir + uid + ".jar";

            FileSystem::makePath(newJarModPath, true);
            FileSystem::archive(pathToClasses, newJarModPath);

            Instance::Jar jar{};
            jar.active = true; // always true for 2023 v2
            jar.version = version;
            jar.uid = uid;
            if (isReplaceJar) {
                jar.name = name + " (custom jar)";
                jar.type = Instance::JarType::CUSTOM;
            } else {
                jar.name = name + " (jar mod)";
                jar.type = Instance::JarType::MOD;
            }

            jars.push_back(jar);

            if (resDir.empty()) {
                continue; // end here
            }

            auto pathToModResources = pathToMod / resDir;
            auto instanceResDir = newInstance.getGameDirectory() + "resources/";

            FileSystem::makePath(instanceResDir);

            FileSystem::copyDir(pathToModResources.string(), instanceResDir);
        }

        newInstance.setJars(jars);
    }

    newInstance.create();

    FileSystem::makePath(newInstance.getGameDirectory());

    auto iconPath = instanceDir / "instance_icon.png";
    if (fs::exists(iconPath)) {
        FileSystem::copy(iconPath.string(), newInstance.getDirectory() + "instance_icon.png");
    }

    std::vector<std::string> expectedGameDirs;
#if defined(__APPLE__)
    // order matters here - copy oldest first
    expectedGameDirs.push_back((instanceDir / "Library" / "Application Support" / "minecraft").string());
    expectedGameDirs.push_back((instanceDir / ".minecraft").string());
#elif defined(_WIN32)
    expectedGameDirs.push_back((instanceDir / ".minecraft").string());
#elif defined(__linux__)
    // do we really need to do this? the launcher almost never worked for anyone on linux
    expectedGameDirs.push_back((instanceDir / ".minecraft").string());
#endif

    for (auto &expectedGameDir : expectedGameDirs) {
        if (FileSystem::exists(expectedGameDir)) {
            FileSystem::copyDir(expectedGameDir, newInstance.getGameDirectory());
        }
    }

    InstanceList::addGroup(std::make_shared<InstanceGroup>(newInstance.getPath()));

    if (plan.transferMode != InstanceTransferMode::Move) {
        return;
    }

    for (auto &expectedGameDir : expectedGameDirs) {
        if (FileSystem::exists(expectedGameDir)) {
            removeOriginal(expectedGameDir);
        }
    }
}

MigrationProgress migrateBetacraftInstance(const MigrationPlan &plan, const MigrationItem &instance) {
    MigrationProgress progress;
    progress.name = instance.name;

    const bool isV1 = plan.source == MigrationSource::LauncherV1;
    std::string newDirectory;
    try {
        if (isV1) {
            migrateV1Instance(plan, instance, newDirectory);
        } else {
            migrateV2Instance(plan, instance, newDirectory);
        }
    } catch (const std::exception &e) {
        Logger::log("migration", "Failed to migrate Betacraft % instance at '%': %", {isV1 ? "v1" : "v2", instance.path, e.what()});
        if (!newDirectory.empty()) {
            std::error_code ec;
            fs::remove_all(newDirectory, ec);
        }
        progress.fail = true;
    }
    return progress;
}

void PreviousLauncherMigration::addToGroup(const std::string &instancePath, const std::string &name) {
    if (name.empty()) {
        InstanceList::addGroup(std::make_shared<InstanceGroup>(instancePath));
        return;
    }

    for (auto group : InstanceList::getGroups()) {
        if (group.isGroup() && group.getName() == name) {
            group.add(instancePath);
            InstanceList::replace(group);
            return;
        }
    }

    const auto group = std::make_shared<InstanceGroup>();
    group->setName(name);
    group->add(instancePath);
    InstanceList::addGroup(group);
}

MigrationProgress PreviousLauncherMigration::migratePrismInstance(const MigrationPlan &plan, const MigrationItem &instance) {
    MigrationProgress progress;
    progress.name = instance.name;

    try {
        const PrismInstallation installation(instance.location);
        const auto result = PrismImport::importFiles(instance.path, &installation);
        if (result.error != ImportResult::NONE) {
            Logger::log("migration", "Failed to migrate MultiMC/Prism instance at '%' (Minecraft %)", {instance.path, result.minecraftVersion});
            progress.fail = true;
            return progress;
        }

        addToGroup(result.instancePath, installation.getGroup(instance.path));

        const fs::path directory(instance.path);
        const auto hasBothGameDirs = fs::is_directory(directory / "minecraft") && fs::is_directory(directory / ".minecraft");
        progress.incomplete = !result.unsupportedComponents.empty() || !result.missingLoaderVersion.empty() || hasBothGameDirs;
        if (plan.transferMode != InstanceTransferMode::Move) {
            return progress;
        }

        if (progress.incomplete) {
            Logger::log("migration", "Keeping partially migrated MultiMC/Prism instance %", {instance.path});
            return progress;
        }

        Logger::log("migration", "Removing MultiMC/Prism instance %", {instance.path});
        FileSystem::removeDir(instance.path);
    } catch (const std::exception &e) {
        Logger::log("migration", "Failed to migrate MultiMC/Prism instance at '%': %", {instance.path, e.what()});
        progress.fail = true;
    }
    return progress;
}

bool PreviousLauncherMigration::migrate(const MigrationPlan &plan,
    const std::function<void(const MigrationProgress &)> &progressCallback,
    const AccountStageCallback &accountStageCallback) const {
    int total = 0;
    for (const auto &instance : plan.instances) {
        if (instance.selected) {
            ++total;
        }
    }
    for (const auto &account : plan.microsoftAccounts) {
        if (account.selected) {
            ++total;
        }
    }

    if (total == 0) {
        progressCallback({0, 1, makeProgressMessage("Nothing selected for ", sourceName())});
        progressCallback({1, 1, makeProgressMessage("Skipped ", sourceName())});
        return true;
    }

    Logger::log("migration", "Starting migration from %: % selected, % originals",
        {sourceName(), std::to_string(total), plan.transferMode == InstanceTransferMode::Move ? "deleting" : "keeping"});

    int current = 0;
    for (const auto &instance : plan.instances) {
        if (!instance.selected) {
            continue;
        }

        progressCallback({current, total, makeProgressMessage("Preparing instance migration: ", instance.name)});
        Logger::log("migration", "Migrating instance '%' from '%'", {instance.name, instance.path});

        MigrationProgress progress;
        if (plan.source == MigrationSource::MultiMcPrism) {
            progress = migratePrismInstance(plan, instance);
        } else {
            progress = migrateBetacraftInstance(plan, instance);
        }

        ++current;
        const std::string outcome = progress.fail ? "Failed" : progress.incomplete ? "Partially finished" : "Finished";
        Logger::log("migration", "% instance '%' (%/%)", {outcome, instance.name, std::to_string(current), std::to_string(total)});
        progress.current = current;
        progress.total = total;
        progress.message = makeProgressMessage("Finished instance migration: ", instance.name);
        progressCallback(progress);
    }

    InstanceList::update();

    for (const auto &account : plan.microsoftAccounts) {
        if (!account.selected) {
            continue;
        }

        progressCallback({current, total, makeProgressMessage("Preparing Microsoft account migration: ", account.name)});
        Logger::log("migration", "Migrating Microsoft account '%'", {account.name});

        try {
            if (AccountList::get(account.path) == nullptr) {
                const auto result = MicrosoftAuth(account.refreshToken).authenticate([&accountStageCallback, &account](MicrosoftAuth::Stage stage) {
                    if (accountStageCallback) {
                        accountStageCallback(account, stage);
                    }
                });

                if (result->hasFailed()) {
                    Logger::log("migration", "Failed to migrate Microsoft account '%'", {account.name});
                } else {
                    Logger::log("migration", "Migrated Microsoft account '%'", {account.name});
                    const auto acc = *result->getAccount();
                    AccountList::add(acc);
                    if (account.selected) {
                        AccountList::select(acc.getUuid());
                    }
                }
            } else {
                Logger::log("migration", "Microsoft account '%' already exists", {account.name});
            }
        } catch (const std::exception &e) {
            Logger::log("migration", "Failed to migrate Microsoft account '%': %", {account.name, e.what()});
        }

        ++current;
        progressCallback({current, total, makeProgressMessage("Finished Microsoft account migration: ", account.name)});
    }

    if (AccountList::getSelected() == nullptr && !AccountList::list().empty()) {
        AccountList::select(AccountList::list().at(0).getUuid());
    }

    AccountList::update();
    Logger::log("migration", "Finished migration from %", {sourceName()});

    return true;
}

} // namespace core
