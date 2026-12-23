#pragma once

#include <cstdint>
#include <memory>
#include <string>

#include <nlohmann/json.hpp>

namespace core {
class Settings {
public:
    struct DiscordRpc {
        bool enabled;
        bool showPlaytime;
        bool showAccount;
        bool serverShowPlaytime;
        bool serverShowAccount;
        bool showAddress;
        std::string details;
        std::string state;
        std::string serverDetails;
        std::string serverState;

        void read(const nlohmann::json &j);
        nlohmann::json toJson() const;
        nlohmann::json diff(const DiscordRpc &base) const;
    };

    Settings(Settings const &) = delete;
    Settings &operator=(Settings const &) = delete;

    std::string language;
    std::string theme;
    DiscordRpc discordRpc;
    bool onboardingCompleted;
    bool autoUpdate;
    bool crashReports;
    int64_t supportFirstSeen;
    int64_t supportLastShown;
    bool supportOptOut;

    void save() const;
    static std::shared_ptr<Settings> get();

private:
    Settings();
};
} // namespace core
