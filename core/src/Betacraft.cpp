#include "Betacraft.hpp"

#include <nlohmann/json.hpp>

#include "network/Http.hpp"

namespace core {
std::atomic<bool> Betacraft::online{true};

bool Betacraft::hasUpdate(std::string &updateVersion) {
    Http::Result result = Http::get("https://api.github.com/repos/betacraftuk/betacraft-launcher/releases?per_page=1");

    nlohmann::json json;
    if (!Http::parseJson(result, json) || !json.is_array() || json.empty()) {
        return true;
    }

    nlohmann::json latestRelease = json[0];
    if (latestRelease["target_commitish"] != "v2") {
        return true;
    }

    const std::string tagName = latestRelease["tag_name"];
    if (tagName.size() > 64) {
        return true;
    }

    updateVersion = tagName;
    return false;
}
} // namespace core
