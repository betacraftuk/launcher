#pragma once

#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace core {
class Asset {
public:
    std::string objectId;
    std::string hash;
    std::string baseUrl;
    uint64_t size;

    Asset(std::string objectId, std::string hash, std::string baseUrl, uint64_t size) :
        objectId(std::move(objectId)), hash(std::move(hash)), baseUrl(std::move(baseUrl)), size(size) {}
};

class AssetIndex {
public:
    std::string id;
    std::vector<Asset> objects;
    bool map_to_resources;

    AssetIndex() : map_to_resources(false) {}
    AssetIndex(std::string id, std::vector<Asset> objects, bool map_to_resources) :
        id(std::move(id)), objects(std::move(objects)), map_to_resources(map_to_resources) {}

    static std::shared_ptr<AssetIndex> load(const nlohmann::json &data);
};
} // namespace core
