#pragma once
#include <atomic>
#include <functional>

namespace core {
class Networking {
public:
    static void setConnectionStatusCallback(std::function<void(bool)> callback);
    static bool checkConnection();
    static void checkConnectionAsync();

    static void reportReachable();
    static void reportUnreachable();

private:
    static void notifyConnectionStatus(bool online);
    static std::function<void(bool)> connectionStatusCallback;
    static std::atomic<bool> _verifying;
};
} // namespace core
