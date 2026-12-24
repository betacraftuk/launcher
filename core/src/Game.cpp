#include "Game.hpp"

#include <atomic>
#include <chrono>
#include <mutex>
#include <set>
#include <thread>
#include <vector>

#include "Logger.hpp"
#include "account/AccountList.hpp"
#include "component/ComponentList.hpp"
#include "component/CustomComponent.hpp"
#include "java/JavaList.hpp"
#include "loader/Loader.hpp"
#include "util/FileSystem.hpp"
#include "util/JsonUtils.hpp"
#include "util/StringUtils.hpp"
#include "version/Version.hpp"
#include "version/VersionList.hpp"

#if isX86_64
#define VERSION_JSON_ARCH "64"
#elif isX86_32
#define VERSION_JSON_ARCH "32"
#else
#define VERSION_JSON_ARCH "nomatch"
#endif

#define INSTANCE_ICON_PATH "instance_icon.png"

namespace core {
Game::Progress Game::progress = {};
std::function<void()> Game::progressCallback = nullptr;
std::vector<Game::Extractable> Game::toExtract;
std::vector<Game::Downloadable> Game::toDownload;

static std::mutex s_progressMutex;
static std::mutex s_progressCallbackMutex;
static std::set<std::string> s_queuedDownloads;

void Game::setProgressCallback(const std::function<void()> &callback) {
    std::lock_guard<std::mutex> lk(s_progressCallbackMutex);
    progressCallback = callback;
}

Game::Progress Game::getProgressSnapshot() {
    std::lock_guard<std::mutex> lk(s_progressMutex);
    return progress;
}

void progressUpdate() {
    std::function<void()> callback;
    {
        std::lock_guard<std::mutex> lk(s_progressCallbackMutex);
        callback = Game::progressCallback;
    }
    if (callback) {
        callback();
    }
}

void Game::clearNatives(const std::string &instanceDir) {
    for (const auto &file : FileSystem::getFiles(instanceDir)) {
        if (!file.directory)
            continue;

        if (stringutils::starts_with(file.name, "natives-") && file.name.length() == 44) {
            const auto dirPath = FileSystem::getAbsolutePath(file.path.string());
            FileSystem::removeDir(dirPath);
        }
    }
}

void Game::queueExtract(const std::string &file, const std::vector<std::string> &exclude) {
    Extractable extractable{};
    extractable.file = file;
    extractable.exclude = exclude;

    toExtract.push_back(extractable);
}

void Game::extractQueued(const std::string &nativesPath) {
    FileSystem::makePath(nativesPath, false);

    for (const Extractable &extractable : toExtract) {
        FileSystem::extract(extractable.file, nativesPath, extractable.exclude);
    }
}

void Game::queueDownload(const std::string &url, const std::string &dest, const uint64_t size) {
    queueDownload(url, dest, size, "");
}

void Game::queueDownload(const std::string &url, const std::string &dest, const uint64_t size, const std::string &sha1) {
    std::lock_guard<std::mutex> lk(s_progressMutex);
    if (!s_queuedDownloads.insert(dest).second) {
        return;
    }

    Downloadable downloadable{};
    downloadable.destination = dest;
    downloadable.url = url;
    downloadable.sha1 = sha1;
    downloadable.size = size;

    toDownload.push_back(downloadable);
}

bool Game::isDownloaded(const Downloadable &item) {
    try {
        if (!FileSystem::exists(item.destination)) {
            return false;
        }

        if (!item.sha1.empty()) {
            std::string expected = item.sha1;
            std::transform(expected.begin(), expected.end(), expected.begin(), ::tolower);
            return FileSystem::getSha1(item.destination) == expected;
        }

        return item.size == 0 || FileSystem::getSize(item.destination) == item.size;
    } catch (const std::exception &) {
        return false;
    }
}

bool Game::downloadItem(const Downloadable &item, Http::Result &result) {
    uint64_t counted = 0;
    uint64_t grown = 0;
    uint64_t expected = item.size;

    Http::DownloadOptions options;
    options.size = item.size;
    options.sha1 = item.sha1;
    options.progress = [&counted, &grown, &expected](const uint64_t downloaded, const uint64_t total) {
        {
            std::lock_guard<std::mutex> lk(s_progressMutex);
            if (expected == 0 && total > 0) {
                expected = total;
                if (total > grown) {
                    progress.totalBytes += total - grown;
                    grown = total;
                }
            }

            const uint64_t target = expected != 0 && downloaded > expected ? expected : downloaded;
            if (target <= counted) {
                return true;
            }

            const uint64_t delta = target - counted;
            counted = target;
            progress.processedBytes += delta;
            if (expected == 0) {
                progress.totalBytes += delta;
                grown += delta;
            }
        }
        progressUpdate();
        return true;
    };

    bool success = false;
    try {
        result = Http::download(item.url, item.destination, options);
        success = result.ok();
    } catch (...) {
        std::lock_guard<std::mutex> lk(s_progressMutex);
        progress.processedBytes -= counted;
        progress.totalBytes -= grown;
        throw;
    }

    {
        std::lock_guard<std::mutex> lk(s_progressMutex);
        if (success) {
            progress.processedObjects++;
            if (expected > counted) {
                progress.processedBytes += expected - counted;
            }
        } else {
            progress.processedBytes -= counted;
            progress.totalBytes -= grown;
        }
    }
    progressUpdate();

    return success;
}

// thanks MSVC
#if defined(_MSC_VER) && !defined(__llvm__) && !defined(__INTEL_COMPILER)
#undef min
#endif

std::vector<Game::Downloadable> Game::collectPending() {
    std::vector<char> needed(toDownload.size(), 0);
    std::atomic<size_t> nextIndex{0};

    const int threadCount = std::min(5, static_cast<int>(toDownload.size()));
    std::vector<std::thread> threads;
    threads.reserve(threadCount);

    for (int i = 0; i < threadCount; ++i) {
        threads.emplace_back([&]() {
            for (size_t idx = nextIndex.fetch_add(1); idx < toDownload.size(); idx = nextIndex.fetch_add(1)) {
                needed[idx] = isDownloaded(toDownload[idx]) ? 0 : 1;
            }
        });
    }

    for (auto &t : threads)
        t.join();

    std::vector<Downloadable> pending;
    for (size_t i = 0; i < toDownload.size(); ++i) {
        if (needed[i]) {
            pending.push_back(toDownload[i]);
        }
    }
    return pending;
}

bool Game::downloadParallel(Http::Result &failure) {
    if (toDownload.empty())
        return true;

    const std::vector<Downloadable> pending = collectPending();
    Logger::log("game", "% of % files need downloading", {std::to_string(pending.size()), std::to_string(toDownload.size())});
    if (pending.empty())
        return true;

    {
        std::lock_guard<std::mutex> lk(s_progressMutex);
        progress = {};
        for (const Downloadable &item : pending) {
            progress.totalBytes += item.size;
            progress.totalObjects++;
        }
    }
    progressUpdate();

    std::atomic<size_t> nextIndex{0};
    std::atomic<bool> anyFailed{false};
    std::mutex failMutex;
    Http::Result localFailure;
    const int threadCount = std::min(5, static_cast<int>(pending.size()));
    std::vector<std::thread> threads;
    threads.reserve(threadCount);

    for (int i = 0; i < threadCount; ++i) {
        threads.emplace_back([&]() {
            while (!anyFailed) {
                const size_t idx = nextIndex.fetch_add(1);
                if (idx >= pending.size())
                    return;

                const Downloadable &item = pending[idx];
                bool success = false;
                Http::Result lastResult;

                for (int attempt = 0; attempt < 5; ++attempt) {
                    if (attempt > 0) {
                        std::this_thread::sleep_for(std::chrono::seconds(3));
                    }
                    if (anyFailed)
                        return;

                    try {
                        if (downloadItem(item, lastResult)) {
                            success = true;
                            break;
                        }
                    } catch (const std::exception &e) {
                        lastResult = Http::Result();
                        lastResult.url = item.url;
                        lastResult.error = Http::Error::IO;
                        lastResult.detail = e.what();
                    }
                    Logger::log("game", "Download attempt %/5 failed for '%'", {std::to_string(attempt + 1), item.destination});
                    if (!lastResult.isRetryable()) {
                        break;
                    }
                }

                if (!success) {
                    std::lock_guard<std::mutex> lock(failMutex);
                    if (!anyFailed) {
                        anyFailed = true;
                        localFailure = lastResult;
                    }
                }
            }
        });
    }

    for (auto &t : threads)
        t.join();

    if (anyFailed) {
        failure = localFailure;
        return false;
    }
    return true;
}

void Game::queueClient(const LaunchContext &context) {
    const auto &j = context.version;
    if (context.instance->getBaseJar().empty()) {
        if (j.contains("mainJar") && j["mainJar"].is_object()) {
            queueLib(j["mainJar"]);
        } else if (j.contains("downloads")
            && j["downloads"].contains("client")
            && j["downloads"]["client"].contains("url")
        ) {
            const auto &client = j["downloads"]["client"];
            const uint64_t expectedSize = client.value("size", static_cast<uint64_t>(0));
            const std::string expectedSha1 = client.value("sha1", "");
            queueDownload(client["url"].get<std::string>(), "versions/" + j["id"].get<std::string>() + ".jar", expectedSize, expectedSha1);
        }
    }

    if (!j.contains("downloads") || !j["downloads"].contains("server")) {
        return;
    }

    if (!j.contains("clientNeedsServer") || !j["clientNeedsServer"].get<bool>()) {
        return;
    }

    const auto &server = j["downloads"]["server"];
    if (!server.contains("url")) {
        return;
    }

    const uint64_t serverExpectedSize = server.value("size", static_cast<uint64_t>(0));
    const std::string serverExpectedSha1 = server.value("sha1", "");

    auto serverLoc = context.instance->getDirectory();
    serverLoc += "server/minecraft_server.jar";

    queueDownload(server["url"].get<std::string>(), serverLoc, serverExpectedSize, serverExpectedSha1);
}

void Game::queueLoaderFiles(const LaunchContext &context) {
    const auto &loader = context.loader;
    if (!loader.is_object()) {
        return;
    }

    if (loader.contains("installLibraries")) {
        for (const auto &lib : loader["installLibraries"]) {
            queueLib(lib);
        }
    }

    const auto queueFile = [](const nlohmann::json &file, const std::string &dest) {
        if (!file.contains("url")) {
            return;
        }
        queueDownload(file["url"].get<std::string>(), dest, file.value("size", static_cast<uint64_t>(0)), file.value("sha1", ""));
    };

    if (loader.contains("jarMods")) {
        for (const auto &jarMod : loader["jarMods"]) {
            queueFile(jarMod, Loader::getJarModPath(jarMod));
        }
    }

    if (loader.contains("files")) {
        for (const auto &file : loader["files"]) {
            queueFile(file, Loader::getFileCachePath(file));
        }
    }
}

bool Game::featuresMatch(const nlohmann::json &features, const LaunchContext &context) {
    if (features.contains("is_demo_user")) {
        const bool isDemoUser = context.account->getType() != Account::Type::MICROSOFT;
        if (features["is_demo_user"].get<bool>() != isDemoUser) {
            return false;
        }
    }

    if (features.contains("is_quick_play_multiplayer")) {
        const bool hasServer = !context.serverIp.empty() || context.instance->joinsServer();
        if (features["is_quick_play_multiplayer"].get<bool>() != hasServer) {
            return false;
        }
    }

    if (features.contains("is_game_fullscreen")) {
        const bool isFullscreen = context.instance->isFullscreen();
        if (features["is_game_fullscreen"].get<bool>() != isFullscreen) {
            return false;
        }
    }

    // we don't support these
    for (const auto &key :
        {"has_quick_plays_support", "is_quick_play_realms", "is_quick_play_singleplayer"}) {
        if (features.value(key, false)) {
            return false;
        }
    }

    return true;
}

bool Game::isRuleMet(const nlohmann::json &rule, const LaunchContext &data) {
    if (rule.contains("features")) {
        if (!featuresMatch(rule["features"], data)) {
            return false;
        }
    }

    if (rule.contains("os")) {
        const auto &os = rule["os"];
        const auto canonicalArch = [](const std::string &a) -> std::string {
            if (a == "x86" || a == "x86_32")
                return "x86_32";
            if (a == "aarch64" || a == "arm64")
                return "aarch64";
            if (a == "amd64" || a == "x86_64")
                return "x86_64";
            if (a == "ppc" || a == "ppc32")
                return "ppc32";
            if (a == "ppc64")
                return "ppc64";
            if (a == "ia64")
                return "ia64";
            return "";
        };

        const auto canonicalOs = [](const std::string &o) -> std::string {
            if (o == "osx" || o == "macos" || o == "macosx")
                return "macos";
            if (o == "windows" || o == "win")
                return "windows";
            if (o == "linux")
                return "linux";
            if (o == "freebsd")
                return "freebsd";
            if (o == "openbsd")
                return "openbsd";
            return "";
        };

        if (os.contains("arch")) {
            const auto wantedArch = os["arch"].get<std::string>();
            const auto arch = canonicalArch(wantedArch);
            if (arch.empty()) {
                Logger::log("game", "Unknown arch in rule: %", {wantedArch});
                return false;
            }

            if (FileSystem::getArch() != arch) {
                return false;
            }
        }

        if (os.contains("name")) {
            const auto wantedOS = os["name"].get<std::string>();
            const auto dash = wantedOS.find('-');
            const auto osPart = dash == std::string::npos ? wantedOS : wantedOS.substr(0, dash);
            const auto archPart = dash == std::string::npos ? std::string() : wantedOS.substr(dash + 1);

            const auto osName = canonicalOs(osPart);
            if (osName.empty()) {
                Logger::log("game", "Unknown OS in rule: %", {wantedOS});
                return false;
            }

            if (FileSystem::getOs() != osName) {
                return false;
            }

            if (!archPart.empty()) {
                const auto arch = canonicalArch(archPart);
                if (arch.empty()) {
                    Logger::log("game", "Unknown arch in rule: %", {wantedOS});
                    return false;
                }

                if (FileSystem::getArch() != arch) {
                    return false;
                }
            }
        }
    }

    return true;
}

bool Game::shouldApply(const nlohmann::json &rules, const LaunchContext &data) {
    if (rules.empty()) {
        return true;
    }

    std::string action = "disallow";

    for (const auto &rule : rules) {
        if (isRuleMet(rule, data)) {
            action = rule["action"].get<std::string>();
        }
    }

    return action == "allow";
}

std::string Game::getLibraryPath(const nlohmann::json &lib) {
    auto name = lib["name"].get<std::string>();
    const auto at = name.find('@');
    if (at != std::string::npos) {
        name = name.substr(0, at);
    }

    const long size = std::count(name.begin(), name.end(), ':');

    std::vector<std::string> pathParts;
    std::istringstream stream(name);
    std::string current;
    while (getline(stream, current, ':')) {
        pathParts.push_back(current);
    }

    std::string libPath;
    std::string replaced = pathParts[0];
    std::replace(replaced.begin(), replaced.end(), '.', '/');

    if (size == 3) {
        libPath = replaced + "/" + pathParts[1] + "/" + pathParts[2] + "/" + pathParts[1] + "-" + pathParts[2] + "-" + pathParts[3];
    } else if (size == 2) {
        libPath = replaced + "/" + pathParts[1] + "/" + pathParts[2] + "/" + pathParts[1] + "-" + pathParts[2];
    } else {
        // todo: not do this?
        Logger::log("game", "Failed to assemble library path from %! Exiting", {name});
        exit(1);
    }

    return libPath;
}

std::string Game::getAssetsPath() {
    return FileSystem::getGameDataDirectory() + "assets";
}

std::string Game::compileClasspath(const LaunchContext &data) {
#ifdef _WIN32
    const std::string colon = ";";
#else
    const std::string colon = ":";
#endif
    std::string classPath = data.clientJar;
    std::set<std::string> added;

    const std::string libraryDir = FileSystem::getLibraryDirectory();

    if (data.version.contains("libraries")) {
        for (const auto &lib : data.version["libraries"]) {
            if (lib.contains("rules") && !shouldApply(lib["rules"], data)) {
                continue;
            }

            if (lib.contains("natives") && !(lib.contains("downloads") && lib["downloads"].contains("artifact"))) {
                continue;
            }

            if (!lib.value("classpath", true)) {
                continue;
            }

            std::string filePath = libraryDir + getLibraryPath(lib) + ".jar";
            if (added.insert(filePath).second) {
                classPath += colon + filePath;
            }
        }
    }

    return classPath;
}

void Game::fillVariables(std::string &input, const LaunchContext &data) {
    // legacy Mojang implementation that only cared about x86.
    // we now force it to not match on other architectures.
    // here's hoping they don't start using it in a general 64-bit vs 32-bit sense...
    stringutils::replace(input, "${arch}", VERSION_JSON_ARCH);

#ifdef _WIN32
    const std::string separator = ";";
#else
    const std::string separator = ":";
#endif

    stringutils::replace(input, "${classpath_separator}", separator);

    stringutils::replace(input, "${launcher_name}", "Betacraft");
    stringutils::replace(input, "${launcher_version}", BETACRAFT_VERSION);

    if (input.find("${assets_root}") != std::string::npos) {
        stringutils::replace(input, "${assets_root}", getAssetsPath());
    }

    if (input.find("${game_assets}") != std::string::npos) {
        stringutils::replace(input, "${game_assets}", getAssetsPath());
    }

    if (input.find("${library_directory}") != std::string::npos) {
        std::string libraryDir = FileSystem::getLibraryDirectory();
        libraryDir.pop_back();
        stringutils::replace(input, "${library_directory}", libraryDir);
    }

    if (!data.initialized)
        return;

    // complex stuff, execute as rarely as possible
    if (input.find("${classpath}") != std::string::npos) {
        stringutils::replace(input, "${classpath}", compileClasspath(data));
    }

    if (input.find("${resolution_width}") != std::string::npos) {
        stringutils::replace(input, "${resolution_width}", std::to_string(data.instance->getWidth()));
    }

    if (input.find("${resolution_height}") != std::string::npos) {
        stringutils::replace(input, "${resolution_height}", std::to_string(data.instance->getHeight()));
    }

    stringutils::replace(input, "${username}", data.account->getUsername());
    stringutils::replace(input, "${auth_player_name}", data.account->getUsername());

    if (input.find("${auth_uuid}") != std::string::npos) {
        stringutils::replace(input, "${auth_uuid}", data.account->getUuid());
    }

    stringutils::replace(input, "${auth_access_token}", data.account->getMinecraftAccessToken());
    stringutils::replace(input, "${access_token}", data.account->getMinecraftAccessToken());

    if (input.find("${auth_session}") != std::string::npos) {
        const std::string session = "token:" + data.account->getMinecraftAccessToken() + ":" + data.account->getUuid();
        stringutils::replace(input, "${auth_session}", session);
    }

    stringutils::replace(input, "${user_properties}", "{}");

    if (data.account->getType() == Account::Type::MICROSOFT) {
        stringutils::replace(input, "${user_type}", "msa");
    } else {
        stringutils::replace(input, "${user_type}", "legacy");
    }

    // priority temporary over permanent
    if (!data.serverIp.empty()) {
        auto serverSocket = data.serverIp;

        stringutils::replace(input, "${server_ip}", data.serverIp);

        if (!data.serverPort.empty()) {
            serverSocket += ":" + data.serverPort;
            stringutils::replace(input, "${server_port}", data.serverPort);
        } else {
            serverSocket += ":25565";
            stringutils::replace(input, "${server_port}", "25565");
        }

        stringutils::replace(input, "${quickPlayMultiplayer}", serverSocket);
    }

    if (input.find("${game_directory}") != std::string::npos) {
        stringutils::replace(input, "${game_directory}", FileSystem::getAbsolutePath(data.instance->getDirectory() + "minecraft/"));
    }

    stringutils::replace(input, "${version_name}", data.version["id"].get<std::string>());

    const auto assetIndexName = data.version.value(nlohmann::json::json_pointer("/assetIndex/id"), std::string("empty"));
    if (assetIndexName == "empty") {
        Logger::log("game", "No assetIndex found in version JSON");
    }

    stringutils::replace(input, "${assets_index_name}", assetIndexName);
    stringutils::replace(input, "${version_type}", data.version["type"].get<std::string>());
    stringutils::replace(input, "${profile_name}", data.instance->getName());

    if (input.find("${instance_icon}") != std::string::npos) {
        stringutils::replace(input, "${instance_icon}", FileSystem::getAbsolutePath(data.instance->getDirectory() + INSTANCE_ICON_PATH));
    }

    stringutils::replace(input, "${clientid}", "-");
    stringutils::replace(input, "${auth_xuid}", "0");

    stringutils::replace(input, "${natives_directory}", data.nativesPath);
}

std::vector<std::string> getOsIds() {
    const std::string osName = FileSystem::getOs();
    std::vector<std::string> ids;
    if (osName == "macos") {
        ids.emplace_back("osx");
    }
    ids.emplace_back(osName);
    return ids;
}

std::vector<std::string> getArchIds() {
    const std::string archName = FileSystem::getArch();
    std::vector<std::string> ids;
    if (archName == "aarch64") {
        ids.emplace_back("arm64");
    } else if (archName == "arm") {
        ids.emplace_back("arm32");
    } else if (archName == "x86_32") {
        ids.emplace_back("x86");
    } else if (archName == "x86_64") {
        ids.emplace_back("amd64");
    } else if (archName == "ppc32") {
        ids.emplace_back("ppc");
    }
    ids.emplace_back(archName);
    return ids;
}

std::string Game::getNativeLibraryName(const nlohmann::json &map) {
    const auto osIds = getOsIds();
    const auto archIds = getArchIds();

    auto process = [&](std::string val) {
        fillVariables(val, LaunchContext());
        return val;
    };

    for (const auto &os : osIds) {
        for (const auto &arch : archIds) {
            const std::string key = os + "-" + arch;
            if (map.contains(key)) {
                return process(map.value(key, ""));
            }
        }
    }

    for (const auto &os : osIds) {
        if (map.contains(os)) {
            return process(map.value(os, ""));
        }
    }

    return "";
}

void Game::queueLib(const nlohmann::json &lib) {
    if (!lib.contains("downloads")) {
        return;
    }

    const std::string libPath = getLibraryPath(lib);
    const std::string libraryDir = FileSystem::getLibraryDirectory();
    auto &downloads = lib["downloads"];

    if (downloads.contains("artifact")) {
        auto &artifact = downloads["artifact"];
        const std::string fileLoc = libraryDir + libPath + ".jar";

        if (artifact.contains("url") && !artifact["url"].get<std::string>().empty()) {
            uint64_t expectedSize;
            if (artifact.contains("size")) {
                expectedSize = artifact["size"].get<uint64_t>();
            } else {
                expectedSize = 0;
            }

            std::string expectedSha1;
            if (artifact.contains("sha1")) {
                expectedSha1 = artifact["sha1"].get<std::string>();
            }

            queueDownload(artifact["url"].get<std::string>(), fileLoc, expectedSize, expectedSha1);
        }
    }

    if (downloads.contains("classifiers") && lib.contains("natives")) {
        const std::string native = getNativeLibraryName(lib["natives"]);

        if (native.empty())
            return;

        auto &classifiers = downloads["classifiers"];

        for (auto &el : classifiers.items()) {
            const std::string &classifierId = el.key();
            auto &downloadable = el.value();

            if (native != classifierId)
                continue;
            if (!downloadable.contains("url"))
                continue;

            uint64_t expectedSize;
            if (downloadable.contains("size")) {
                expectedSize = downloadable["size"].get<uint64_t>();
            } else {
                expectedSize = 0;
            }

            std::string expectedSha1;
            if (downloadable.contains("sha1")) {
                expectedSha1 = downloadable["sha1"].get<std::string>();
            }

            std::string fileLoc = libraryDir;
            fileLoc += libPath;
            fileLoc += "-";
            fileLoc += classifierId;
            fileLoc += ".jar";

            queueDownload(downloadable["url"].get<std::string>(), fileLoc, expectedSize, expectedSha1);
        }
    }
}

void Game::queueLibs(const LaunchContext &data) {
    if (!data.version.contains("libraries")) {
        return;
    }

    const std::string libraryDir = FileSystem::getLibraryDirectory();
    auto &libraries = data.version["libraries"];

    for (const auto &lib : libraries) {
        if (lib.contains("rules")) {
            auto &rules = lib["rules"];

            if (!rules.empty() && !shouldApply(rules, data)) {
                continue;
            }
        }

        queueLib(lib);

        if (!lib.contains("natives")) {
            continue;
        }

        std::vector<std::string> exclude;
        if (lib.contains("extract") && lib["extract"].contains("exclude")) {
            exclude = lib["extract"]["exclude"].get<std::vector<std::string>>();
        }

        std::string name = getNativeLibraryName(lib["natives"]);
        if (!name.empty() && lib.contains("downloads") && lib["downloads"].contains("classifiers")) {
            auto &classifiers = lib["downloads"]["classifiers"];

            for (auto &el : classifiers.items()) {
                const std::string &classifierId = el.key();
                if (name != classifierId)
                    continue;

                std::string fileLoc = libraryDir;
                fileLoc += getLibraryPath(lib);
                fileLoc += "-";
                fileLoc += classifierId;
                fileLoc += ".jar";

                queueExtract(fileLoc, exclude);
            }
        }
    }
}

void Game::queueAssets(const AssetIndex &assetIndex) {
    const std::string assetsDir = getAssetsPath();

    for (const Asset &asset : assetIndex.objects) {
        std::string assetDest = assetsDir + "/objects/" + asset.hash.substr(0, 2) + "/" + asset.hash;

        queueDownload(asset.baseUrl, assetDest, asset.size);
    }
}

// todo: remove?
void Game::mapResources(const LaunchContext &data) {
    if (data.assetIndex == nullptr || !data.assetIndex->map_to_resources) {
        return;
    }

    const std::string resourcesDir = data.instance->getGameDirectory() + "resources/";
    for (const Asset &asset : data.assetIndex->objects) {
        const auto source = getAssetsPath() + "/objects/" + asset.hash.substr(0, 2) + "/" + asset.hash;
        const auto dest = resourcesDir + asset.objectId;
        if (!FileSystem::exists(source) || (FileSystem::exists(dest) && FileSystem::getSize(dest) == asset.size)) {
            continue;
        }

        FileSystem::makePath(dest, true);
        std::error_code error;
        fs::remove(dest, error);
        fs::create_hard_link(source, dest, error);
        if (error) {
            FileSystem::copy(source, dest);
        }
    }
}

void Game::cleanMappedResources(const LaunchContext &data) {
    if (data.assetIndex == nullptr || data.assetIndex->map_to_resources) {
        return;
    }

    const std::string resourcesDir = data.instance->getGameDirectory() + "resources/";
    const std::string indexPath = getAssetsPath() + "/indexes/pre-1.6.json";
    if (!FileSystem::isDir(resourcesDir) || !FileSystem::exists(indexPath)) {
        return;
    }

    nlohmann::json index;
    try {
        jsonutils::readFile(indexPath, index);
    } catch (const nlohmann::json::exception &e) {
        Logger::log("game", "Failed to parse pre-1.6 asset index: %", {e.what()});
        return;
    }

    if (!index.contains("objects") || !index["objects"].is_object()) {
        return;
    }

    const fs::path resourcesRoot = fs::path(resourcesDir).parent_path();
    int removed = 0;
    for (const auto &entry : index["objects"].items()) {
        const auto &object = entry.value();
        const auto path = resourcesDir + entry.key();
        if (!object.contains("hash") || !object.contains("size") || !FileSystem::exists(path) || FileSystem::isDir(path) ||
            FileSystem::getSize(path) != object["size"].get<uint64_t>() || FileSystem::getSha1(path) != object["hash"].get<std::string>()) {
            continue;
        }

        std::error_code error;
        if (!fs::remove(path, error) || error) {
            continue;
        }
        removed++;

        auto parent = fs::path(path).parent_path();
        while (parent != resourcesRoot && fs::is_empty(parent, error) && !error && fs::remove(parent, error)) {
            parent = parent.parent_path();
        }
    }

    if (removed > 0) {
        Logger::log("game", "Removed % pre-1.6 resources from %", {std::to_string(removed), resourcesDir});
    }
}

void Game::queueLogConfig(LaunchContext &context) {
    if (!context.version.contains("logging")) {
        return;
    }

    if (!context.version["logging"].contains("client")) {
        return;
    }

    if (!context.version["logging"]["client"].contains("file")) {
        return;
    }

    const auto &file = context.version["logging"]["client"]["file"];

    if (!file.contains("id") || !file.contains("url") || !file.contains("size") || !file.contains("sha1")) {
        Logger::log("game", "Missing full set of properties for logging.client.file in client JSON: id, url, size, sha1. Skipping!");
        return;
    }

    const auto &expectedSize = file["size"].get<uint64_t>();
    const auto &expectedSha1 = file["sha1"].get<std::string>();
    const auto &url = file["url"].get<std::string>();

    std::string fileLoc = getAssetsPath();
    fileLoc += "/log_configs/";
    fileLoc += file["id"].get<std::string>();

    queueDownload(url, fileLoc, expectedSize, expectedSha1);

    if (!context.version["logging"]["client"].contains("argument")) {
        Logger::log("game", "Missing logging.client.argument in client JSON");
        return;
    }

    auto argument = context.version["logging"]["client"]["argument"].get<std::string>();
    stringutils::replace(argument, "${path}", fileLoc);

    context.jvmArgs.push_back(argument);
}

void Game::appendMatchingArguments(const LaunchContext &data, const nlohmann::json &rules, std::vector<std::string> &gameArgs) {
    for (auto &rule : rules) {
        if (rule.is_string()) {
            auto valueString = rule.get<std::string>();
            fillVariables(valueString, data);
            gameArgs.push_back(valueString);
            continue;
        }

        if (rule.contains("rules") && !shouldApply(rule["rules"], data)) {
            continue;
        }

        auto &values = rule["value"];
        if (values.is_string()) {
            auto valueString = values.get<std::string>();
            fillVariables(valueString, data);
            gameArgs.push_back(valueString);
        } else {
            for (auto &value : values) {
                auto valueString = value.get<std::string>();
                fillVariables(valueString, data);
                gameArgs.push_back(valueString);
            }
        }
    }
}

std::string craftError(const std::string &what, const Http::Result &result) {
    std::string error = "couldn't download " + what + ": " + result.describe();
    const auto slash = result.url.find_last_of('/');
    if (slash != std::string::npos && slash + 1 < result.url.size()) {
        error += "\nFile: " + result.url.substr(slash + 1);
    }
    return error;
}

std::string Game::getBaseJar(const std::shared_ptr<Instance> &instance, const nlohmann::json &version) {
    const auto baseJar = instance->getBaseJar();
    if (!baseJar.empty()) {
        return FileSystem::getAbsolutePath(baseJar);
    }

    if (version.contains("mainJar") && version["mainJar"].is_object() && version["mainJar"].contains("name")) {
        return FileSystem::getLibraryDirectory() + getLibraryPath(version["mainJar"]) + ".jar";
    }

    const auto id = version.contains("jar") ? version["jar"].get<std::string>() : version["id"].get<std::string>();
    return FileSystem::getWorkingDirectory() + "versions/" + id + ".jar";
}

void Game::assembleClientJar(LaunchContext &data) {
    const auto baseJar = getBaseJar(data.instance, data.version);

    std::vector<std::string> jarsToAssemble;
    jarsToAssemble.push_back(baseJar);
    if (data.loader.is_object() && data.loader.contains("jarMods")) {
        for (const auto &jarMod : data.loader["jarMods"]) {
            jarsToAssemble.push_back(Loader::getJarModPath(jarMod));
        }
    }
    for (const auto &jar : data.instance->getJars()) {
        if (jar.active && jar.type == Instance::MOD) {
            jarsToAssemble.push_back(jar.getPath(data.instance->getDirectory()));
        }
    }

    if (jarsToAssemble.size() == 1) {
        data.clientJar = baseJar;
        return;
    }

    const auto assembledJar = data.instance->getDirectory() + "bin/minecraft.jar";

    FileSystem::makePath(assembledJar, true);
    if (FileSystem::exists(assembledJar)) {
        fs::remove(assembledJar);
    }

    std::vector<std::string> exclude;
    exclude.emplace_back("META-INF/");

    FileSystem::rearchive(jarsToAssemble, assembledJar, exclude);

    data.clientJar = FileSystem::getAbsolutePath(assembledJar);
}

std::vector<std::string> Game::prepareRunCommand(
    const std::shared_ptr<Instance> &instance, const std::string &server_ip, const std::string &server_port) {
    Logger::log("game", "Preparing run...");

    if (VersionList::_manifestCache == nullptr) {
        VersionList::fetch();
    }
    if (VersionList::_manifestCache == nullptr) {
        return {"couldn't load the version list"};
    }

    Http::Result jsonResult;
    if (!VersionList::_manifestCache->download(instance->getVersion(), jsonResult)) {
        if (jsonResult.url.empty()) {
            return {"version " + instance->getVersion() + " doesn't exist?"};
        }
        return {craftError("files for version " + instance->getVersion(), jsonResult)};
    }

    auto account = AccountList::getOrSelected(instance->getAccountId());

    if (account == nullptr) {
        account = std::make_shared<Account>();
    }

    LaunchContext data;
    data.instance = instance;
    if (instance->enablesJvmArguments()) {
        data.jvmArgs = instance->getJvmArguments();
    }
    data.account = account;
    data.version = instance->getVersionJson();
    data.loaderUid = instance->getLoaderUid();
    data.loaderVersion = instance->getLoaderVersion();
    if (data.version.contains("id")) {
        data.version["id"] = instance->getVersion();
    }
    if (!server_ip.empty() && !server_port.empty()) {
        data.serverIp = server_ip;
        data.serverPort = server_port;
    } else if (instance->joinsServer()) {
        data.serverIp = instance->getServerIp();
        data.serverPort = instance->getServerPort();
    }
    if (data.version.contains("assetIndex")) {
        data.assetIndex = AssetIndex::load(data.version["assetIndex"]);
    } else {
        data.assetIndex = std::make_shared<AssetIndex>();
    }
    data.initialized = true;

    data.java = data.instance->getJava();
    Logger::log("game", "Uses default Java: %", {std::to_string(data.instance->usesDefaultJava())});
    if (data.java == nullptr || data.instance->usesDefaultJava()) {
        const auto recommendedMajor =
            ComponentList::getRecommendedJava(data.instance, "", data.loaderUid, Version(data.version).getRecommendedMajorJava());
        Logger::log("game", "Recommended major: %", {std::to_string(recommendedMajor)});
        data.java = JavaList::getDefault(recommendedMajor);
    }

    if (data.java == nullptr) {
        Logger::log("game", "No Java found for instance");
        return {"no java found to run the instance"};
    }

    {
        std::lock_guard<std::mutex> lk(s_progressMutex);
        progress = {};
        s_queuedDownloads.clear();
    }
    toDownload.clear();
    toExtract.clear();

    FileSystem::makePath(data.instance->getGameDirectory());

    data.nativesPath = FileSystem::getAbsolutePath(data.instance->getDirectory() + "natives-" + FileSystem::getRandomUuid() + "/");
    fs::create_directory(data.nativesPath);

    Logger::log("game", "Data init passed");

    clearNatives(data.instance->getDirectory());
    Logger::log("game", "Natives cleared");

    ComponentList::Result componentResult;
    ComponentList::apply(data, "base", componentResult);
    Logger::log("game", "Base components applied");

    CustomComponent::apply(data, true);

    const auto loaderError = Loader::prepare(data);
    if (!loaderError.empty()) {
        return {loaderError};
    }
    ComponentList::apply(data, "loader", componentResult);
    Logger::log("game", "Loader prepared");

    CustomComponent::apply(data, false);

    queueClient(data);
    queueLoaderFiles(data);
    Logger::log("game", "Client queued for download");

    queueLibs(data);
    Logger::log("game", "Libraries queued for download");

    queueAssets(*data.assetIndex);
    Logger::log("game", "Assets queued for download");

    queueLogConfig(data);
    Logger::log("game", "Log config queued for download");

    Http::Result failure;
    if (!downloadParallel(failure)) {
        return {craftError("game files", failure)};
    }
    Logger::log("game", "All files downloaded");

    const auto installError = Loader::finish(data);
    if (!installError.empty()) {
        return {installError};
    }

    extractQueued(data.nativesPath);
    Logger::log("game", "Extracted queued classifiers");

    cleanMappedResources(data);
    mapResources(data);

    assembleClientJar(data);
    Logger::log("game", "Client jar assembled");

    std::vector<std::string> gameArgs;
    gameArgs.emplace_back(FileSystem::getAbsolutePath(data.java->getPath()));
    gameArgs.emplace_back("-Duser.home=" + FileSystem::getAbsolutePath(data.instance->getDirectory()));
    if (instance->enablesMemorySettings()) {
        gameArgs.emplace_back("-Xms" + std::to_string(data.instance->getMinMemory()) + "M");
        gameArgs.emplace_back("-Xmx" + std::to_string(data.instance->getMaxMemory()) + "M");
    }

    for (auto &arg : data.jvmArgs) {
        if (arg.empty()) {
            continue;
        }
        gameArgs.emplace_back(arg);
    }

    for (auto arg : componentResult.jvmArgs) {
        if (arg.empty()) {
            continue;
        }

        fillVariables(arg, data);
        gameArgs.emplace_back(arg);
    }

    const bool hasJvmArguments =
        data.version.contains("arguments") && data.version["arguments"].is_object() && data.version["arguments"].contains("jvm");
    bool providesClasspath = false;
    if (hasJvmArguments) {
        for (const auto &argument : data.version["arguments"]["jvm"]) {
            if (argument.is_string() && argument.get<std::string>().find("${classpath}") != std::string::npos) {
                providesClasspath = true;
            }
        }
    }

    if (!providesClasspath) {
        if (FileSystem::getOs() == "macos") {
            gameArgs.emplace_back("-Xdock:name=" + instance->getName());

            std::string iconArg = "-Xdock:icon=";
            gameArgs.emplace_back(iconArg.append(FileSystem::getAbsolutePath(data.instance->getDirectory() + INSTANCE_ICON_PATH)));
        }

        gameArgs.emplace_back("-Djava.library.path=" + data.nativesPath);
        gameArgs.emplace_back("-Djna.tmpdir=" + data.nativesPath + "jna/");
        gameArgs.emplace_back("-cp");
        gameArgs.emplace_back(compileClasspath(data));
    }
    if (hasJvmArguments) {
        appendMatchingArguments(data, data.version["arguments"]["jvm"], gameArgs);
    }

    ComponentList::applyArgRemovals(gameArgs, componentResult.jvmArgRemovals);

    gameArgs.emplace_back(data.version.at("mainClass").get<std::string>());

    if (data.version.contains("minecraftArguments")) {
        std::vector<std::string> mcArgs;
        stringutils::split(data.version.value("minecraftArguments", ""), ' ', mcArgs);
        for (auto &arg : mcArgs) {
            fillVariables(arg, data);
            gameArgs.emplace_back(arg);
        }

        // Demo mode for before 1.13
        if (data.account->getType() == Account::Type::UNKNOWN) {
            gameArgs.emplace_back("--demo");
        }

        // 13w16a - 13w23a will crash with these, but components take care of it
        gameArgs.emplace_back("--width");
        gameArgs.emplace_back(std::to_string(instance->getWidth()));
        gameArgs.emplace_back("--height");
        gameArgs.emplace_back(std::to_string(instance->getHeight()));

        if (!data.serverIp.empty()) {
            gameArgs.emplace_back("--server");
            gameArgs.emplace_back(data.serverIp);
            gameArgs.emplace_back("--port");
            gameArgs.emplace_back(data.serverPort);
        }
    }

    if (data.version.contains("arguments") && data.version["arguments"].is_object() && data.version["arguments"].contains("game")) {
        appendMatchingArguments(data, data.version["arguments"]["game"], gameArgs);
    }

    for (auto arg : componentResult.gameArgs) {
        if (arg.empty()) {
            continue;
        }

        fillVariables(arg, data);
        gameArgs.emplace_back(arg);
    }

    ComponentList::applyArgRemovals(gameArgs, componentResult.gameArgRemovals);

    return gameArgs;
}
} // namespace core
