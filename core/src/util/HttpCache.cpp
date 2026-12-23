#include "HttpCache.hpp"

#include <algorithm>
#include <ctime>
#include <fstream>
#include <sstream>

#include "../Logger.hpp"
#include "../network/Http.hpp"
#include "FileSystem.hpp"

#define HTTP_CACHE_FILE "cache/http.json"

namespace core {
std::mutex HttpCache::_mutex;

nlohmann::json HttpCache::readEntries() {
    nlohmann::json result = nlohmann::json::object();
    if (!FileSystem::exists(HTTP_CACHE_FILE)) {
        return result;
    }

    try {
        std::ifstream input(HTTP_CACHE_FILE);
        input >> result;
    } catch (const nlohmann::json::exception &) {
        result = nlohmann::json::object();
    }
    return result.is_object() ? result : nlohmann::json::object();
}

void HttpCache::writeEntry(const std::string &url, const nlohmann::json &entry) {
    std::lock_guard<std::mutex> lock(_mutex);
    auto entries = readEntries();
    entries[url] = entry;
    FileSystem::makePath(HTTP_CACHE_FILE, true);
    std::ofstream output(HTTP_CACHE_FILE);
    output << entries.dump(4);
}

long HttpCache::getMaxAge(const std::string &cacheControl) {
    if (cacheControl.find("no-store") != std::string::npos || cacheControl.find("no-cache") != std::string::npos) {
        return 0;
    }

    const auto position = cacheControl.find("max-age=");
    if (position == std::string::npos) {
        return 0;
    }
    try {
        return std::stol(cacheControl.substr(position + 8));
    } catch (const std::exception &) {
        return 0;
    }
}

bool HttpCache::readFile(const std::string &path, std::string &body) {
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        return false;
    }
    std::ostringstream contents;
    contents << input.rdbuf();
    body = contents.str();
    return true;
}

bool HttpCache::get(const std::string &url, const std::string &cacheFile, std::string &body, const int connectTimeout, const long minFreshness) {
    nlohmann::json entry;
    {
        std::lock_guard<std::mutex> lock(_mutex);
        const auto entries = readEntries();
        entry = entries.contains(url) && entries[url].is_object() ? entries[url] : nlohmann::json::object();
    }

    const auto now = static_cast<long>(std::time(nullptr));
    const bool fresh = entry.value("expires", 0L) > now;
    if (fresh && entry.value("missing", false)) {
        return false;
    }
    const bool cached = FileSystem::exists(cacheFile);
    if (cached && fresh) {
        return readFile(cacheFile, body);
    }

    cpr::Header headers;
    if (cached && entry.contains("etag")) {
        headers["If-None-Match"] = entry.value("etag", "");
    }
    if (cached && entry.contains("lastModified")) {
        headers["If-Modified-Since"] = entry.value("lastModified", "");
    }

    Http::Result result = Http::get(url, headers, connectTimeout > 0 ? connectTimeout : Http::DEFAULT_CONNECT_TIMEOUT);
    const auto expires = now + std::max(getMaxAge(result.header("cache-control")), minFreshness);

    if (result.status == 304 && cached) {
        entry["expires"] = expires;
        if (!result.header("etag").empty()) {
            entry["etag"] = result.header("etag");
        }
        writeEntry(url, entry);
        return readFile(cacheFile, body);
    }

    nlohmann::json parsed;
    if (result.status == 200 && Http::parseJson(result, parsed)) {
        body = result.body;
        FileSystem::makePath(cacheFile, true);
        {
            std::ofstream output(cacheFile, std::ios::binary);
            output << body;
        }

        nlohmann::json updated = {{"expires", expires}};
        if (!result.header("etag").empty()) {
            updated["etag"] = result.header("etag");
        }
        if (!result.header("last-modified").empty()) {
            updated["lastModified"] = result.header("last-modified");
        }
        writeEntry(url, updated);
        return true;
    }

    if (result.status == 400 || result.status == 404 || result.status == 410) {
        writeEntry(url, {{"missing", true}, {"expires", expires}});
        return false;
    }

    if (readFile(cacheFile, body)) {
        Logger::log("http", "Using cached copy of %", {url});
        return true;
    }
    return false;
}
} // namespace core
