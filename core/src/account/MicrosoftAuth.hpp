#pragma once

#include <atomic>
#include <functional>
#include <string>
#include <utility>

#include <cpr/cpr.h>
#include <nlohmann/json.hpp>

#include "AuthResult.hpp"
#include "network/Http.hpp"

namespace core {
class MicrosoftAuth {
public:
    struct Response {
        std::string access_token;
        std::string refresh_token;
        std::string error_description;
    };

    struct XBLResponse {
        std::string token;
        std::string uhs;
    };

    struct MinecraftAccount {
        std::string id;
        std::string username;
    };

    struct DeviceResponse {
        std::string user_code;
        std::string device_code;
        std::string verification_uri;
        int expires_in = -1;
        int interval = -1;
        std::string error;
    };

    enum class Stage {
        WaitingForUser,
        AuthenticatingMicrosoft,
        AuthenticatingXboxLive,
        AuthenticatingMinecraft,
        FetchingXboxProfile,
        FetchingMinecraftProfile,
        Complete
    };

    using StageCallback = std::function<void(Stage)>;

    static DeviceResponse device();
    static std::shared_ptr<AuthResult> handleDeviceFlow(
        const DeviceResponse &res, const std::atomic_bool *cancel, const StageCallback &stageCallback = {});
    static std::string deviceToken(const DeviceResponse &deviceResponse, Response &msResponse, const std::atomic_bool *cancel,
        const StageCallback &stageCallback = {});
    static std::string checkToken(const cpr::Payload &payload, Response &res);

    explicit MicrosoftAuth(std::string refreshToken) : _refreshToken(std::move(refreshToken)) {}

    [[nodiscard]] std::shared_ptr<AuthResult> authenticate(const StageCallback &stageCallback = {}) const;

private:
    static void reportStage(const StageCallback &stageCallback, Stage stage);
    static std::shared_ptr<AuthResult> fail(const std::string &step, const std::string &error, const std::string &logDetail = "");
    static std::string firstLine(const std::string &text);

    static std::string microsoftRefreshToken(const std::string &refresh_token, Response &response);

    static XBLResponse xbl(const std::string &access_token, std::string &error);
    static std::string xsts(const std::string &xbl_token, const std::string &relyingParty, std::string &error);
    static std::string fetchXboxGamertag(const std::string &uhs, const std::string &xsts_token);
    static std::string minecraftXboxLogin(const std::string &uhs, const std::string &xsts_token, std::string &error);
    static MinecraftAccount minecraftProfile(const std::string &token, std::string &error);

    static bool readJson(const Http::Result &result, nlohmann::json &out, std::string &error);

    std::string _refreshToken;
};
} // namespace core
