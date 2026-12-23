#pragma once

#include <map>
#include <string>
#include <vector>

namespace core {
class PrismInstallation {
public:
    struct Entry {
        std::string path;
        std::string name;
        std::string version;
    };

    explicit PrismInstallation(const std::string &configPath);

    static bool isInstallation(const std::string &configPath);
    static std::vector<std::string> getDefaultPaths();

    bool isPrism() const;
    std::vector<Entry> getInstances() const;
    std::string getGroup(const std::string &instancePath) const;
    std::string getIcon(const std::string &key) const;
    std::string getJava(const std::map<std::string, std::string> &instanceConfig) const;
    void applyDefaults(std::map<std::string, std::string> &instanceConfig) const;

private:
    std::string getDirectory(const std::string &key, const std::string &fallback) const;
    std::string resolve(const std::string &path) const;

    std::string configPath;
    std::string root;
    std::map<std::string, std::string> config;
};
} // namespace core
