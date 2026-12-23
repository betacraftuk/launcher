#pragma once

#include <string>
#include <utility>

#include <nlohmann/json.hpp>

#include "Game.hpp"
#include "java/JavaList.hpp"

namespace core {
class Version {
public:
    class Downloadable {
    public:
        std::string sha1;
        std::string url;
        int size;
    };

    class AssetIndexData : public Downloadable {
    public:
        std::string id;
        int totalSize;

        AssetIndexData(std::string id, const std::string &sha1, const std::string &url, const int size, const int totalSize) :
            Downloadable{sha1, url, size}, id(std::move(id)), totalSize(totalSize) {}
    };

    explicit Version(const std::string &versionId);
    explicit Version(nlohmann::json j) : data(std::move(j)) {}

    bool hasMinecraftArgumentsString() const { return this->data.find("minecraftArguments") != this->data.end(); }
    std::vector<std::string> getJvmArguments(Game::LaunchContext &data) const;
    std::vector<std::string> getGameArguments(Game::LaunchContext &data) const;
    JavaDefault getRecommendedMajorJava() const;

private:
    nlohmann::json data;
    bool readVersionJson(const std::string &path);
};
} // namespace core
