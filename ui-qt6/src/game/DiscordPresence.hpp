#pragma once

#include <QString>
#include <memory>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "Settings.hpp"
#include "account/Account.hpp"
#include "instance/Instance.hpp"

class DiscordPresence {
public:
    struct Lines {
        QString details;
        QString state;
    };

    static void init();
    static void shutdown();
    static void refresh();
    static void gameStarted(const std::shared_ptr<core::Instance> &instance, const std::string &server, const std::shared_ptr<core::Account> &account);
    static void gameFinished(const std::string &instancePath);

    static core::Settings::DiscordRpc effectiveSettings(const std::shared_ptr<core::Instance> &instance);
    static Lines describe(const core::Settings::DiscordRpc &rpc, const std::shared_ptr<core::Instance> &instance, const std::string &accountName,
        const std::string &server);
    static QString avatarUrl(const std::string &uuid);
    static QString formatElapsed(uint64_t seconds);

private:
    struct Session {
        std::string instancePath;
        std::string server;
        std::string accountUuid;
        std::string accountName;
        qint64 startedAt;
        uint64_t playTime;
    };

    static nlohmann::json buildActivity(const Session &session);
    static QString format(const std::string &text, const std::string &fallbackKey, const std::shared_ptr<core::Instance> &instance,
        const std::string &accountName, const QString &server);
    static QString formatPlayTime(uint64_t seconds);
    static void putText(nlohmann::json &object, const std::string &key, const QString &text);

    static std::vector<Session> _sessions;
};
