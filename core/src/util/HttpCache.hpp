#pragma once

#include <mutex>
#include <string>

#include <nlohmann/json.hpp>

namespace core {
class HttpCache {
public:
    static bool get(const std::string &url, const std::string &cacheFile, std::string &body, int connectTimeout = 0, long minFreshness = 0);

private:
    static nlohmann::json readEntries();
    static void writeEntry(const std::string &url, const nlohmann::json &entry);
    static long getMaxAge(const std::string &cacheControl);
    static bool readFile(const std::string &path, std::string &body);

    static std::mutex _mutex;
};
} // namespace core
