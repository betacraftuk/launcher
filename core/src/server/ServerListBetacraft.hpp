#pragma once
#include <memory>
#include <string>
#include <vector>

#include "nlohmann/json.hpp"

namespace core {
class ServerListBetacraft {
public:
    class Player {
    public:
        std::string username;

        nlohmann::json toJson() const;

        static Player fromJson(const nlohmann::json &j);
        static nlohmann::json playersToJson(const std::vector<Player> &vector);
        static std::vector<Player> playersFromJson(const nlohmann::json &j);
    };

    class ServerSoftware {
    public:
        std::string name;
        std::string version;

        nlohmann::json toJson() const;

        static ServerSoftware fromJson(const nlohmann::json &j);
    };

    class Server {
    public:
        std::string name;
        std::string description;
        std::string icon;
        bool is_public = true;
        uint64_t last_ping_time = 0;
        ServerSoftware software;
        int max_players = -1;
        int online_players = -1;
        std::vector<Player> players;
        std::string category;
        std::string game_version;
        std::string protocol;
        std::string socket;
        bool online_mode = true;

        bool isModded = false;

        nlohmann::json toJson() const;

        static std::shared_ptr<Server> fromJson(const nlohmann::json &j);
    };

    static bool serverListFromCache;
    static std::vector<Server> getServerList();

private:
    static std::vector<Server> getCachedServerList();
    static void cacheServerList(const std::vector<Server> &servers);
};
} // namespace core
