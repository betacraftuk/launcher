#pragma once

#include <atomic>
#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>

#include <nlohmann/json.hpp>

#include "DiscordIpc.hpp"

namespace core {
class DiscordRpc {
public:
    static void start();
    static void stop();
    static void setActivity(const nlohmann::json &activity);
    static bool isReady() { return ready.load(); }

private:
    static const int RECONNECT_DELAY_SECONDS = 15;
    static const int POLL_INTERVAL_MS = 250;

    static void run();
    static void session(DiscordIpc &ipc);
    static void handle(const nlohmann::json &payload);
    static bool publish(DiscordIpc &ipc);
    static bool isRunning();
    static int processId();
    static std::string nonce();
    static nlohmann::json child(const nlohmann::json &object, const std::string &key);
    static std::string text(const nlohmann::json &object, const std::string &key);

    static std::thread thread;
    static std::mutex mutex;
    static std::condition_variable wakeup;
    static bool running;
    static bool dirty;
    static std::string clientId;
    static nlohmann::json activity;
    static std::atomic<bool> ready;
    static uint64_t nonceCounter;
};
} // namespace core
