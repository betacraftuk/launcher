#include "MicrosoftAuth.hpp"

#include <string>
#include <thread>

#include <cpr/cpr.h>
#include <nlohmann/json.hpp>

#include "../Logger.hpp"
#include "AuthResult.hpp"
#include "util/FileSystem.hpp"

namespace core {
const std::string API_MICROSOFT_DEVICECODE = "https://login.microsoftonline.com/consumers/oauth2/v2.0/devicecode";
const std::string API_MICROSOFT_TOKEN = "https://login.microsoftonline.com/consumers/oauth2/v2.0/token";

const std::string API_XBOX_XBL = "https://user.auth.xboxlive.com/user/authenticate";
const std::string API_XBOX_XSTS = "https://xsts.auth.xboxlive.com/xsts/authorize";
const std::string API_XBOX_PROFILE = "https://profile.xboxlive.com/users/me/profile/settings";
const std::string XSTS_XBOX_PARTY = "http://xboxlive.com";

const std::string XSTS_MINECRAFT_PARTY = "rp://api.minecraftservices.com/";
const std::string API_MINECRAFT = "https://api.minecraftservices.com/authentication/login_with_xbox";
const std::string API_MINECRAFT_PROFILE = "https://api.minecraftservices.com/minecraft/profile";

MicrosoftAuth::DeviceResponse MicrosoftAuth::device() {
    DeviceResponse res;

    Logger::log("auth", "Requesting a Microsoft device code");

    const cpr::Payload payload{{"client_id", API_MICROSOFT_CLIENT_ID}, {"scope", "XboxLive.signin offline_access"}};
    nlohmann::json json;
    if (!readJson(Http::post(API_MICROSOFT_DEVICECODE, payload), json, res.error)) {
        Logger::log("auth", "Couldn't request a device code: %", {res.error});
        return res;
    }

    res.user_code = json.value("user_code", "");
    res.device_code = json.value("device_code", "");
    res.verification_uri = json.value("verification_uri", "");
    res.expires_in = json.value("expires_in", 0);
    res.interval = json.value("interval", 0);
    if (res.device_code.empty()) {
        res.error = json.value("error", "temporarily_unavailable");
        Logger::log("auth", "Couldn't request a device code: % (%)", {res.error, firstLine(json.value("error_description", ""))});
    }

    return res;
}

void MicrosoftAuth::reportStage(const StageCallback &stageCallback, Stage stage) {
    switch (stage) {
        case Stage::AuthenticatingMicrosoft:
            Logger::log("auth", "Authenticating with Microsoft");
            break;
        case Stage::AuthenticatingXboxLive:
            Logger::log("auth", "Authenticating with Xbox Live");
            break;
        case Stage::AuthenticatingMinecraft:
            Logger::log("auth", "Authenticating with Minecraft");
            break;
        case Stage::FetchingXboxProfile:
            Logger::log("auth", "Fetching the Xbox profile");
            break;
        case Stage::FetchingMinecraftProfile:
            Logger::log("auth", "Fetching the Minecraft profile");
            break;
        default:
            break;
    }

    if (stageCallback) {
        stageCallback(stage);
    }
}

std::shared_ptr<AuthResult> MicrosoftAuth::fail(const std::string &step, const std::string &error, const std::string &logDetail) {
    if (logDetail.empty()) {
        Logger::log("auth", "% failed: %", {step, error});
    } else {
        Logger::log("auth", "% failed: % (%)", {step, error, logDetail});
    }

    return std::make_shared<AuthResult>(nullptr, error);
}

std::string MicrosoftAuth::firstLine(const std::string &text) {
    return text.substr(0, text.find_first_of("\r\n"));
}

std::shared_ptr<AuthResult> MicrosoftAuth::handleDeviceFlow(
    const DeviceResponse &res, const std::atomic_bool *cancel, const StageCallback &stageCallback) {
    Response msResponse;
    auto result = deviceToken(res, msResponse, cancel, stageCallback);
    if (!result.empty()) {
        return std::make_shared<AuthResult>(nullptr, result);
    }

    const MicrosoftAuth msAuth(msResponse.refresh_token);
    auto authResult = msAuth.authenticate(stageCallback);

    return authResult;
}

std::string MicrosoftAuth::deviceToken(
    const DeviceResponse &deviceResponse, Response &msResponse, const std::atomic_bool *cancel, const StageCallback &stageCallback) {
    reportStage(stageCallback, Stage::WaitingForUser);
    Logger::log("auth", "Waiting for sign in (code expires in %s)", {std::to_string(deviceResponse.expires_in)});

    const cpr::Payload payload = {{"grant_type", "urn:ietf:params:oauth:grant-type:device_code"},
        {"client_id", API_MICROSOFT_CLIENT_ID},
        {"device_code", deviceResponse.device_code}};

    std::string result = checkToken(payload, msResponse);
    while (result == "authorization_pending" && (cancel == nullptr || !cancel->load())) {
        std::this_thread::sleep_for(std::chrono::seconds(deviceResponse.interval));

        if (cancel != nullptr && cancel->load()) {
            break;
        }

        result = checkToken(payload, msResponse);
    }

    if (cancel != nullptr && cancel->load()) {
        Logger::log("auth", "Sign-in canceled");
    } else if (result.empty()) {
        Logger::log("auth", "Microsoft sign-in approved");
    } else {
        fail("Microsoft sign-in", result, firstLine(msResponse.error_description));
    }

    return result;
}

MicrosoftAuth::XBLResponse MicrosoftAuth::xbl(const std::string &access_token, std::string &error) {
    XBLResponse res;

    nlohmann::json properties = {{"AuthMethod", "RPS"}, {"SiteName", "user.auth.xboxlive.com"}, {"RpsTicket", "d=" + access_token}};

    const nlohmann::json data = {{"Properties", properties}, {"RelyingParty", "http://auth.xboxlive.com"}, {"TokenType", "JWT"}};

    nlohmann::json json;
    if (!readJson(Http::post(API_XBOX_XBL, cpr::Body{data.dump()}, cpr::Header{{"Content-Type", "application/json"}}), json, error)) {
        return res;
    }

    res.token = json.value("Token", "");

    const auto displayClaims = json.value("DisplayClaims", nlohmann::json::object());
    const auto xui = displayClaims.value("xui", nlohmann::json::array());
    if (xui.is_array() && !xui.empty() && xui[0].is_object()) {
        res.uhs = xui[0].value("uhs", "");
    }

    return res;
}

std::string MicrosoftAuth::xsts(const std::string &xbl_token, const std::string &relyingParty, std::string &error) {
    nlohmann::json properties = {{"SandboxId", "RETAIL"}, {"UserTokens", nlohmann::json::array({xbl_token})}};

    const nlohmann::json data = {{"Properties", properties}, {"RelyingParty", relyingParty}, {"TokenType", "JWT"}};

    nlohmann::json json;
    if (!readJson(Http::post(API_XBOX_XSTS, cpr::Body{data.dump()}, cpr::Header{{"Content-Type", "application/json"}}), json, error)) {
        return "";
    }

    const auto token = json.value("Token", "");
    if (token.empty() && json.contains("XErr")) {
        Logger::log("auth", "XSTS denied for %: XErr % (%)", {relyingParty, json["XErr"].dump(), json.value("Message", "")});
    }

    return token;
}

std::string MicrosoftAuth::fetchXboxGamertag(const std::string &uhs, const std::string &xsts_token) {
    Http::Result result = Http::get(API_XBOX_PROFILE + "?settings=Gamertag",
        cpr::Header{{"Content-Type", "application/json"},
            {"x-xbl-contract-version", "2"},
            {"Authorization", "XBL3.0 x=" + uhs + ";" + xsts_token}});

    nlohmann::json json;
    if (!Http::parseJson(result, json)) {
        return "";
    }

    try {
        return json.at("profileUsers").at(0).at("settings").at(0).value("value", "");
    } catch (const nlohmann::json::exception &e) {
        Logger::log("auth", "Unexpected Xbox profile response: %", {e.what()});
        return "";
    }
}

std::string MicrosoftAuth::microsoftRefreshToken(const std::string &refresh_token, Response &response) {
    const cpr::Payload payload = {
        {"grant_type", "refresh_token"}, {"client_id", API_MICROSOFT_CLIENT_ID}, {"refresh_token", refresh_token}};

    return checkToken(payload, response);
}

std::shared_ptr<AuthResult> MicrosoftAuth::authenticate(const StageCallback &stageCallback) const {
    if (API_MICROSOFT_CLIENT_ID[0] == '\0') {
        return fail("Authentication", "no microsoft client id");
    }

    reportStage(stageCallback, Stage::AuthenticatingMicrosoft);

    Response msResponse;
    auto error = microsoftRefreshToken(_refreshToken, msResponse);
    if (!error.empty()) {
        return fail("Microsoft authentication", error, firstLine(msResponse.error_description));
    }

    if (msResponse.access_token.empty() || msResponse.refresh_token.empty()) {
        return fail("Microsoft authentication", "microsoftRefreshToken - access_token or refresh_token is empty");
    }

    reportStage(stageCallback, Stage::AuthenticatingXboxLive);

    const auto &xbl_response = xbl(msResponse.access_token, error);
    if (!error.empty()) {
        return fail("Xbox Live authentication", error);
    }
    if (xbl_response.token.empty() || xbl_response.uhs.empty()) {
        return fail("Xbox Live authentication", "xbl - xbl token or uhs empty");
    }

    reportStage(stageCallback, Stage::AuthenticatingMinecraft);

    const auto &xsts_token_mc = xsts(xbl_response.token, XSTS_MINECRAFT_PARTY, error);
    if (!error.empty()) {
        return fail("Minecraft XSTS authorization", error);
    }
    if (xsts_token_mc.empty()) {
        return fail("Minecraft XSTS authorization", "xsts - xsts_token_mc is empty");
    }

    const auto minecraft_token = minecraftXboxLogin(xbl_response.uhs, xsts_token_mc, error);
    if (!error.empty()) {
        return fail("Minecraft authentication", error);
    }
    if (minecraft_token.empty()) {
        return fail("Minecraft authentication", "minecraftXboxLogin - minecraft_token is empty");
    }

    reportStage(stageCallback, Stage::FetchingXboxProfile);

    const auto &xsts_token_xbox = xsts(xbl_response.token, XSTS_XBOX_PARTY, error);
    if (!error.empty()) {
        return fail("Xbox XSTS authorization", error);
    }
    if (xsts_token_xbox.empty()) {
        return fail("Xbox XSTS authorization", "xsts - xsts_token_xbox is empty");
    }

    const auto xbox_gamertag = fetchXboxGamertag(xbl_response.uhs, xsts_token_xbox);
    if (xbox_gamertag.empty()) {
        Logger::log("auth", "Couldn't read the Xbox gamertag, continuing without it");
    }

    reportStage(stageCallback, Stage::FetchingMinecraftProfile);

    const auto &profile = minecraftProfile(minecraft_token, error);
    if (!error.empty()) {
        return fail("Minecraft profile", error);
    }
    if (profile.id.empty() || profile.username.empty()) {
        return fail("Minecraft profile", "minecraftProfile - id or username is empty");
    }

    auto account = std::make_shared<Account>(profile.id,
        xbox_gamertag,
        profile.username,
        msResponse.access_token,
        msResponse.refresh_token,
        minecraft_token,
        Account::Type::MICROSOFT,
        FileSystem::now());

    Logger::log("auth", "Authenticated as % (%)", {profile.username, profile.id});
    reportStage(stageCallback, Stage::Complete);

    return std::make_shared<AuthResult>(account, "");
}

std::string MicrosoftAuth::checkToken(const cpr::Payload &payload, Response &res) {
    nlohmann::json json;
    std::string serviceError;
    if (!readJson(Http::post(API_MICROSOFT_TOKEN, payload, false), json, serviceError)) {
        return serviceError;
    }

    res.access_token = json.value("access_token", "");
    res.refresh_token = json.value("refresh_token", "");
    res.error_description = json.value("error_description", "");

    if (res.access_token.empty() || res.refresh_token.empty()) {
        return json.value("error", "");
    }

    return "";
}

std::string MicrosoftAuth::minecraftXboxLogin(const std::string &uhs, const std::string &xsts_token, std::string &error) {
    const nlohmann::json data = {{"identityToken", "XBL3.0 x=" + uhs + ";" + xsts_token}};

    nlohmann::json json;
    if (!readJson(Http::post(API_MINECRAFT, cpr::Body{data.dump()}, cpr::Header{{"Content-Type", "application/json"}}), json, error)) {
        return "";
    }

    return json.value("access_token", "");
}

MicrosoftAuth::MinecraftAccount MicrosoftAuth::minecraftProfile(const std::string &token, std::string &error) {
    MinecraftAccount res;

    nlohmann::json json;
    if (!readJson(Http::get(API_MINECRAFT_PROFILE, cpr::Header{{"Authorization", "Bearer " + token}}), json, error)) {
        return res;
    }

    res.id = json.value("id", "");
    res.username = json.value("name", "");

    const auto skins = json.value("skins", nlohmann::json::array());
    for (const auto &skin : skins) {
        if (skin.is_object() && skin.value("state", "") == "ACTIVE" && !res.id.empty()) {
            Http::download(skin.value("url", ""), "cache/skins/" + res.id + ".png");
        }
    }

    return res;
}
bool MicrosoftAuth::readJson(const Http::Result &result, nlohmann::json &out, std::string &error) {
    if (result.isConnectionProblem()) {
        error = "offline";
        return false;
    }

    if (result.error == Http::Error::STATUS && (result.status == 429 || result.status >= 500)) {
        error = "temporarily_unavailable";
        return false;
    }

    try {
        out = nlohmann::json::parse(result.body);
    } catch (const nlohmann::json::exception &e) {
        Logger::log("auth", "Invalid auth response from %: %", {result.url, e.what()});
        error = "temporarily_unavailable";
        return false;
    }

    if (!out.is_object()) {
        Logger::log("auth", "Invalid auth response from %: not an object", {result.url});
        error = "temporarily_unavailable";
        return false;
    }

    return true;
}
} // namespace core
