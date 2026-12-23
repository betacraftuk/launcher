#include "ServerListBetacraft.hpp"

#include "Logger.hpp"
#include "network/Http.hpp"
#include "util/JsonUtils.hpp"

#define API_SERVER_LIST "https://api.betacraft.uk/v2/server_list"
#define SERVER_LIST_CACHE "server_list_cache.json"

namespace core {
bool ServerListBetacraft::serverListFromCache = false;

nlohmann::json ServerListBetacraft::Server::toJson() const {
    return {{"name", name},
        {"description", description},
        {"icon", icon},
        {"is_public", is_public},
        {"last_ping_time", last_ping_time},
        {"software", software.toJson()},
        {"max_players", max_players},
        {"online_players", online_players},
        {"players", Player::playersToJson(players)},
        {"category", category},
        {"game_version", game_version},
        {"protocol", protocol},
        {"socket", socket},
        {"online_mode", online_mode}};
}

std::shared_ptr<ServerListBetacraft::Server> ServerListBetacraft::Server::fromJson(const nlohmann::json &j) {
    auto server = std::make_shared<Server>();
    server->name = j.value("name", "unknown");
    server->description = j.value("description", "unknown");
    if (j.at("icon").is_null()) {
        server->icon = "";
    } else {
        server->icon = j.value("icon", "");
    }
    server->is_public = j.value("is_public", true);
    server->last_ping_time = j.value("last_ping_time", static_cast<uint64_t>(0));
    server->software = ServerSoftware::fromJson(j.value("software", nlohmann::json()));
    server->max_players = j.value("max_players", -1);
    server->online_players = j.value("online_players", -1);
    server->players = Player::playersFromJson(j.value("players", nlohmann::json()));
    server->category = j.value("category", "unknown");
    server->game_version = j.value("game_version", "unknown");
    server->protocol = j.value("protocol", "unknown");
    server->socket = j.value("socket", "unknown");
    server->online_mode = j.value("online_mode", false);

    if (j.contains("mods") && j.at("mods").is_array() && !j.at("mods").empty()) {
        server->isModded = true;
    }
    return server;
}

nlohmann::json ServerListBetacraft::Player::toJson() const {
    return {{"username", username}};
}

ServerListBetacraft::Player ServerListBetacraft::Player::fromJson(const nlohmann::json &j) {
    Player player;
    player.username = j.at("username");
    return player;
}

nlohmann::json ServerListBetacraft::ServerSoftware::toJson() const {
    return {{"name", name}, {"version", version}};
}

ServerListBetacraft::ServerSoftware ServerListBetacraft::ServerSoftware::fromJson(const nlohmann::json &j) {
    ServerSoftware software;
    software.name = j.at("name");
    software.version = j.at("version");
    return software;
}

nlohmann::json ServerListBetacraft::Player::playersToJson(const std::vector<Player> &vector) {
    nlohmann::json json;

    for (const auto &item : vector) {
        json.push_back(item.toJson());
    }

    return json;
}

std::vector<ServerListBetacraft::Player> ServerListBetacraft::Player::playersFromJson(const nlohmann::json &j) {
    std::vector<Player> players;

    for (const auto &item : j) {
        players.push_back(fromJson(item));
    }

    return players;
}

void ServerListBetacraft::cacheServerList(const std::vector<Server> &servers) {
    nlohmann::json arr = nlohmann::json::array();
    for (const auto &s : servers) {
        arr.push_back(s.toJson());
    }
    jsonutils::writeFile(SERVER_LIST_CACHE, arr);
}

std::vector<ServerListBetacraft::Server> ServerListBetacraft::getCachedServerList() {
    std::vector<Server> servers;
    nlohmann::json j;
    jsonutils::readFile(SERVER_LIST_CACHE, j);
    if (!j.is_array()) {
        return servers;
    }
    for (const auto &item : j) {
        try {
            servers.push_back(*Server::fromJson(item));
        } catch (...) {
        }
    }
    return servers;
}

std::vector<ServerListBetacraft::Server> ServerListBetacraft::getServerList() {
    try {
        Http::Result result = Http::get(API_SERVER_LIST);

        nlohmann::json json;
        if (Http::parseJson(result, json)) {
            if (json.is_array()) {
                std::vector<Server> serverList;
                for (const auto &item : json) {
                    try {
                        serverList.push_back(*Server::fromJson(item));
                    } catch (const std::exception &e) {
                        Logger::log("server", "Failed to read remote server entry: %", {e.what()});
                    } catch (...) {
                    }
                }
                cacheServerList(serverList);
                serverListFromCache = false;
                return serverList;
            }
        }
    } catch (...) {
    }

    serverListFromCache = true;
    return getCachedServerList();
}
} // namespace core
