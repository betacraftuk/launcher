#include "DiscordRpc.hpp"

#include <chrono>

#include "Logger.hpp"

#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace core {
const int DiscordRpc::RECONNECT_DELAY_SECONDS;
const int DiscordRpc::POLL_INTERVAL_MS;
std::thread DiscordRpc::thread;
std::mutex DiscordRpc::mutex;
std::condition_variable DiscordRpc::wakeup;
bool DiscordRpc::running = false;
bool DiscordRpc::dirty = false;
std::string DiscordRpc::clientId;
nlohmann::json DiscordRpc::activity;
std::atomic<bool> DiscordRpc::ready(false);
uint64_t DiscordRpc::nonceCounter = 0;

void DiscordRpc::start() {
    const std::string id = DISCORD_CLIENT_ID;
    if (id.empty() || id == "0") {
        return;
    }

    {
        std::lock_guard<std::mutex> lock(mutex);
        if (running) {
            return;
        }

        running = true;
        clientId = id;
    }

    if (thread.joinable()) {
        thread.join();
    }

    thread = std::thread(&DiscordRpc::run);
}

void DiscordRpc::stop() {
    {
        std::lock_guard<std::mutex> lock(mutex);
        running = false;
    }

    wakeup.notify_all();

    if (thread.joinable()) {
        thread.join();
    }
}

void DiscordRpc::setActivity(const nlohmann::json &activity) {
    std::lock_guard<std::mutex> lock(mutex);
    if (DiscordRpc::activity == activity) {
        return;
    }

    DiscordRpc::activity = activity;
    dirty = true;
}

void DiscordRpc::run() {
    Logger::log("discord", "RPC started");

    while (isRunning()) {
        DiscordIpc ipc;
        if (ipc.open()) {
            session(ipc);
            ipc.close();

            if (ready.exchange(false)) {
                Logger::log("discord", "Disconnected from Discord");
            }
        }

        std::unique_lock<std::mutex> lock(mutex);
        wakeup.wait_for(lock, std::chrono::seconds(RECONNECT_DELAY_SECONDS), [] { return !running; });
    }

    Logger::log("discord", "RPC stopped");
}

void DiscordRpc::session(DiscordIpc &ipc) {
    {
        std::lock_guard<std::mutex> lock(mutex);
        dirty = !activity.is_null();
    }

    nlohmann::json handshake;
    handshake["v"] = 1;
    handshake["client_id"] = clientId;
    if (!ipc.send(DiscordIpc::HANDSHAKE, handshake)) {
        return;
    }

    while (isRunning()) {
        if (ready.load() && !publish(ipc)) {
            return;
        }

        const int polled = ipc.poll(POLL_INTERVAL_MS);
        if (polled < 0) {
            return;
        }

        if (polled == 0) {
            continue;
        }

        DiscordIpc::Frame frame;
        if (!ipc.read(frame)) {
            return;
        }

        switch (frame.opcode) {
            case DiscordIpc::FRAME:
                handle(frame.payload);
                break;
            case DiscordIpc::PING:
                if (!ipc.send(DiscordIpc::PONG, frame.payload)) {
                    return;
                }
                break;
            case DiscordIpc::CLOSE:
                Logger::log("discord", "Discord closed the connection: %", {text(frame.payload, "message")});
                return;
            default:
                break;
        }
    }
}

void DiscordRpc::handle(const nlohmann::json &payload) {
    const auto event = text(payload, "evt");
    const auto data = child(payload, "data");

    if (event == "READY") {
        ready.store(true);

        const auto user = child(data, "user");
        const auto name = text(user, "global_name").empty() ? text(user, "username") : text(user, "global_name");
        Logger::log("discord", "Connected to Discord as %", {name});
        return;
    }

    if (event == "ERROR") {
        Logger::log("discord", "Discord rejected % (code %): %",
            {text(payload, "cmd"), data.contains("code") ? data["code"].dump() : "?", text(data, "message")});
    }
}

bool DiscordRpc::publish(DiscordIpc &ipc) {
    nlohmann::json args;
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (!dirty) {
            return true;
        }

        dirty = false;
        args["pid"] = processId();
        if (!activity.is_null()) {
            args["activity"] = activity;
        }
    }

    nlohmann::json payload;
    payload["cmd"] = "SET_ACTIVITY";
    payload["args"] = args;
    payload["nonce"] = nonce();

    return ipc.send(DiscordIpc::FRAME, payload);
}

bool DiscordRpc::isRunning() {
    std::lock_guard<std::mutex> lock(mutex);
    return running;
}

int DiscordRpc::processId() {
#ifdef _WIN32
    return static_cast<int>(GetCurrentProcessId());
#else
    return static_cast<int>(getpid());
#endif
}

std::string DiscordRpc::nonce() {
    return std::to_string(++nonceCounter);
}

nlohmann::json DiscordRpc::child(const nlohmann::json &object, const std::string &key) {
    if (!object.is_object()) {
        return nlohmann::json::object();
    }

    const auto value = object.find(key);
    if (value == object.end() || !value->is_object()) {
        return nlohmann::json::object();
    }

    return *value;
}

std::string DiscordRpc::text(const nlohmann::json &object, const std::string &key) {
    if (!object.is_object()) {
        return "";
    }

    const auto value = object.find(key);
    if (value == object.end() || !value->is_string()) {
        return "";
    }

    return value->get<std::string>();
}
} // namespace core
