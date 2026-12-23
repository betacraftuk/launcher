#include "Updater.hpp"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <set>
#include <vector>

#include <nlohmann/json.hpp>
#include <wolfssl/options.h>
#include <wolfssl/wolfcrypt/settings.h>
#include <wolfssl/wolfcrypt/wc_mldsa.h>

#include "../Logger.hpp"
#include "../network/Http.hpp"
#include "../util/FileSystem.hpp"
#include "../util/Sha256Utils.hpp"
#include "../util/StringUtils.hpp"
#include "UpdaterKeys.hpp"

#define DEFAULT_MANIFEST_URL "https://github.com/betacraftuk/launcher/releases/latest/download/update-manifest.json"
#define DEFAULT_SIG_URL "https://github.com/betacraftuk/launcher/releases/latest/download/update-manifest.sig.json"

namespace core {
namespace updater {
struct UpdateKey {
    std::string id;
    std::vector<uint8_t> pubKey;
};

static int base64CharValue(unsigned char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

static std::vector<uint8_t> base64Decode(const std::string &input) {
    std::string clean;
    clean.reserve(input.size());
    for (char ch : input) {
        if (!std::isspace(static_cast<unsigned char>(ch))) {
            clean.push_back(ch);
        }
    }

    if (clean.empty() || (clean.size() % 4) != 0) {
        return {};
    }

    std::vector<uint8_t> out;
    out.reserve((clean.size() / 4) * 3);
    for (size_t i = 0; i < clean.size(); i += 4) {
        const char c0 = clean[i];
        const char c1 = clean[i + 1];
        const char c2 = clean[i + 2];
        const char c3 = clean[i + 3];

        const int v0 = base64CharValue(static_cast<unsigned char>(c0));
        const int v1 = base64CharValue(static_cast<unsigned char>(c1));
        if (v0 < 0 || v1 < 0) {
            return {};
        }

        const bool pad2 = (c2 == '=');
        const bool pad3 = (c3 == '=');
        if (pad2 && !pad3) {
            return {};
        }

        if ((pad2 || pad3) && (i + 4 != clean.size())) {
            return {};
        }

        const int v2 = pad2 ? 0 : base64CharValue(static_cast<unsigned char>(c2));
        const int v3 = pad3 ? 0 : base64CharValue(static_cast<unsigned char>(c3));
        if (v2 < 0 || v3 < 0) {
            return {};
        }

        const uint32_t triple =
            (static_cast<uint32_t>(v0) << 18) | (static_cast<uint32_t>(v1) << 12) |
            (static_cast<uint32_t>(v2) << 6) | static_cast<uint32_t>(v3);

        out.push_back(static_cast<uint8_t>((triple >> 16) & 0xff));
        if (!pad2) {
            out.push_back(static_cast<uint8_t>((triple >> 8) & 0xff));
        }
        if (!pad3) {
            out.push_back(static_cast<uint8_t>(triple & 0xff));
        }
    }
    return out;
}

static bool isSafeAssetUrl(const std::string &url) {
    return stringutils::starts_with(url, "https://");
}

static bool isSafeAssetName(const std::string &name) {
    if (name.empty() || name == "." || name == "..") {
        return false;
    }
    return name.find('/') == std::string::npos && name.find('\\') == std::string::npos && name.find('\0') == std::string::npos;
}

static std::vector<std::string> getPlatformCandidates() {
    std::vector<std::string> candidates;
#if defined(__APPLE__)
    candidates.push_back("macos-universal");
#endif
    candidates.push_back(FileSystem::getPlatform());
    return candidates;
}

static bool loadTrustedKeys(std::vector<UpdateKey> &keys, std::string &error) {
    keys.clear();
    for (size_t i = 0; PRODUCTION_KEYS[i].id != nullptr; ++i) {
        const std::vector<uint8_t> decoded = base64Decode(PRODUCTION_KEYS[i].pubKeyBase64);
        if (decoded.size() != WC_MLDSA_87_PUB_KEY_SIZE) {
            error = std::string("Pinned production key '") + PRODUCTION_KEYS[i].id + "' has invalid size";
            return false;
        }

        keys.push_back(UpdateKey{PRODUCTION_KEYS[i].id, decoded});
    }

    if (keys.empty()) {
        error = "No pinned update signing keys configured";
        return false;
    }

    return true;
}

static bool verifyMlDsa87(const uint8_t *pubKey, size_t pubKeyLen, const uint8_t *sig, size_t sigLen, const uint8_t *msg, size_t msgLen) {
    if (pubKey == nullptr || sig == nullptr || msg == nullptr) {
        return false;
    }

    if (pubKeyLen != WC_MLDSA_87_PUB_KEY_SIZE || sigLen != WC_MLDSA_87_SIG_SIZE) {
        return false;
    }

    wc_MlDsaKey *key = wc_MlDsaKey_New(nullptr, INVALID_DEVID);
    if (key == nullptr) {
        return false;
    }

    bool valid = false;
    if (wc_MlDsaKey_SetParams(key, WC_ML_DSA_87) == 0 &&
        wc_MlDsaKey_ImportPubRaw(key, pubKey, static_cast<word32>(pubKeyLen)) == 0) {
        int res = 0;
        const int rc = wc_MlDsaKey_VerifyCtx(key, sig, static_cast<word32>(sigLen), nullptr, 0, msg, static_cast<word32>(msgLen), &res);
        valid = (rc == 0 && res == 1);
    }

    wc_MlDsaKey_Delete(key, &key);
    return valid;
}

static bool verifyManifestSignature(const std::string &rawManifest, const std::string &rawSigJson,
    const std::vector<UpdateKey> &trustedKeys, size_t requiredCount, std::string &error) {
    if (trustedKeys.empty()) {
        error = "No trusted update signing keys configured";
        return false;
    }

    if (requiredCount == 0 || requiredCount > trustedKeys.size()) {
        error = "Invalid required signature quorum configuration";
        return false;
    }

    nlohmann::json sigDoc;
    try {
        sigDoc = nlohmann::json::parse(rawSigJson);
    } catch (const nlohmann::json::exception &e) {
        error = std::string("Invalid signature JSON: ") + e.what();
        return false;
    }

    if (!sigDoc.is_object()
        || sigDoc.value("algorithm", "") != "ML-DSA-87"
        || !sigDoc.contains("signatures")
        || !sigDoc["signatures"].is_array()
    ) {
        error = "Signature file missing algorithm 'ML-DSA-87' or 'signatures' array";
        return false;
    }

    std::set<std::string> verifiedKeyIds;
    for (const auto &entry : sigDoc["signatures"]) {
        if (!entry.is_object() || !entry.contains("key_id") || !entry["key_id"].is_string() || !entry.contains("sig") ||
            !entry["sig"].is_string()) {
            continue;
        }

        const std::string keyId = entry["key_id"].get<std::string>();
        if (verifiedKeyIds.count(keyId) != 0) {
            continue;
        }

        const auto keyIt = std::find_if(trustedKeys.begin(), trustedKeys.end(), [&keyId](const UpdateKey &k) { return k.id == keyId; });
        if (keyIt == trustedKeys.end()) {
            continue;
        }

        const std::vector<uint8_t> sigBytes = base64Decode(entry["sig"].get<std::string>());
        if (sigBytes.size() != WC_MLDSA_87_SIG_SIZE) {
            continue;
        }

        if (verifyMlDsa87(
            keyIt->pubKey.data(),
            keyIt->pubKey.size(),
            sigBytes.data(),
            sigBytes.size(),
            reinterpret_cast<const uint8_t *>(rawManifest.data()),
            rawManifest.size()
        )) {
            verifiedKeyIds.insert(keyId);
            if (verifiedKeyIds.size() >= requiredCount) {
                return true;
            }
        }
    }

    error =
        "Update signature quorum not met (" +
            std::to_string(verifiedKeyIds.size()) + "/" + std::to_string(requiredCount) +
        " valid distinct signatures)";
    return false;
}

static bool parseAndSelectUpdate(const std::string &rawManifest, const std::string &currentVersion,
    const std::vector<std::string> &platformCandidates, CheckResult &out) {
    out = CheckResult{};
    nlohmann::json manifest;
    try {
        manifest = nlohmann::json::parse(rawManifest);
    } catch (const nlohmann::json::exception &e) {
        out.error = std::string("Invalid update manifest JSON: ") + e.what();
        return false;
    }

    if (!manifest.is_object()
        || !manifest.contains("version") || !manifest["version"].is_string()
        || !manifest.contains("assets") || !manifest["assets"].is_object()
    ) {
        out.error = "Update manifest missing 'version' or 'assets'";
        return false;
    }

    const std::string remoteVersion = manifest["version"].get<std::string>();
    if (remoteVersion.empty() || remoteVersion.size() > 64) {
        out.error = "Invalid version in update manifest";
        return false;
    }

    out.ok = true;
    if (!stringutils::version_less(currentVersion, remoteVersion)) {
        out.updateAvailable = false;
        return true;
    }

    const auto &assets = manifest["assets"];
    for (const std::string &platform : platformCandidates) {
        if (!assets.contains(platform) || !assets[platform].is_object()) {
            continue;
        }

        const auto &a = assets[platform];
        if (!a.contains("name") || !a["name"].is_string()
            || !a.contains("url") || !a["url"].is_string()
            || !a.contains("size") || !a["size"].is_number_unsigned()
            || !a.contains("sha256") || !a["sha256"].is_string()
        ) {
            out.ok = false;
            out.error = "Malformed asset entry for platform '" + platform + "'";
            return false;
        }

        UpdateAsset asset;
        asset.name = a["name"].get<std::string>();
        asset.url = a["url"].get<std::string>();
        asset.size = a["size"].get<uint64_t>();
        asset.sha256 = a["sha256"].get<std::string>();
        std::transform(asset.sha256.begin(), asset.sha256.end(), asset.sha256.begin(), ::tolower);

        if (!isSafeAssetName(asset.name)) {
            out.ok = false;
            out.error = "Unsafe asset filename in manifest";
            return false;
        }

        if (!isSafeAssetUrl(asset.url)) {
            out.ok = false;
            out.error = "Unsafe asset URL in manifest";
            return false;
        }

        if (asset.size == 0 || !sha256utils::isValidHex(asset.sha256)) {
            out.ok = false;
            out.error = "Invalid asset size or sha256 in manifest";
            return false;
        }

        out.updateAvailable = true;
        out.info.version = remoteVersion;
        out.info.notesUrl = manifest.value("notes_url", "");
        out.info.asset = asset;
        return true;
    }

    out.updateAvailable = false;
    return true;
}

CheckResult Updater::checkForUpdate(const std::string &currentVersion) {
    CheckResult result;
    std::vector<UpdateKey> trustedKeys;
    if (!loadTrustedKeys(trustedKeys, result.error)) {
        Logger::log("updater", "Skipping update check: %", {result.error});
        return result;
    }

    const Http::Result manifestRes = Http::get(DEFAULT_MANIFEST_URL);
    if (!manifestRes.ok()) {
        result.error = "Failed to download update manifest: " + manifestRes.describe();
        return result;
    }

    const Http::Result sigRes = Http::get(DEFAULT_SIG_URL);
    if (!sigRes.ok()) {
        result.error = "Failed to download update signature: " + sigRes.describe();
        return result;
    }

    if (!verifyManifestSignature(manifestRes.body, sigRes.body, trustedKeys, REQUIRED_SIGNATURES, result.error)) {
        Logger::log("updater", "Rejected update manifest: %", {result.error});
        return result;
    }

    parseAndSelectUpdate(manifestRes.body, currentVersion, getPlatformCandidates(), result);
    if (result.ok && result.updateAvailable) {
        Logger::log("updater", "Update available: % -> % (%)", {currentVersion, result.info.version, result.info.asset.name});
    }
    return result;
}

bool Updater::downloadUpdate(const UpdateInfo &info, const std::string &destination, std::string &error,
    const std::function<bool(uint64_t, uint64_t)> &progress) {
    if (!isSafeAssetUrl(info.asset.url)) {
        error = "Refusing insecure download URL";
        return false;
    }

    Http::DownloadOptions opts;
    opts.size = info.asset.size;
    opts.sha256 = info.asset.sha256;
    opts.attempts = 2;
    opts.progress = progress;

    const Http::Result res = Http::download(info.asset.url, destination, opts);
    if (!res.ok()) {
        error = res.describe();
        return false;
    }

    return true;
}
} // namespace updater
} // namespace core
