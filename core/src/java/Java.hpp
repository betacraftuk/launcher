#pragma once

#include <nlohmann/json.hpp>

namespace core {
class Java {
public:
    struct MCVersionJavaRequirement {
        int advisedMaxVersion;
        int minVersion;
    };

    Java() = default;

    explicit Java(const nlohmann::json &j);

    Java(std::string path, std::string fullVersion, std::string vendor, std::string arch) :
        path(std::move(path)), fullVersion(std::move(fullVersion)), vendor(std::move(vendor)), arch(std::move(arch)),
        majorVersion(readMajor(this->fullVersion)), minorVersion(readMinor(this->fullVersion)), patchVersion(readPatch(this->fullVersion)) {
    }

    std::string getPath() const { return this->path; }
    int getMajorVersion() const { return this->majorVersion; }
    int getMinorVersion() const { return this->minorVersion; }
    int getPatchVersion() const { return this->patchVersion; }
    std::string getFullVersion() const { return this->fullVersion; }
    std::string getVendor() const { return this->vendor; }
    std::string getArch() const { return this->arch; }

    nlohmann::json toJson() const;
    std::shared_ptr<Java> clone() const;

    static std::shared_ptr<Java> identify(const std::string &path);
    static int readMajor(const std::string &full);
    static int readMinor(const std::string &full);
    static int readPatch(const std::string &full);
    static std::string convertArch(const std::string &javaArch);

    static void toJson(const Java &java, nlohmann::json &json);

protected:
    std::string path;
    std::string fullVersion;
    std::string vendor;
    std::string arch;
    int majorVersion = -1;
    int minorVersion = -1;
    int patchVersion = -1;
};
} // namespace core
