#pragma once

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "../network/Http.hpp"

namespace core {
class VersionList {
public:
    struct VersionSnippet {
        std::string id;
        std::string url;
        std::string sha1;
        std::string releaseTime;
        std::string type;
        std::string phase;
        std::string pvn;
        std::string group;
        bool isDefault;
    };

    class Manifest {
    public:
        Manifest() = default;
        std::vector<VersionSnippet> versions;
        std::map<std::string, std::string> aliases;
        std::string release;
        std::string snapshot;

        VersionSnippet *get(const std::string &id);
        std::string resolve(const std::string &id) const;
        std::vector<std::string> getGroupNames(const std::string &id) const;
        bool download(const std::string &id, Http::Result &result);
        bool has(const std::string &id);
        std::map<std::string, VersionSnippet> getVersionsByPVN(const std::string &pvn) const;
    };

    static std::shared_ptr<Manifest> _manifestCache;
    static std::shared_ptr<Manifest> fetch();
};
} // namespace core
