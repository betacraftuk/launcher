#pragma once

#include <string>

#include <nlohmann/json.hpp>

#define DEMO_ACCOUNT_UUID "00000000-0000-0000-0000-000000000000"

namespace core {
class Account {
public:
    enum class Type {
        UNKNOWN = -1,
        OFFLINE = 0,
        MICROSOFT = 1,
    };

    Account() :
        uuid(DEMO_ACCOUNT_UUID), xboxTag("-"), username("Player"), minecraftAccessToken("-"), lastRefreshed(0), type(Type::UNKNOWN) {}

    Account(std::string uuid, std::string xboxTag, std::string username, std::string accessToken, std::string refreshToken,
        std::string minecraftAccessToken, Type type, uint64_t lastRefreshed) :
        uuid(std::move(uuid)), xboxTag(std::move(xboxTag)), username(std::move(username)), accessToken(std::move(accessToken)),
        refreshToken(std::move(refreshToken)), minecraftAccessToken(std::move(minecraftAccessToken)), lastRefreshed(lastRefreshed),
        type(type) {}

    explicit Account(const nlohmann::json &j);

    const std::string &getUuid() const { return uuid; }
    const std::string &getGamerTag() const { return xboxTag; }
    const std::string &getUsername() const { return username; }
    const std::string &getAccessToken() const { return accessToken; }
    const std::string &getRefreshToken() const { return refreshToken; }
    const std::string &getMinecraftAccessToken() const { return minecraftAccessToken; }

    uint64_t getLastRefreshed() const { return lastRefreshed; }
    Type getType() const { return type; }
    bool shouldRefresh() const;

    nlohmann::json toJson() const;

    void updateFrom(const Account &other, uint64_t refreshedAt) {
        xboxTag = other.xboxTag;
        accessToken = other.accessToken;
        minecraftAccessToken = other.minecraftAccessToken;
        refreshToken = other.refreshToken;
        username = other.username;
        lastRefreshed = refreshedAt;
    }

private:
    std::string uuid;
    std::string xboxTag;
    std::string username;
    std::string accessToken;
    std::string refreshToken;
    std::string minecraftAccessToken;
    uint64_t lastRefreshed;
    Type type;
};
} // namespace core
