#include "DiscordPresence.hpp"

#include <QDateTime>
#include <algorithm>

#include "../i18n/i18n.hpp"
#include "discord/DiscordRpc.hpp"
#include "instance/InstanceList.hpp"

std::vector<DiscordPresence::Session> DiscordPresence::_sessions;

void DiscordPresence::init() {
    refresh();
}

void DiscordPresence::shutdown() {
    core::DiscordRpc::stop();
}

void DiscordPresence::refresh() {
    if (!core::Settings::get()->discordRpc.enabled) {
        core::DiscordRpc::stop();
        core::DiscordRpc::setActivity(nullptr);
        return;
    }

    nlohmann::json activity;
    for (auto session = _sessions.rbegin(); session != _sessions.rend(); ++session) {
        activity = buildActivity(*session);
        if (!activity.is_null()) {
            break;
        }
    }

    core::DiscordRpc::setActivity(activity);
    core::DiscordRpc::start();
}

void DiscordPresence::gameStarted(const std::shared_ptr<core::Instance> &instance, const std::string &server, const std::shared_ptr<core::Account> &account) {
    gameFinished(instance->getPath());

    Session session;
    session.instancePath = instance->getPath();
    session.server = server;
    session.accountUuid = account == nullptr ? "" : account->getUuid();
    session.accountName = account == nullptr ? "" : account->getUsername();
    session.startedAt = QDateTime::currentMSecsSinceEpoch();
    session.playTime = instance->getTotalPlayTime();

    _sessions.push_back(session);
    refresh();
}

void DiscordPresence::gameFinished(const std::string &instancePath) {
    _sessions.erase(
        std::remove_if(_sessions.begin(), _sessions.end(), [&instancePath](const Session &session) {
            return session.instancePath == instancePath;
        }),
        _sessions.end()
    );
    refresh();
}

core::Settings::DiscordRpc DiscordPresence::effectiveSettings(const std::shared_ptr<core::Instance> &instance) {
    auto rpc = core::Settings::get()->discordRpc;
    if (instance != nullptr) {
        rpc.read(instance->getDiscordRpc());
    }

    return rpc;
}

DiscordPresence::Lines DiscordPresence::describe(const core::Settings::DiscordRpc &rpc, const std::shared_ptr<core::Instance> &instance,
    const std::string &accountName, const std::string &server) {
    const auto shownServer = rpc.showAddress
        ? QString::fromStdString(server)
        : i18n::translate("settings.discord.hidden_server");

    Lines lines;
    if (server.empty()) {
        lines.details = format(rpc.details, "default_details", instance, accountName, shownServer);
        lines.state = format(rpc.state, "default_state", instance, accountName, shownServer);
        return lines;
    }

    const auto &details = rpc.serverDetails.empty() ? rpc.details : rpc.serverDetails;
    lines.details = format(details, "default_details", instance, accountName, shownServer);
    lines.state = format(rpc.serverState, "default_server_state", instance, accountName, shownServer);
    return lines;
}

QString DiscordPresence::avatarUrl(const std::string &uuid) {
    return QString("https://minotar.net/helm/%1").arg(QString::fromStdString(uuid));
}

nlohmann::json DiscordPresence::buildActivity(const Session &session) {
    const auto instance = core::InstanceList::get(session.instancePath);
    if (instance == nullptr) {
        return nullptr;
    }

    const auto rpc = effectiveSettings(instance);
    if (!rpc.enabled) {
        return nullptr;
    }

    const auto lines = describe(rpc, instance, session.accountName, session.server);
    const auto onServer = !session.server.empty();
    const auto showAccount = onServer ? rpc.serverShowAccount : rpc.showAccount;
    const auto showPlaytime = onServer ? rpc.serverShowPlaytime : rpc.showPlaytime;

    nlohmann::json activity;
    putText(activity, "details", lines.details);
    putText(activity, "state", lines.state);
    activity["assets"]["large_image"] = "icon-mac-dark";
    activity["assets"]["large_text"] = "Betacraft " BETACRAFT_VERSION;

    if (showAccount && !session.accountUuid.empty()) {
        activity["assets"]["small_image"] = avatarUrl(session.accountUuid).toStdString();
        putText(activity["assets"], "small_text", QString::fromStdString(session.accountName));
    }

    if (showPlaytime) {
        activity["timestamps"]["start"] = session.startedAt - static_cast<qint64>(session.playTime) * 1000;
    }

    return activity;
}

QString DiscordPresence::format(const std::string &text, const std::string &fallbackKey, const std::shared_ptr<core::Instance> &instance,
    const std::string &accountName, const QString &server) {
    auto result = text.empty()
        ? i18n::translate("settings.discord." + fallbackKey)
        : QString::fromStdString(text);

    result.replace("{instance}", QString::fromStdString(instance->getName()));
    result.replace("{version}", QString::fromStdString(instance->getVersion()));
    result.replace("{server}", server);
    result.replace("{playtime}", formatPlayTime(instance->getTotalPlayTime()));
    result.replace("{account}", QString::fromStdString(accountName));

    return result.simplified();
}

QString DiscordPresence::formatPlayTime(const uint64_t seconds) {
    const auto minutes = seconds / 60;
    const auto hours = minutes / 60;
    if (hours == 0) {
        return QString("%1m").arg(minutes);
    }

    return QString("%1h %2m").arg(hours).arg(minutes % 60);
}

QString DiscordPresence::formatElapsed(const uint64_t seconds) {
    return QString("%1:%2:%3")
        .arg(seconds / 3600)
        .arg(seconds / 60 % 60, 2, 10, QChar('0'))
        .arg(seconds % 60, 2, 10, QChar('0'));
}

void DiscordPresence::putText(nlohmann::json &object, const std::string &key, const QString &text) {
    if (text.size() < 2) {
        return;
    }

    object[key] = text.left(128).toStdString();
}
