#include "Java.hpp"

#include <memory>

#include <cpr/cpr.h>

#include "../Logger.hpp"
#include "../util/StringUtils.hpp"

namespace core {
Java::Java(const nlohmann::json &j) :
    path(j.value("path", "unknown")), fullVersion(j.value("full_version", "unknown")), vendor(j.value("vendor", "unknown")),
    arch(j.value("arch", "unknown")), majorVersion(readMajor(this->fullVersion)), minorVersion(readMinor(this->fullVersion)),
    patchVersion(readPatch(this->fullVersion)) {}

std::string Java::convertArch(const std::string &javaArch) {
    if (javaArch == "x86") {
        return "x86_32";
    }
    if (javaArch == "amd64") {
        return "x86_64";
    }
    if (javaArch == "ppc") {
        return "ppc32";
    }

    return javaArch;
}

std::string stripVersion(const std::string &raw) {
    if (raw.find('-') != std::string::npos) {
        std::vector<std::string> hyphenSplit;
        stringutils::split(raw, '-', hyphenSplit);

        return hyphenSplit[0];
    }

    return raw;
}

int Java::readPatch(const std::string &full) {
    // 17 -> 0
    // 17.0.1 -> 1
    // 17.1 -> 0 (theoretical, made up version)
    // 17.1.0 -> 0 (theoretical, made up version)
    // 17.1.2 -> 2 (theoretical, made up version)
    // 1.4.0 -> 0
    // 1.4.0_04 -> 4
    // 1.4.2 -> 0
    // 1.4.2_30 -> 30
    if (full == "unknown") {
        return -1;
    }

    const std::string cleanVersion = stripVersion(full);

    if (stringutils::is_number(cleanVersion)) { // first release of java 9 or later, no patches
        return 0;
    }

    std::vector<std::string> dotSplit;

    stringutils::split(cleanVersion, '.', dotSplit);

    if (dotSplit.empty()) {
        // don't know what this is
        Logger::log("java", "Couldn't read the major version: empty version string");
        return -1;
    }

    const auto patch = dotSplit[dotSplit.size() - 1];

    if (stringutils::starts_with(patch, "0_") || stringutils::starts_with(patch, "1_") || stringutils::starts_with(patch, "2_") ||
        stringutils::starts_with(patch, "3_") || stringutils::starts_with(patch, "4_")) {
        // At this point we are dealing with something like '0_04'
        return std::stoi(patch.substr(2));
    }

    if (patch.length() == 1 && stringutils::starts_with(cleanVersion, "1.")) {
        // At this point we are dealing with something like '1.8.0' or '1.4.2'
        // first release of java 1.8.0 or earlier, no patch
        return 0;
    }
    // At this point we have the patch number isolated
    return std::stoi(dotSplit[2]);
}

int Java::readMinor(const std::string &full) {
    // 17 -> 0
    // 17.0.1 -> 0
    // 17.1 -> 1 (theoretical, made up version)
    // 17.1.0 -> 1 (theoretical, made up version)
    // 17.1.2 -> 1 (theoretical, made up version)
    // 1.4.0 -> 0
    // 1.4.0_04 -> 0
    // 1.4.2 -> 2
    // 1.4.2_30 -> 2
    if (full == "unknown") {
        return -1;
    }

    const std::string cleanVersion = stripVersion(full);

    if (stringutils::is_number(cleanVersion)) {
        // first release of java 9 or later, no minor version
        // something like '9' or '17'
        return 0;
    }

    std::vector<std::string> dotSplit;

    stringutils::split(cleanVersion, '.', dotSplit);

    if (dotSplit.empty()) {
        // don't know what this is
        Logger::log("java", "Couldn't read the major version: empty version string");
        return -1;
    }

    if (stringutils::starts_with(cleanVersion, "1.")) {
        if (stringutils::is_number(dotSplit[2])) {
            // first release of a minor version of java 1.4.2 or earlier, no patch to deal with
            return std::stoi(dotSplit[2]);
        }

        // At this point, we are dealing with something like '2_30' in splitted[2]
        // We need to extract '2' out of it and discard the rest
        std::vector<std::string> underscoreSplit;
        stringutils::split(dotSplit[2], '_', underscoreSplit);

        if (dotSplit.empty()) {
            // Turns out we weren't dealing with '2_30', don't know what this is
            Logger::log("java", "Couldn't read the major version: empty version string");
            return -1;
        }

        return std::stoi(underscoreSplit[0]);
    }
    // At this point we have the patch number isolated
    return std::stoi(dotSplit[1]);
}

int Java::readMajor(const std::string &full) {
    // 17 -> 17
    // 17.0.1 -> 17
    // 17.1 -> 17 (theoretical, made up version)
    // 17.1.0 -> 17 (theoretical, made up version)
    // 17.1.2 -> 17 (theoretical, made up version)
    // 1.4.0 -> 4
    // 1.4.0_04 -> 4
    // 1.4.2 -> 4
    // 1.4.2_30 -> 4
    if (full == "unknown") {
        return -1;
    }

    const std::string cleanVersion = stripVersion(full);

    if (stringutils::is_number(cleanVersion)) { // first release of java 9 or later, no patches
        return std::stoi(cleanVersion);
    }

    std::vector<std::string> dotSplit;

    stringutils::split(cleanVersion, '.', dotSplit);

    if (dotSplit.empty()) {
        // don't know what this is
        Logger::log("java", "Couldn't read the major version: empty version string");
        return -1;
    }

    if (stringutils::starts_with(cleanVersion, "1.")) {
        return std::stoi(dotSplit[1]);
    }
    return std::stoi(dotSplit[0]);
}

std::shared_ptr<Java> Java::identify(const std::string &path) {
    char buff[512];

    std::string command = "\"" + path + R"(" -classpath "java/javaver.jar" JavaVer 2>&1)";

