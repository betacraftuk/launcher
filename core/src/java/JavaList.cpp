#include "JavaList.hpp"

#include <fstream>

#include <cpr/cpr.h>
#include <sys/stat.h>

#include "../Logger.hpp"
#include "../util/FileSystem.hpp"
#include "../util/JsonUtils.hpp"
#include "../util/StringUtils.hpp"

namespace core {
std::map<JavaDefault, std::shared_ptr<Java>> JavaList::selected;
std::vector<Java> JavaList::list;
// {
//     "selected": {
//         "8": {
//             "full_version": "1.8.0_441",
//             "arch": "aarch64",
//             "vendor": "Azul Systems, Inc.",
//             "path": "/Library/Java/JavaVirtualMachines/zulu-8.jdk/Contents/Home/bin/java"
//         },
//     },
//     "list": [
//         {
//             "full_version": "1.8.0_441",
//             "arch": "aarch64",
//             "vendor": "Azul Systems, Inc.",
//             "path": "/Library/Java/JavaVirtualMachines/zulu-8.jdk/Contents/Home/bin/java"
//         },
//         {
//             "full_version": "17.0.10",
//             "arch": "aarch64",
//             "vendor": "Azul Systems, Inc.",
//             "path": "/Library/Java/JavaVirtualMachines/zulu-17.jdk/Contents/Home/bin/java"
//         }
//     ]
// }

void JavaList::readDefault(const nlohmann::json &j, const JavaDefault def) {
    if (!j.contains(std::to_string(def))) {
        selected[def] = std::shared_ptr<Java>(nullptr);
        return;
    }

    const auto java = std::make_shared<Java>(j.at(std::to_string(def)));
    if (!FileSystem::exists(java->getPath())) {
        Logger::log("java", "Ignoring missing default Java path: %", {java->getPath()});
        selected[def] = std::shared_ptr<Java>(nullptr);
        return;
    }

    selected[def] = java;
}

void JavaList::init(const std::string &pathToList) {
    nlohmann::json java;
    jsonutils::readFile(pathToList, java);

    if (java.contains("selected") && java.at("selected").is_object()) {
        for (const JavaDefault def : defaults) {
            readDefault(java.at("selected"), def);
        }
    } else {
        for (JavaDefault def : defaults) {
            selected[def] = std::shared_ptr<Java>(nullptr);
        }
    }

    if (java.contains("list")) {
        auto &list = java.at("list");
        if (!list.is_array()) {
            // TODO: handle?
            return;
        }

        for (auto &javaObj : list) {
            Java javaObjParsed(javaObj);
            if (!FileSystem::exists(javaObjParsed.getPath())) {
                Logger::log("java", "Ignoring missing Java path: %", {javaObjParsed.getPath()});
                continue;
            }

            JavaList::list.push_back(javaObjParsed);
        }
    }

    if (!FileSystem::exists(pathToList)) {
        findJavaInstallations();
        update();
    } else if (refresh()) {
        update();
    }

    Logger::log("init", "Java list: % entries", {std::to_string(list.size())});
}

void JavaList::update() {
    nlohmann::json java;
    java["list"] = nlohmann::json::array();

    for (auto &javaObj : list) {
        java["list"].push_back(javaObj.toJson());
    }

    java["selected"] = nlohmann::json::object();
    for (JavaDefault def : defaults) {
        const auto &defJava = selected.at(def);

        if (defJava == nullptr)
            continue;

        java["selected"][std::to_string(def)] = defJava->toJson();
    }

    jsonutils::writeFile("java.json", java);
}

void findOfficialMCJava(const std::string &runtimeDir, const std::string &toJava) {
    if (!FileSystem::exists(runtimeDir))
        return;

    const auto javaTypeDirs = FileSystem::getFiles(runtimeDir);
    for (auto &javaTypeDir : javaTypeDirs) {
        if (!javaTypeDir.directory)
            continue;

        auto osTypeDirs = FileSystem::getFiles(javaTypeDir.path.string());
        for (auto &osTypeDir : osTypeDirs) {
            if (!osTypeDir.directory)
                continue;

            auto pathToJava = osTypeDir.path.string() + "/" + javaTypeDir.name + toJava;
            if (!FileSystem::exists(pathToJava))
                continue;

            Logger::log("java", "Found Minecraft runtime Java: %", {pathToJava});

            JavaList::add(pathToJava);
        }
    }
}

void findJavaInDir(const std::string &dir, const std::string &toJava, const bool allowSymlinks) {
    if (!FileSystem::exists(dir))
        return;

    const auto files = FileSystem::getFiles(dir);
    for (auto &file : files) {
        if (!file.directory)
            continue;
        if (file.symlink && !allowSymlinks)
            continue;

        auto pathToJava = dir + file.name + toJava;
        if (!FileSystem::exists(pathToJava))
            continue;

        JavaList::add(pathToJava);
    }
}

void JavaList::findJavaInstallations() {
    // Only automatically set defaults if there's no prior configuration
    const bool shouldDeclareDefaults = !FileSystem::exists("java.json");

    // Betacraft 'java' dir
    findJavaInDir(FileSystem::getAbsolutePath("java/"), "/bin/java", false);
#if defined(__APPLE__)
    // Official Minecraft launcher java dir
    // This assumes cwd is user's App Support inside /betacraft/
    findOfficialMCJava(FileSystem::applicationSupportPath + "minecraft/runtime/", "/jre.bundle/Contents/Home/bin/java");
    // Apple Java (OS X 10.4-10.6.8)
    findJavaInDir("/System/Library/Frameworks/JavaVM.framework/Versions/", "/Commands/java", false);
    // Modern Java distros
    findJavaInDir("/Library/Java/JavaVirtualMachines/", "/Contents/Home/bin/java", true);

    // Oracle Java SE 8 from java.com
    if (FileSystem::exists("/Library/Internet Plug-Ins/JavaAppletPlugin.plugin/Contents/Home/bin/java")) {
        add("/Library/Internet Plug-Ins/JavaAppletPlugin.plugin/Contents/Home/bin/java");
    }
#endif

#if defined(__linux__) || defined(__APPLE__)
    // Look in PATH
    const char *charPath = std::getenv("PATH");
    if (charPath != nullptr) {
        const std::string envPath = charPath;
        std::vector<std::string> envSplit;
        stringutils::split(envPath, ':', envSplit);

        for (auto &dir : envSplit) {
            if (!FileSystem::exists(dir))
                continue;
            if (!FileSystem::isDir(dir))
                continue;

            auto pathToJava = dir + "/java";
            ghc::filesystem::path absolutePath(pathToJava);

            if (ghc::filesystem::is_symlink(absolutePath)) {
                absolutePath = ghc::filesystem::read_symlink(absolutePath);
            }

            if (!FileSystem::exists(absolutePath))
                continue;

            Logger::log("java", "Found Java on PATH: %", {absolutePath.string()});

            add(absolutePath);
        }
    }

    // Look in JAVA_HOME
    const char *charJavaHome = std::getenv("JAVA_HOME");
    if (charJavaHome != nullptr) {
        std::string envJavaHome = charJavaHome;
        Logger::log("java", "JAVA_HOME: %", {envJavaHome});
        envJavaHome += "/bin/java";

        if (FileSystem::exists(envJavaHome)) {
            add(envJavaHome);
        }
    }
#endif

#if defined(_WIN32)
// TODO
#endif

    if (!shouldDeclareDefaults)
        return;

    // Now find latest defaults
    for (auto &java : list) {
        if (std::find(defaults.begin(), defaults.end(), java.getMajorVersion()) == defaults.end())
            continue;

        const int minor = java.getMinorVersion();
        const int patch = java.getPatchVersion();
        std::string arch = java.getArch();

        const auto def = static_cast<JavaDefault>(java.getMajorVersion());
        auto currentJava = getDefault(def);

        if (arch == FileSystem::getArch() && (currentJava == nullptr || currentJava->getMinorVersion() < minor ||
                                                 (currentJava->getPatchVersion() < patch && currentJava->getMinorVersion() <= minor))) {
            setDefault(def, java);
        }
    }
}

bool JavaList::isUnversioned(const std::string &path) {
    if (path.find(FileSystem::getAbsolutePath("java/")) == 0) {
        return false;
    }

    std::error_code ec;
    const ghc::filesystem::path absolute = ghc::filesystem::absolute(path, ec);
    const ghc::filesystem::path canonical = ghc::filesystem::canonical(path, ec);
    if (!ec && absolute != canonical) {
        return true;
    }

#if defined(__linux__) || defined(__APPLE__)
    const std::string parent = ghc::filesystem::path(path).parent_path().string();
    const char *charPath = std::getenv("PATH");
    if (charPath != nullptr) {
        std::vector<std::string> envSplit;
        stringutils::split(charPath, ':', envSplit);
        if (std::find(envSplit.begin(), envSplit.end(), parent) != envSplit.end()) {
            return true;
        }
    }

    const char *charJavaHome = std::getenv("JAVA_HOME");
    if (charJavaHome != nullptr && path == std::string(charJavaHome) + "/bin/java") {
        return true;
    }
#endif

    return false;
}

bool JavaList::refresh(const bool all) {
    bool changed = false;
    const std::vector<Java> registered = list;

    for (const Java &entry : registered) {
        const std::string path = entry.getPath();
        if (!all && !isUnversioned(path)) {
            continue;
        }

        const std::shared_ptr<Java> identified = FileSystem::exists(path) ? Java::identify(path) : nullptr;
        if (identified == nullptr) {
            Logger::log("java", "Removing unusable Java: %", {path});
            remove(path);
            changed = true;
            continue;
        }

        if (identified->getFullVersion() == entry.getFullVersion() && identified->getArch() == entry.getArch() &&
            identified->getVendor() == entry.getVendor()) {
            continue;
        }

        Logger::log("java", "Java at % changed: % > %", {path, entry.getFullVersion(), identified->getFullVersion()});
        add(path);

        for (const JavaDefault def : defaults) {
            const auto it = selected.find(def);
            if (it == selected.end() || it->second == nullptr || it->second->getPath() != path) {
                continue;
            }
            selected[def] = def == identified->getMajorVersion() ? identified->clone() : std::shared_ptr<Java>(nullptr);
        }
        setDefaultIfUnset(*identified);
        changed = true;
    }

    return changed;
}

std::shared_ptr<Java> JavaList::add(const std::string &path) {
    std::shared_ptr<Java> java = Java::identify(path);

    if (java == nullptr) {
        Logger::log("java", "Couldn't identify Java at %", {path});
        return java;
    }

    const auto it = std::find_if(list.begin(), list.end(), [path](const Java &match) { return match.getPath() == path; });

    if (it != list.end()) {
        list.erase(it);
    }

    list.push_back(*java);
    return java;
}

void JavaList::setDefault(const JavaDefault def, const Java &java) {
    selected[def] = java.clone();
}

bool JavaList::setDefaultIfUnset(const Java &java) {
    const auto def = static_cast<JavaDefault>(java.getMajorVersion());
    if (std::find(defaults.begin(), defaults.end(), def) == defaults.end()) {
        return false;
    }

    const auto it = selected.find(def);
    if (it != selected.end() && it->second != nullptr) {
        return false;
    }

    setDefault(def, java);
    return true;
}

std::shared_ptr<Java> JavaList::getDefault(const JavaDefault def) {
    return selected.at(def);
}

std::map<JavaDefault, std::shared_ptr<Java>> JavaList::getDefaults() {
    return selected;
}

void JavaList::remove(const std::string &path) {
    const auto it = std::find_if(list.begin(), list.end(), [path](const Java &java) { return java.getPath() == path; });

    if (it == list.end()) {
        return;
    }

    list.erase(it);

    // Erase from default
    for (JavaDefault def : defaults) {
        std::shared_ptr<Java> selected = getDefault(def);

        if (selected != nullptr && selected->getPath() == path) {
            JavaList::selected[def] = std::shared_ptr<Java>(nullptr);
        }
    }
}

std::vector<Java> JavaList::getRegistered() {
    return list;
}

std::shared_ptr<Java> JavaList::getByPath(const std::string &path) {
    const auto it = std::find_if(list.begin(), list.end(), [path](const Java &java) { return java.getPath() == path; });

    if (it == list.end()) {
        return {nullptr};
    }

    return it->clone();
}

std::shared_ptr<Java::MCVersionJavaRequirement> readMinecraftRequirements(const nlohmann::json &javaVersion) {
    auto req = std::make_shared<Java::MCVersionJavaRequirement>();
    req->advisedMaxVersion = javaVersion.value("majorVersion", -1);
    req->minVersion = javaVersion.value("minVersion", -1);
    return req;
}

std::shared_ptr<JavaRepo> JavaList::getRecommended(const nlohmann::json &javaVersion) {
    std::vector<JavaRepo> javas = JavaRepo::getJavaRepoMatchingOS();

    const auto req = readMinecraftRequirements(javaVersion);

    for (auto &java : javas) {
        if (req->advisedMaxVersion != -1 && req->advisedMaxVersion == java.getMajorVersion()) {
            return std::make_shared<JavaRepo>(java);
        }
    }

    // TODO: behavior changed: now can return nullptr
    return {nullptr};
}

std::shared_ptr<Java> JavaList::matchByData(const nlohmann::json &j) {
    const std::string fullVersion = j.value("full_version", "");
    const std::string arch = j.value("arch", "");
    const std::string vendor = j.value("vendor", "");

    // 0 - no match
    // 1 - version match, but nothing else
    // 2 - version and arch match, but no vendor match
    // 3 - full match, at this point the loop returns
    int lastMatchLevel = 0;

    std::shared_ptr<Java> matched;

    for (auto &java : list) {
        if (j.value("full_version", "") != fullVersion) {
            continue;
        }

        if (lastMatchLevel == 0) {
            lastMatchLevel = 1;
            matched = java.clone();
        }

        if (j.value("arch", "") == arch) {
            if (lastMatchLevel < 2) {
                lastMatchLevel = 2;
                matched = java.clone();
            }
        }

        if (j.value("vendor", "") == vendor) {
            if (lastMatchLevel < 3) {
                lastMatchLevel = 3;
                matched = java.clone();
            }
        }
    }

    if (lastMatchLevel == 0) {
        return {nullptr};
    }

    return matched;
}
} // namespace core
