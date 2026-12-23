#pragma once

#include <map>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "../Game.hpp"

namespace core {
class ForgeInstaller {
public:
    static std::string resolve(const std::string &installerUrl, const std::string &profilePath, nlohmann::json &profile);
    static std::string runProcessors(const Game::LaunchContext &data);

private:
    static std::string resolveLegacy(const std::string &installer, const nlohmann::json &installProfile, nlohmann::json &profile);
    static std::string resolveModern(const std::string &installer, const std::string &dataDirectory, const nlohmann::json &installProfile,
        nlohmann::json &profile);
    static std::string resolveArgument(const std::string &argument, const std::map<std::string, std::string> &variables);
    static std::string getMainClass(const std::string &jar);
    static int run(const std::vector<std::string> &args, std::string &output);
};
} // namespace core
