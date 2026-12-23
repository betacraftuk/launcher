#include "ForgeInstaller.hpp"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <memory>
#include <sstream>

#include "../Logger.hpp"
#include "../util/FileSystem.hpp"
#include "../util/StringUtils.hpp"
#include "Loader.hpp"

namespace core {
static bool readJsonEntry(const std::string &archive, const std::string &entry, nlohmann::json &out) {
    std::string raw;
    if (!FileSystem::readArchiveEntry(archive, entry, raw)) {
        return false;
    }

    try {
        out = nlohmann::json::parse(raw);
        return true;
    } catch (const nlohmann::json::exception &e) {
        Logger::log("loader", "Failed to parse % from %: %", {entry, archive, e.what()});
        return false;
    }
}

static bool extractEntry(const std::string &archive, const std::string &entry, const std::string &dest) {
    std::string raw;
    if (!FileSystem::readArchiveEntry(archive, entry, raw)) {
        return false;
    }

    FileSystem::makePath(dest, true);
    std::ofstream output(dest, std::ios::binary);
    output << raw;
    return true;
}

std::string ForgeInstaller::resolve(const std::string &installerUrl, const std::string &profilePath, nlohmann::json &profile) {
    const auto base = profilePath.substr(0, profilePath.size() - std::string(".json").size());
    const auto installer = base + "-installer.jar";
    if (!FileSystem::exists(installer) && !Loader::download(installerUrl, installer)) {
        return "could not download installer from " + installerUrl;
    }

    nlohmann::json installProfile;
    if (!readJsonEntry(installer, "install_profile.json", installProfile)) {
        return "installer at " + installer + " has no readable install_profile.json";
    }

    if (installProfile.contains("versionInfo")) {
        return resolveLegacy(installer, installProfile, profile);
    }
    return resolveModern(installer, base + "-data/", installProfile, profile);
}

std::string ForgeInstaller::resolveLegacy(const std::string &installer, const nlohmann::json &installProfile, nlohmann::json &profile) {
    const auto &versionInfo = installProfile["versionInfo"];
    const auto &install = installProfile["install"];
    const auto coordinate = install.value("path", "");

    if (!extractEntry(installer, install.value("filePath", ""), FileSystem::getLibraryDirectory() + Loader::getMavenPath(coordinate))) {
        return "could not extract " + install.value("filePath", "") + " from the Forge installer";
    }

    profile["libraries"] = nlohmann::json::array();
    for (const auto &lib : versionInfo.value("libraries", nlohmann::json::array())) {
        nlohmann::json entry = {{"name", lib["name"]}};
        if (lib.contains("url")) {
            entry["url"] = lib["url"];
        }
        if (lib["name"] == coordinate) {
            entry["downloads"]["artifact"]["url"] = "";
        }
        profile["libraries"].push_back(entry);
    }

    Loader::normalizeLibrariesForge(profile["libraries"], true);
    profile["mainClass"] = versionInfo["mainClass"];
    profile["minecraftArguments"] = versionInfo["minecraftArguments"];
    return "";
}

std::string ForgeInstaller::resolveModern(const std::string &installer, const std::string &dataDirectory,
    const nlohmann::json &installProfile, nlohmann::json &profile) {
    auto versionPath = installProfile.value("json", "/version.json");
    if (stringutils::starts_with(versionPath, "/")) {
        versionPath = versionPath.substr(1);
    }

    nlohmann::json version;
    if (!readJsonEntry(installer, versionPath, version)) {
        return "installer has no readable " + versionPath;
    }

    FileSystem::extractArchiveEntries(installer, "maven/", FileSystem::getLibraryDirectory());

    profile["libraries"] = version.value("libraries", nlohmann::json::array());
    Loader::normalizeLibrariesForge(profile["libraries"]);
    for (const auto &key : {"mainClass", "arguments", "minecraftArguments"}) {
        if (version.contains(key)) {
            profile[key] = version[key];
        }
    }

    profile["installer"] = FileSystem::getAbsolutePath(installer);
    profile["installLibraries"] = installProfile.value("libraries", nlohmann::json::array());
    Loader::normalizeLibrariesForge(profile["installLibraries"]);

    profile["processors"] = nlohmann::json::array();
    for (const auto &processor : installProfile.value("processors", nlohmann::json::array())) {
        if (processor.contains("sides")) {
            const auto sides = processor["sides"].get<std::vector<std::string>>();
            if (std::find(sides.begin(), sides.end(), "client") == sides.end()) {
                continue;
            }
        }
        profile["processors"].push_back(processor);
    }

    profile["data"] = nlohmann::json::object();
    const auto data = installProfile.value("data", nlohmann::json::object());
    for (const auto &entry : data.items()) {
        auto value = entry.value().value("client", "");
        if (stringutils::starts_with(value, "/")) {
            const auto dest = dataDirectory + value.substr(1);
            if (!extractEntry(installer, value.substr(1), dest)) {
                return "could not extract " + value + " from the installer";
            }
            value = "'" + FileSystem::getAbsolutePath(dest) + "'";
        }
        profile["data"][entry.key()] = value;
    }

    return "";
}

std::string ForgeInstaller::resolveArgument(const std::string &argument, const std::map<std::string, std::string> &variables) {
    if (argument.size() > 2 && argument.front() == '[' && argument.back() == ']') {
        return FileSystem::getLibraryDirectory() + Loader::getMavenPath(argument.substr(1, argument.size() - 2));
    }

    std::string result = argument;
    for (const auto &variable : variables) {
        stringutils::replace(result, "{" + variable.first + "}", variable.second);
    }
    return result;
}

std::string ForgeInstaller::getMainClass(const std::string &jar) {
    std::string manifest;
    if (!FileSystem::readArchiveEntry(jar, "META-INF/MANIFEST.MF", manifest)) {
        return "";
    }

    std::istringstream stream(manifest);
    std::string line;
    while (std::getline(stream, line)) {
        if (!stringutils::starts_with(line, "Main-Class:")) {
            continue;
        }
        auto value = line.substr(std::string("Main-Class:").size());
        value.erase(0, value.find_first_not_of(" \t"));
        value.erase(value.find_last_not_of(" \t\r\n") + 1);
        return value;
    }
    return "";
}

int ForgeInstaller::run(const std::vector<std::string> &args, std::string &output) {
    std::string command;
    for (const auto &arg : args) {
        command += "\"" + arg + "\" ";
    }
    command += "2>&1";

#ifdef _WIN32
    command = "\"" + command + "\"";
    FILE *pipe = _popen(command.c_str(), "r");
#else
    FILE *pipe = popen(command.c_str(), "r");
#endif
    if (pipe == nullptr) {
        return -1;
    }

    char buffer[512];
    while (fgets(buffer, sizeof(buffer), pipe) != nullptr) {
        output += buffer;
    }

#ifdef _WIN32
    return _pclose(pipe);
#else
    return pclose(pipe);
#endif
}

std::string ForgeInstaller::runProcessors(const Game::LaunchContext &data) {
    const auto &profile = data.loader;
    const auto minecraftVersion = data.version.value("id", "");

    std::map<std::string, std::string> variables;
    variables["SIDE"] = "client";
    variables["MINECRAFT_JAR"] = FileSystem::getAbsolutePath(FileSystem::getWorkingDirectory() + "versions/" + minecraftVersion + ".jar");
    variables["MINECRAFT_VERSION"] = minecraftVersion;
    variables["ROOT"] = FileSystem::getAbsolutePath(FileSystem::getWorkingDirectory());
    variables["INSTALLER"] = profile.value("installer", "");
    variables["LIBRARY_DIR"] = FileSystem::getLibraryDirectory();

    for (const auto &entry : profile["data"].items()) {
        const auto value = entry.value().get<std::string>();
        if (value.size() > 2 && value.front() == '\'' && value.back() == '\'') {
            variables[entry.key()] = value.substr(1, value.size() - 2);
        } else {
            variables[entry.key()] = resolveArgument(value, {});
        }
    }

#ifdef _WIN32
    const std::string separator = ";";
#else
    const std::string separator = ":";
#endif

    for (const auto &processor : profile["processors"]) {
        const auto jar = processor.value("jar", "");
        const auto jarPath = FileSystem::getLibraryDirectory() + Loader::getMavenPath(jar);
        const auto mainClass = getMainClass(jarPath);
        if (mainClass.empty()) {
            return "could not find the main class of processor " + jar;
        }

        std::string classpath = jarPath;
        for (const auto &lib : processor.value("classpath", nlohmann::json::array())) {
            classpath += separator + FileSystem::getLibraryDirectory() + Loader::getMavenPath(lib.get<std::string>());
        }

        std::vector<std::string> args = {FileSystem::getAbsolutePath(data.java->getPath()), "-cp", classpath, mainClass};
        for (const auto &arg : processor.value("args", nlohmann::json::array())) {
            args.push_back(resolveArgument(arg.get<std::string>(), variables));
        }

        Logger::log("loader", "Running processor %", {jar});
        std::string output;
        const int status = run(args, output);
        Logger::log("loader", "%", {output});
        if (status != 0) {
            return "processor " + jar + " failed with status " + std::to_string(status) + ", see the launcher log";
        }
    }

    return "";
}
} // namespace core
