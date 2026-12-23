#pragma once

#include <cctype>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <string>

#include <wolfssl/options.h>
#include <wolfssl/wolfcrypt/settings.h>
#include <wolfssl/wolfcrypt/sha256.h>

namespace sha256utils {
static inline std::string toLowerHex(const uint8_t *bytes, size_t len) {
    static const char hex[] = "0123456789abcdef";
    std::string out;
    out.reserve(len * 2);
    for (size_t i = 0; i < len; ++i) {
        out.push_back(hex[(bytes[i] >> 4) & 0x0f]);
        out.push_back(hex[bytes[i] & 0x0f]);
    }
    return out;
}

static inline bool isValidHex(const std::string &hex) {
    if (hex.size() != WC_SHA256_DIGEST_SIZE * 2) {
        return false;
    }
    for (char ch : hex) {
        if (!std::isxdigit(static_cast<unsigned char>(ch))) {
            return false;
        }
    }
    return true;
}

static inline std::string fromBytes(const uint8_t *data, size_t len) {
    wc_Sha256 sha;
    if (wc_InitSha256(&sha) != 0) {
        return "";
    }
    if (len > 0 && wc_Sha256Update(&sha, data, static_cast<word32>(len)) != 0) {
        wc_Sha256Free(&sha);
        return "";
    }
    uint8_t digest[WC_SHA256_DIGEST_SIZE];
    const int rc = wc_Sha256Final(&sha, digest);
    wc_Sha256Free(&sha);
    return rc == 0 ? toLowerHex(digest, sizeof(digest)) : "";
}

static inline std::string fromFile(const std::string &path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return "";
    }
    wc_Sha256 sha;
    if (wc_InitSha256(&sha) != 0) {
        return "";
    }

    char buf[16384];
    while (file.read(buf, sizeof(buf)) || file.gcount() > 0) {
        const auto count = static_cast<word32>(file.gcount());
        if (wc_Sha256Update(&sha, reinterpret_cast<const uint8_t *>(buf), count) != 0) {
            wc_Sha256Free(&sha);
            return "";
        }
    }
    if (file.bad()) {
        wc_Sha256Free(&sha);
        return "";
    }

    uint8_t digest[WC_SHA256_DIGEST_SIZE];
    const int rc = wc_Sha256Final(&sha, digest);
    wc_Sha256Free(&sha);
    return rc == 0 ? toLowerHex(digest, sizeof(digest)) : "";
}
} // namespace sha256utils