    // TODO: handle with errno?
#ifdef _WIN32
    // TODO: rewrite using Win32 API
    command = "\"" + command + "\"";

    auto closePipe = [](FILE *pipe) {
        if (pipe != nullptr)
            _pclose(pipe);
    };
    FILE *rawPipe = _popen(command.c_str(), "r");
#else
    auto closePipe = [](FILE *pipe) {
        if (pipe != nullptr)
            pclose(pipe);
    };
    FILE *rawPipe = popen(command.c_str(), "r");
#endif
    std::unique_ptr<FILE, decltype(closePipe)> fp(rawPipe, closePipe);

    if (fp == nullptr) {
        // TODO: behavior changed, now can return nullptr
        return {nullptr};
    }

    auto java = std::make_shared<Java>();
    java->path = path;

    for (int i = 0; i < 3; i++) {
        if (fgets(buff, sizeof(buff), fp.get()) == nullptr) {
            // fail, probably
            return {nullptr};
        }

        std::string line(buff);
        if (line.find('=') == std::string::npos) {
            continue;
        }

        std::vector<std::string> kv;
        stringutils::split(line, '=', kv);

        std::string key = kv[0];
        std::string val = kv[1];
        // fgets keeps endlines
        val.erase(val.find_last_not_of("\n\r\t") + 1);

        if (key == "version") {
            java->fullVersion = val;
            java->majorVersion = readMajor(val);
            java->minorVersion = readMinor(val);
            java->patchVersion = readPatch(val);
        } else if (key == "arch") {
            java->arch = convertArch(val);
        } else if (key == "vendor") {
            java->vendor = val;
        }
    }

    return java;
}

std::shared_ptr<Java> Java::clone() const {
    return std::make_shared<Java>(path, fullVersion, vendor, arch);
}

nlohmann::json Java::toJson() const {
    nlohmann::json j;
    toJson(*this, j);
    return j;
}

void Java::toJson(const Java &java, nlohmann::json &json) {
    json["full_version"] = java.getFullVersion();
    json["arch"] = java.getArch();
    json["vendor"] = java.getVendor();
    json["path"] = java.getPath();
}
} // namespace core
