#include "Account.hpp"

#include "util/FileSystem.hpp"

namespace core {
Account::Account(const nlohmann::json &j) :
    uuid(j.value("uuid", "")), xboxTag(j.value("xboxTag", "")), username(j.value("username", "")), accessToken(j.value("access_token", "")),
    refreshToken(j.value("refresh_token", "")), minecraftAccessToken(j.value("minecraft_access_token", "")),
    lastRefreshed(j.value("last_refreshed", static_cast<uint64_t>(0))), type(static_cast<Type>(j.value("account_type", -1))) {}

nlohmann::json Account::toJson() const {
    return {
        {"uuid", this->uuid},
        {"xboxTag", this->xboxTag},
        {"username", this->username},
        {"minecraft_access_token", this->minecraftAccessToken},
        {"access_token", this->accessToken},
        {"refresh_token", this->refreshToken},
        {"account_type", this->type},
        {"last_refreshed", this->lastRefreshed},
    };
}

bool Account::shouldRefresh() const {
    // a Minecraft access token has a 24-hour life
    return this->lastRefreshed + 24 * 60 * 60 < FileSystem::now();
}
} // namespace core
