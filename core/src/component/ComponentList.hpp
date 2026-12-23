#pragma once

#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "../Game.hpp"
#include "../java/JavaList.hpp"

namespace core {
class ComponentList {
public:
    struct ArgRemoval {
        std::string value;
        bool removeNext = false;
    };

    struct Result {
        std::vector<std::string> jvmArgs;
        std::vector<std::string> gameArgs;
        std::vector<ArgRemoval> jvmArgRemovals;
        std::vector<ArgRemoval> gameArgRemovals;
    };

    struct Info {
        std::string id;
        std::string name;
        std::string latest;
        std::vector<std::string> versions;
    };

    static void apply(Game::LaunchContext &data, const std::string &stage, Result &result);
    static std::vector<Info> list(const std::shared_ptr<Instance> &instance, const std::string &minecraftVersion = "");
    static bool isApplicable(const std::string &id, const std::shared_ptr<Instance> &instance, const std::string &minecraftVersion = "");
    static JavaDefault getRecommendedJava(const std::shared_ptr<Instance> &instance, const std::string &minecraftVersion,
        const std::string &loaderUid, JavaDefault fallback);
    static nlohmann::json fetch(bool useCached = false);
    static bool matches(const nlohmann::json &component, const Game::LaunchContext &data) { return shouldApplyComponent(component, data); }
    static void applyArgRemovals(std::vector<std::string> &args, const std::vector<ArgRemoval> &removals);

private:
    struct MavenName {
        std::string group;
        std::string artifact;
        std::string version;
        std::string classifier;
        bool valid = false;
    };

    static MavenName parseMavenName(const nlohmann::json &lib);
    static std::string getLibraryPath(const nlohmann::json &lib);
    static bool regexMatches(const std::string &value, const std::string &pattern);
    static bool matcherMatches(const std::string &value, const nlohmann::json &matcher);
    static bool numberMatcherMatches(int value, const nlohmann::json &matcher);
    static std::string getVersionField(const Game::LaunchContext &data, const std::string &key);
    static bool libraryMatches(const nlohmann::json &lib, const nlohmann::json &match);
    static bool versionMatches(const nlohmann::json &versionRule, const Game::LaunchContext &data);
    static std::string resolveLibraryReference(const std::string &reference, const Game::LaunchContext &data);
    static std::string resolveLibraryReferences(const std::string &value, const Game::LaunchContext &data);
    static const nlohmann::json *getComponents(const nlohmann::json &manifest);
    static Game::LaunchContext makeContext(const std::shared_ptr<Instance> &instance, const std::string &minecraftVersion);
    static const nlohmann::json *getOps(const nlohmann::json &component, const Instance &instance);
    static bool shouldApplyComponent(const nlohmann::json &component, const Game::LaunchContext &data);
    static bool isRuleMet(const nlohmann::json &rule, const Game::LaunchContext &data);
    static void applyOp(const nlohmann::json &op, Game::LaunchContext &data, Result &result);
};
} // namespace core
