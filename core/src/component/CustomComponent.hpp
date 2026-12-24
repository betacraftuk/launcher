#pragma once

#include <string>

#include <nlohmann/json.hpp>

#include "../Game.hpp"

namespace core {
class CustomComponent {
public:
    static bool read(const std::string &path, nlohmann::json &component);
    static nlohmann::json normalize(const nlohmann::json &component);
    static std::string getName(const nlohmann::json &component, const std::string &file);
    static std::string getVersion(const nlohmann::json &component);
    static int getRecommendedJava(const std::shared_ptr<Instance> &instance);
    static void apply(Game::LaunchContext &data, bool base);

private:
    static bool isBase(const nlohmann::json &component);
    static bool replacesLwjgl(const nlohmann::json &component);
    static void stripLwjgl(nlohmann::json &version);
};
} // namespace core
