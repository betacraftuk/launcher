#include "AssetIndex.hpp"

#include "../Betacraft.hpp"
#include "../Logger.hpp"
#include "../network/Http.hpp"
#include "../util/FileSystem.hpp"

namespace core {

void placeAssetObjectsInto(const nlohmann::json &objects, std::vector<Asset> &assets) {
    for (auto &element : objects.items()) {
        std::string object_id = element.key();
        const auto &object = element.value();
        std::string hash = object["hash"];
        std::string defaultUrl = "https://resources.download.minecraft.net/" + hash.substr(0, 2) + "/" + hash;
        std::string base_url = object.value("url", defaultUrl);
        uint64_t size = object["size"].get<uint64_t>();

        assets.emplace_back(object_id, hash, base_url, size);
    }
}

std::vector<Asset> getAssetObjects(const nlohmann::json &jsonData) {
    std::vector<Asset> assets;

    if (jsonData.contains("objects")) {
        placeAssetObjectsInto(jsonData["objects"], assets);
    }

    if (jsonData.contains("custom")) {
        placeAssetObjectsInto(jsonData["custom"], assets);
    }

    return assets;
}

std::shared_ptr<AssetIndex> AssetIndex::load(const nlohmann::json &data) {
    const auto aiId = data["id"].get<std::string>();
    std::string stringAssetIndex;
    std::string pathToIndexes = FileSystem::getGameDataDirectory() + "assets/indexes/";
    FileSystem::makePath(pathToIndexes, false);
    std::string jsonLoc = pathToIndexes + aiId + ".json";

    if (Betacraft::online && (!FileSystem::exists(jsonLoc) || FileSystem::getSize(jsonLoc) != data["size"].get<uint64_t>())) {
        Http::DownloadOptions options;
        options.size = data["size"].get<uint64_t>();
        options.sha1 = data.value("sha1", "");
        options.attempts = 3;
        if (!Http::download(data["url"].get<std::string>(), jsonLoc, options).ok() && !FileSystem::exists(jsonLoc)) {
            return std::make_shared<AssetIndex>();
        }
    }

    std::ifstream json_file(jsonLoc);
    stringAssetIndex.assign(std::istreambuf_iterator<char>(json_file), std::istreambuf_iterator<char>());
    if (stringAssetIndex.empty()) {
        Logger::log("assets", "Asset index is empty: %", {jsonLoc});
        return std::make_shared<AssetIndex>();
    }

    nlohmann::json jsonData;
    try {
        jsonData = nlohmann::json::parse(stringAssetIndex);
    } catch (const nlohmann::json::parse_error &e) {
        Logger::log("assets", "Failed to parse asset index %: %", {jsonLoc, e.what()});
        return std::make_shared<AssetIndex>();
    }

    return std::make_shared<AssetIndex>(aiId, getAssetObjects(jsonData), jsonData.value("map_to_resources", false));
}
} // namespace core
