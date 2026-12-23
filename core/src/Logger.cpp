#include "Logger.hpp"

#include <chrono>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <mutex>
#include <sstream>
#include <string>

namespace core {
std::mutex &Logger::logMutex() {
    static std::mutex mutex;
    return mutex;
}

bool Logger::localTime(const std::time_t time, std::tm &result) {
#if defined(_WIN32)
    return localtime_s(&result, &time) == 0;
#elif defined(__unix__) || defined(__APPLE__)
    return localtime_r(&time, &result) != nullptr;
#else
    const auto local = std::localtime(&time);
    if (local == nullptr) {
        return false;
    }
    result = *local;
    return true;
#endif
}

std::string Logger::timestamp() {
    const auto now = std::chrono::system_clock::now();
    const std::time_t now_c = std::chrono::system_clock::to_time_t(now);
    std::tm tm;
    if (!localTime(now_c, tm)) {
        return "[--:--:--]";
    }
    std::ostringstream time_stream;
    time_stream << std::put_time(&tm, "[%H:%M:%S]");
    return time_stream.str();
}

std::string Logger::formatMessage(const std::string &format, std::initializer_list<std::string> args) {
    std::ostringstream msg_stream;
    auto arg = args.begin();

    for (std::string::size_type i = 0; i < format.size(); ++i) {
        if (format[i] != '%') {
            msg_stream << format[i];
            continue;
        }

        if (i + 1 < format.size() && format[i + 1] == '%') {
            msg_stream << '%';
            ++i;
            continue;
        }

        if (arg != args.end()) {
            msg_stream << *arg++;
        } else {
            msg_stream << '%';
        }
    }

    return msg_stream.str();
}

void Logger::log(const std::string &tag, const std::string &format, std::initializer_list<std::string> args) {
    const std::string message = "[" + tag + "] " + formatMessage(format, args);
    const std::string time = timestamp();

    std::lock_guard<std::mutex> lock(logMutex());

    std::cout << message << std::endl;

    std::ofstream file("betacraft.log", std::ios_base::app);

    if (!file.is_open()) {
        std::cerr << "Failed to open log file!" << std::endl;
        return;
    }

    file << time << " " << message << std::endl;
}
} // namespace core
