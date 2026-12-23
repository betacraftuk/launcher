#pragma once

#include <cstdint>
#include <functional>
#include <string>

#include <cpr/cpr.h>
#include <nlohmann/json.hpp>

namespace core {
class Http {
public:
    enum class Error { NONE, OFFLINE, TIMEOUT, TLS, STATUS, INVALID_RESPONSE, CHECKSUM, IO, CANCELED, FAILED };

    struct Result {
        Result() : error(Error::NONE), status(0) {}

        Error error;
        long status;
        std::string url;
        std::string body;
        std::string detail;
        cpr::Header headers;

        bool ok() const;
        bool isConnectionProblem() const;
        bool isRetryable() const;
        std::string header(const std::string &name) const;
        std::string describe() const;
    };

    struct DownloadOptions {
        DownloadOptions() : size(0), attempts(1) {}

        std::string sha1;
        std::string sha256;
        uint64_t size;
        int attempts;
        std::function<bool(uint64_t, uint64_t)> progress;
    };

    static const long DEFAULT_CONNECT_TIMEOUT = 10000;

    static Result get(const std::string &url, const cpr::Header &headers = cpr::Header{}, long connectTimeout = DEFAULT_CONNECT_TIMEOUT);
    static Result head(const std::string &url, long connectTimeout = DEFAULT_CONNECT_TIMEOUT);
    static Result post(const std::string &url, const cpr::Body &body, const cpr::Header &headers = cpr::Header{});
    static Result post(const std::string &url, const cpr::Payload &payload, bool logFailures = true);
    static Result download(const std::string &url, const std::string &destination, const DownloadOptions &options = DownloadOptions());

    static bool parseJson(Result &result, nlohmann::json &out);
    static std::string getUserAgent();

private:
    static void configure(cpr::Session &session, const std::string &url, const cpr::Header &headers, long connectTimeout);
    static Result finish(const char *method, const std::string &url, const cpr::Response &response, bool logFailures = true);
    static Result downloadOnce(const std::string &url, const std::string &destination, const DownloadOptions &options);
    static Error classify(const cpr::Response &response);
    static std::string getHost(const std::string &url);
    static void logFailure(const char *method, const Result &result);
};
} // namespace core
