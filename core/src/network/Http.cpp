#include "Http.hpp"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <thread>

#include "../Logger.hpp"
#include "../util/FileSystem.hpp"
#include "../util/Sha256Utils.hpp"
#include "Networking.hpp"

namespace core {
bool Http::Result::ok() const {
    return this->error == Error::NONE;
}

bool Http::Result::isConnectionProblem() const {
    return this->error == Error::OFFLINE
        || this->error == Error::TIMEOUT
        || this->error == Error::TLS;
}

std::string Http::Result::header(const std::string &name) const {
    const auto it = this->headers.find(name);
    return it == this->headers.end() ? std::string() : it->second;
}

std::string Http::Result::describe() const {
    const std::string host = getHost(this->url);
    switch (this->error) {
        case Error::NONE:
            return "success";

        case Error::OFFLINE:
            return "couldn't connect to " + host;

        case Error::TIMEOUT:
            return "connection to " + host + " timed out";

        case Error::TLS:
            return "couldn't establish a tls connection to " + host;

        case Error::STATUS:
            if (this->status == 404 || this->status == 410) {
                return host + " doesn't have the requested file (" + std::to_string(this->status) + ")";
            }
            if (this->status == 429 || this->status >= 500) {
                return host + " couldn't handle the request (" + std::to_string(this->status) + ")";
            }
            return host + " refused the request (" + std::to_string(this->status) + ")";

        case Error::INVALID_RESPONSE:
            return host + " sent an invalid response";

        case Error::CHECKSUM:
            return "file from " + host + " was corrupted while downloading";

        case Error::IO:
            return "downloaded file couldn't be saved (" + this->detail + ")";

        case Error::CANCELED:
            return "download was canceled";

        case Error::FAILED:
        default:
            return "request to " + host + " failed (" + this->detail + ")";
    }
}

Http::Result Http::get(const std::string &url, const cpr::Header &headers, const long connectTimeout) {
    cpr::Session session;
    configure(session, url, headers, connectTimeout);
    return finish("GET", url, session.Get());
}

Http::Result Http::head(const std::string &url, const long connectTimeout) {
    cpr::Session session;
    configure(session, url, cpr::Header{}, connectTimeout);
    return finish("HEAD", url, session.Head());
}

Http::Result Http::post(const std::string &url, const cpr::Body &body, const cpr::Header &headers) {
    cpr::Session session;
    configure(session, url, headers, DEFAULT_CONNECT_TIMEOUT);
    session.SetBody(body);
    return finish("POST", url, session.Post());
}

Http::Result Http::post(const std::string &url, const cpr::Payload &payload, const bool logFailures) {
    cpr::Session session;
    configure(session, url, cpr::Header{}, DEFAULT_CONNECT_TIMEOUT);
    session.SetPayload(payload);
    return finish("POST", url, session.Post(), logFailures);
}

Http::Result Http::download(const std::string &url, const std::string &destination, const DownloadOptions &options) {
    Result result;
    const int attempts = std::max(1, options.attempts);
    for (int attempt = 1; attempt <= attempts; ++attempt) {
        if (attempt > 1) {
            std::this_thread::sleep_for(std::chrono::seconds(2 * (attempt - 1)));
            Logger::log("http", "Retrying download of % (attempt %/%)", {url, std::to_string(attempt), std::to_string(attempts)});
        }

        result = downloadOnce(url, destination, options);
        if (result.ok() || !result.isRetryable()) {
            break;
        }
    }
    return result;
}

bool Http::parseJson(Result &result, nlohmann::json &out) {
    if (!result.ok()) {
        return false;
    }

    try {
        out = nlohmann::json::parse(result.body);
        return true;
    } catch (const nlohmann::json::exception &e) {
        result.error = Error::INVALID_RESPONSE;
        result.detail = e.what();
        logFailure("PARSE", result);
        return false;
    }
}

void Http::configure(cpr::Session &session, const std::string &url, const cpr::Header &headers, const long connectTimeout) {
    cpr::Header allHeaders{{"User-Agent", getUserAgent()}};
    for (const auto &header : headers) {
        allHeaders[header.first] = header.second;
    }

    session.SetUrl(cpr::Url{url});
    session.SetHeader(allHeaders);
    session.SetConnectTimeout(cpr::ConnectTimeout{std::chrono::milliseconds(connectTimeout)});
    session.SetLowSpeed(cpr::LowSpeed{1, 30});
}

Http::Result Http::finish(const char *method, const std::string &url, const cpr::Response &response, const bool logFailures) {
    Result result;
    result.url = url;
    result.status = response.status_code;
    result.body = response.text;
    result.headers = response.header;
    result.detail = response.error.message;
    result.error = classify(response);

    if (result.isConnectionProblem()) {
        Networking::reportUnreachable();
    } else if (result.status != 0) {
        Networking::reportReachable();
    }

    if (logFailures && !result.ok()) {
        logFailure(method, result);
    }

    return result;
}

Http::Result Http::downloadOnce(const std::string &url, const std::string &destination, const DownloadOptions &options) {
    const std::string partial = destination + ".part";

    Result result;
    result.url = url;
    try {
        FileSystem::makePath(destination, true);
    } catch (const fs::filesystem_error &e) {
        result.error = Error::IO;
        result.detail = e.what();
        logFailure("GET", result);
        return result;
    }

    cpr::Response response;
    {
        std::ofstream file(partial, std::ios::binary);
        if (!file) {
            result.error = Error::IO;
            result.detail = "couldn't open " + partial + " for writing";
            logFailure("GET", result);
            return result;
        }

        cpr::Session session;
        configure(session, url, cpr::Header{}, DEFAULT_CONNECT_TIMEOUT);
        if (options.progress) {
            const auto progress = options.progress;
            session.SetProgressCallback(cpr::ProgressCallback(
                [progress](cpr::cpr_pf_arg_t downloadTotal, cpr::cpr_pf_arg_t downloadNow, cpr::cpr_pf_arg_t, cpr::cpr_pf_arg_t, intptr_t) {
                    return progress(static_cast<uint64_t>(downloadNow), static_cast<uint64_t>(downloadTotal));
                }));
        }
        response = session.Download(file);
        file.close();

        if (file.fail() && response.error.code == cpr::ErrorCode::OK) {
            std::error_code ignored;
            fs::remove(partial, ignored);
            result.error = Error::IO;
            result.detail = "couldn't write " + partial;
            logFailure("GET", result);
            return result;
        }
    }

    result = finish("GET", url, response);
    if (!result.ok()) {
        std::error_code ignored;
        fs::remove(partial, ignored);
        return result;
    }

    std::string mismatch;
    if (options.size != 0 && FileSystem::getSize(partial) != options.size) {
        mismatch = "expected " + std::to_string(options.size) + " bytes, got " + std::to_string(FileSystem::getSize(partial));
    } else if (!options.sha1.empty()) {
        std::string expected = options.sha1;
        std::transform(expected.begin(), expected.end(), expected.begin(), ::tolower);
        const std::string actual = FileSystem::getSha1(partial);
        if (actual != expected) {
            mismatch = "expected sha1 " + expected + ", got " + actual;
        }
    } else if (!options.sha256.empty()) {
        std::string expected = options.sha256;
        std::transform(expected.begin(), expected.end(), expected.begin(), ::tolower);
        const std::string actual = sha256utils::fromFile(partial);
        if (actual != expected) {
            mismatch = "expected sha256 " + expected + ", got " + actual;
        }
    }

    if (!mismatch.empty()) {
        std::error_code ignored;
        fs::remove(partial, ignored);
        result.error = Error::CHECKSUM;
        result.detail = mismatch;
        logFailure("GET", result);
        return result;
    }

    std::error_code error;
    fs::rename(partial, destination, error);
    if (error) {
        fs::remove(destination, error);
        fs::rename(partial, destination, error);
    }
    if (error) {
        fs::remove(partial, error);
        result.error = Error::IO;
        result.detail = "couldn't move download to " + destination + ": " + error.message();
        logFailure("GET", result);
    }
    return result;
}

Http::Error Http::classify(const cpr::Response &response) {
    switch (response.error.code) {
        case cpr::ErrorCode::OK:
            break;

        case cpr::ErrorCode::CONNECTION_FAILURE:
        case cpr::ErrorCode::HOST_RESOLUTION_FAILURE:
        case cpr::ErrorCode::PROXY_RESOLUTION_FAILURE:
        case cpr::ErrorCode::NETWORK_RECEIVE_ERROR:
        case cpr::ErrorCode::NETWORK_SEND_FAILURE:
        case cpr::ErrorCode::EMPTY_RESPONSE:
            return Error::OFFLINE;

        case cpr::ErrorCode::OPERATION_TIMEDOUT:
            return Error::TIMEOUT;

        case cpr::ErrorCode::SSL_CONNECT_ERROR:
        case cpr::ErrorCode::SSL_LOCAL_CERTIFICATE_ERROR:
        case cpr::ErrorCode::SSL_REMOTE_CERTIFICATE_ERROR:
        case cpr::ErrorCode::SSL_CACERT_ERROR:
        case cpr::ErrorCode::GENERIC_SSL_ERROR:
            return Error::TLS;

        case cpr::ErrorCode::REQUEST_CANCELLED:
            return Error::CANCELED;

        default:
            return Error::FAILED;
    }

    if (response.status_code < 200 || response.status_code >= 400) {
        return Error::STATUS;
    }

    return Error::NONE;
}

bool Http::Result::isRetryable() const {
    switch (this->error) {
        case Error::OFFLINE:
        case Error::TIMEOUT:
        case Error::CHECKSUM:
            return true;

        case Error::STATUS:
            return this->status == 408
                || this->status == 429
                || this->status >= 500;

        default:
            return false;
    }
}

std::string Http::getHost(const std::string &url) {
    std::string::size_type start = url.find("://");
    start = start == std::string::npos ? 0 : start + 3;
    const std::string::size_type end = url.find_first_of("/?#", start);
    return url.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

std::string Http::getUserAgent() {
    return "Betacraft/" BETACRAFT_FULL_VERSION " (" + FileSystem::getOs() + "; " + FileSystem::getArch() + ")";
}

void Http::logFailure(const char *method, const Result &result) {
    Logger::log("http",
        "HTTP % % failed: % [status %, %]",
        {
            method,
            result.url,
            result.describe(),
            std::to_string(result.status),
            result.detail.empty() ? "no details" : result.detail
        }
    );
}
} // namespace core
