#pragma once

#include <cstdint>
#include <functional>
#include <string>

namespace core {
namespace updater {
struct UpdateAsset {
    std::string name;
    std::string url;
    uint64_t size = 0;
    std::string sha256;
};

struct UpdateInfo {
    std::string version;
    std::string notesUrl;
    UpdateAsset asset;
};

struct CheckResult {
    bool ok = false;
    bool updateAvailable = false;
    UpdateInfo info;
    std::string error;
};

class Updater {
public:
    static CheckResult checkForUpdate(const std::string &currentVersion);
    static bool downloadUpdate(
        const UpdateInfo &info, const std::string &destination, std::string &error,
        const std::function<bool(uint64_t, uint64_t)> &progress = nullptr
    );
};
} // namespace updater
} // namespace core
