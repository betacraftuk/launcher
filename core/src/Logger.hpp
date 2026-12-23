#pragma once

#include <ctime>
#include <initializer_list>
#include <mutex>
#include <string>

namespace core {
class Logger {
public:
    static void log(const std::string &tag, const std::string &format, std::initializer_list<std::string> args = {});

private:
    static std::mutex &logMutex();
    static bool localTime(std::time_t time, std::tm &result);
    static std::string timestamp();
    static std::string formatMessage(const std::string &format, std::initializer_list<std::string> args);
};
} // namespace core
