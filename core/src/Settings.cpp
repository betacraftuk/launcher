#include "Settings.hpp"

#include <fstream>

#include <nlohmann/json.hpp>

#include "util/JsonUtils.hpp"

namespace core {
Settings::Settings() {
    nlohmann::json j;
    jsonutils::readFile("settings.json", j);

    language = j.value("language", "en-GB");

    discordRpc.enabled = j.value("discord", true);
    discordRpc.showPlaytime = true;
    discordRpc.showAccount = false;
    discordRpc.serverShowPlaytime = true;
    discordRpc.serverShowAccount = false;
    discordRpc.showAddress = true;
    discordRpc.read(j.value("discord_rpc", nlohmann::json::object()));

    theme = j.value("theme", "default");
    onboardingCompleted = j.value("onboarding_completed", false);
    autoUpdate = j.value("auto_update", true);
    crashReports = j.value("crash_reports", true);
    supportFirstSeen = j.value("support_first_seen", static_cast<int64_t>(0));
    supportLastShown = j.value("support_last_shown", static_cast<int64_t>(0));
    supportOptOut = j.value("support_opt_out", false);
}

void Settings::DiscordRpc::read(const nlohmann::json &j) {
    if (!j.is_object()) {
        return;
    }

    enabled = j.value("enabled", enabled);
    showPlaytime = j.value("show_playtime", showPlaytime);
    showAccount = j.value("show_account", showAccount);
    serverShowPlaytime = j.value("server_show_playtime", serverShowPlaytime);
    serverShowAccount = j.value("server_show_account", serverShowAccount);
    showAddress = j.value("show_address", showAddress);
    details = j.value("details", details);
    state = j.value("state", state);
    serverDetails = j.value("server_details", serverDetails);
    serverState = j.value("server_state", serverState);
}

nlohmann::json Settings::DiscordRpc::toJson() const {
    nlohmann::json j;
    j["enabled"] = enabled;
    j["show_playtime"] = showPlaytime;
    j["show_account"] = showAccount;
    j["server_show_playtime"] = serverShowPlaytime;
    j["server_show_account"] = serverShowAccount;
    j["show_address"] = showAddress;
    j["details"] = details;
    j["state"] = state;
    j["server_details"] = serverDetails;
    j["server_state"] = serverState;
    return j;
}

nlohmann::json Settings::DiscordRpc::diff(const DiscordRpc &base) const {
    const auto own = toJson();
    const auto other = base.toJson();

    auto j = nlohmann::json::object();
    for (auto it = own.begin(); it != own.end(); ++it) {
        if (it.value() == other.at(it.key())) {
            continue;
        }

        if (it.value().is_string() && it.value().get<std::string>().empty()) {
            continue;
        }

        j[it.key()] = it.value();
    }

    return j;
}

std::shared_ptr<Settings> Settings::get() {
    static std::shared_ptr<Settings> settings{new Settings};
    return settings;
}

void Settings::save() const {
    nlohmann::json j;

    j["language"] = language;
    j["discord_rpc"] = discordRpc.toJson();
    j["theme"] = theme;
    j["onboarding_completed"] = onboardingCompleted;
    j["auto_update"] = autoUpdate;
    j["crash_reports"] = crashReports;
    j["support_first_seen"] = supportFirstSeen;
    j["support_last_shown"] = supportLastShown;
    j["support_opt_out"] = supportOptOut;

    std::ofstream out_file("settings.json");
    out_file << j.dump(4);
}
} // namespace core
