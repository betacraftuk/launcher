#include "DiscordIpc.hpp"

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#else
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#endif

namespace core {
DiscordIpc::DiscordIpc() {
#ifdef _WIN32
    this->handle = INVALID_HANDLE_VALUE;
#else
    this->handle = -1;
#endif
}

DiscordIpc::~DiscordIpc() {
    this->close();
}

bool DiscordIpc::open() {
    this->close();

    for (int instance = 0; instance <= MAX_INSTANCE; instance++) {
        if (this->openInstance(instance)) {
            return true;
        }
    }

    return false;
}

bool DiscordIpc::send(const int opcode, const nlohmann::json &payload) {
    const auto body = payload.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
    const auto length = static_cast<uint32_t>(body.size());

    std::string frame(8, '\0');
    for (int i = 0; i < 4; i++) {
        frame[i] = static_cast<char>((static_cast<uint32_t>(opcode) >> (8 * i)) & 0xFF);
        frame[4 + i] = static_cast<char>((length >> (8 * i)) & 0xFF);
    }
    frame += body;

    return this->writeAll(frame.data(), frame.size());
}

bool DiscordIpc::read(Frame &frame) {
    unsigned char header[8];
    if (!this->readAll(reinterpret_cast<char *>(header), sizeof(header))) {
        return false;
    }

    uint32_t opcode = 0;
    uint32_t length = 0;
    for (int i = 0; i < 4; i++) {
        opcode |= static_cast<uint32_t>(header[i]) << (8 * i);
        length |= static_cast<uint32_t>(header[4 + i]) << (8 * i);
    }

    if (length > MAX_PAYLOAD_BYTES) {
        return false;
    }

    std::string body(length, '\0');
    if (length > 0 && !this->readAll(&body[0], length)) {
        return false;
    }

    frame.opcode = static_cast<int>(opcode);
    frame.payload = nlohmann::json::parse(body, nullptr, false);
    if (!frame.payload.is_object()) {
        frame.payload = nlohmann::json::object();
    }

    return true;
}

#ifdef _WIN32
bool DiscordIpc::openInstance(const int instance) {
    const auto path = "\\\\.\\pipe\\discord-ipc-" + std::to_string(instance);
    const auto pipe = CreateFileA(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (pipe == INVALID_HANDLE_VALUE) {
        return false;
    }

    this->handle = pipe;
    return true;
}

void DiscordIpc::close() {
    if (this->handle == INVALID_HANDLE_VALUE) {
        return;
    }

    CloseHandle(static_cast<HANDLE>(this->handle));
    this->handle = INVALID_HANDLE_VALUE;
}

bool DiscordIpc::isOpen() const {
    return this->handle != INVALID_HANDLE_VALUE;
}

int DiscordIpc::poll(const int timeoutMs) {
    if (!this->isOpen()) {
        return -1;
    }

    for (int waited = 0;; waited += 25) {
        DWORD available = 0;
        if (!PeekNamedPipe(static_cast<HANDLE>(this->handle), nullptr, 0, nullptr, &available, nullptr)) {
            return -1;
        }

        if (available > 0) {
            return 1;
        }

        if (waited >= timeoutMs) {
            return 0;
        }

        Sleep(25);
    }
}

bool DiscordIpc::writeAll(const char *data, size_t length) {
    while (length > 0) {
        DWORD written = 0;
        if (!WriteFile(static_cast<HANDLE>(this->handle), data, static_cast<DWORD>(length), &written, nullptr) || written == 0) {
            return false;
        }

        data += written;
        length -= written;
    }

    return true;
}

bool DiscordIpc::readAll(char *data, size_t length) {
    while (length > 0) {
        DWORD read = 0;
        if (!ReadFile(static_cast<HANDLE>(this->handle), data, static_cast<DWORD>(length), &read, nullptr) || read == 0) {
            return false;
        }

        data += read;
        length -= read;
    }

    return true;
}
#else
bool DiscordIpc::openInstance(const int instance) {
    std::vector<std::string> directories;
    const char *variables[] = {"XDG_RUNTIME_DIR", "TMPDIR", "TMP", "TEMP"};
    for (const auto variable : variables) {
        const char *value = std::getenv(variable);
        if (value != nullptr && value[0] != '\0') {
            directories.push_back(value);
        }
    }
    directories.push_back("/tmp");

    const char *prefixes[] = {
        "",
        "app/com.discordapp.Discord/",
        "app/com.discordapp.DiscordCanary/",
        "snap.discord/",
        "snap.discord-canary/",
    };

    const auto name = "discord-ipc-" + std::to_string(instance);
    for (auto &directory : directories) {
        if (directory.back() != '/') {
            directory += '/';
        }

        for (const auto prefix : prefixes) {
            const auto path = directory + prefix + name;

            sockaddr_un address;
            std::memset(&address, 0, sizeof(address));
            if (path.size() >= sizeof(address.sun_path)) {
                continue;
            }

            address.sun_family = AF_UNIX;
            std::memcpy(address.sun_path, path.c_str(), path.size() + 1);

            const int fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
            if (fd < 0) {
                return false;
            }

#ifdef SO_NOSIGPIPE
            const int enabled = 1;
            setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &enabled, sizeof(enabled));
#endif

            if (::connect(fd, reinterpret_cast<sockaddr *>(&address), sizeof(address)) == 0) {
                this->handle = fd;
                return true;
            }

            ::close(fd);
        }
    }

    return false;
}

void DiscordIpc::close() {
    if (this->handle < 0) {
        return;
    }

    ::close(this->handle);
    this->handle = -1;
}

bool DiscordIpc::isOpen() const {
    return this->handle >= 0;
}

int DiscordIpc::poll(const int timeoutMs) {
    if (!this->isOpen()) {
        return -1;
    }

    pollfd descriptor;
    descriptor.fd = this->handle;
    descriptor.events = POLLIN;
    descriptor.revents = 0;

    const int result = ::poll(&descriptor, 1, timeoutMs);
    if (result < 0) {
        return errno == EINTR ? 0 : -1;
    }

    if (result == 0) {
        return 0;
    }

    if ((descriptor.revents & POLLIN) == 0) {
        return -1;
    }

    return 1;
}

bool DiscordIpc::writeAll(const char *data, size_t length) {
#ifdef MSG_NOSIGNAL
    const int flags = MSG_NOSIGNAL;
#else
    const int flags = 0;
#endif

    while (length > 0) {
        const auto written = ::send(this->handle, data, length, flags);
        if (written < 0 && errno == EINTR) {
            continue;
        }

        if (written <= 0) {
            return false;
        }

        data += written;
        length -= static_cast<size_t>(written);
    }

    return true;
}

bool DiscordIpc::readAll(char *data, size_t length) {
    while (length > 0) {
        const auto read = ::recv(this->handle, data, length, 0);
        if (read < 0 && errno == EINTR) {
            continue;
        }

        if (read <= 0) {
            return false;
        }

        data += read;
        length -= static_cast<size_t>(read);
    }

    return true;
}
#endif
} // namespace core
