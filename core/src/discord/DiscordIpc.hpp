#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include <nlohmann/json.hpp>

namespace core {
class DiscordIpc {
public:
    enum Opcode { HANDSHAKE = 0, FRAME = 1, CLOSE = 2, PING = 3, PONG = 4 };

    struct Frame {
        int opcode;
        nlohmann::json payload;
    };

    DiscordIpc();
    ~DiscordIpc();

    DiscordIpc(DiscordIpc const &) = delete;
    DiscordIpc &operator=(DiscordIpc const &) = delete;

    bool open();
    void close();
    bool isOpen() const;
    bool send(int opcode, const nlohmann::json &payload);
    int poll(int timeoutMs);
    bool read(Frame &frame);

private:
    static const int MAX_INSTANCE = 9;
    static const uint32_t MAX_PAYLOAD_BYTES = 1 << 20;

    bool openInstance(int instance);
    bool writeAll(const char *data, size_t length);
    bool readAll(char *data, size_t length);

#ifdef _WIN32
    void *handle;
#else
    int handle;
#endif
};
} // namespace core
