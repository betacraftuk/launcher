#include "Networking.hpp"

#include <future>
#include <mutex>
#include <thread>
#include <utility>

#include <cpr/cpr.h>

#include "../Betacraft.hpp"
#include "../Logger.hpp"
#include "Http.hpp"

#define ONLINE_HEARTBEAT "https://checkip.amazonaws.com/"

namespace core {
std::function<void(bool)> Networking::connectionStatusCallback = [](bool) {};
std::atomic<bool> Networking::_verifying{false};
static std::mutex s_connectionStatusCallbackMutex;

void Networking::setConnectionStatusCallback(std::function<void(bool)> callback) {
    std::lock_guard<std::mutex> lk(s_connectionStatusCallbackMutex);
    connectionStatusCallback = std::move(callback);
}

void Networking::notifyConnectionStatus(bool online) {
    std::function<void(bool)> callback;
    {
        std::lock_guard<std::mutex> lk(s_connectionStatusCallbackMutex);
        callback = Networking::connectionStatusCallback;
    }
    if (callback) {
        callback(online);
    }
}

bool Networking::checkConnection() {
    const cpr::Response response = cpr::Get(
        cpr::Url{ONLINE_HEARTBEAT},
        cpr::UserAgent{Http::getUserAgent()},
        cpr::ConnectTimeout{5000},
        cpr::Timeout{10000}
    );

    const bool online = response.status_code == 200;
    if (online != Betacraft::online) {
        Logger::log("network", online ? "Connection restored" : "Connection lost: %", {response.error.message});
    }
    Betacraft::online = online;
    Networking::notifyConnectionStatus(online);

    return online;
}

void Networking::checkConnectionAsync() {
    std::thread([] {
        const auto future = std::async(std::launch::async, [] { return checkConnection(); });

        if (future.wait_for(std::chrono::seconds(5)) == std::future_status::timeout) {
            Networking::notifyConnectionStatus(false);
        }
    }).detach();
}

void Networking::reportReachable() {
    if (!Betacraft::online) {
        Betacraft::online = true;
        Logger::log("network", "Connection restored");
        notifyConnectionStatus(true);
    }
}

void Networking::reportUnreachable() {
    if (!Betacraft::online || _verifying.exchange(true)) {
        return;
    }

    std::thread([] {
        checkConnection();
        _verifying = false;
    }).detach();
}
} // namespace core
