#pragma once

#include <atomic>
#include <string>

#include <nlohmann/json.hpp>

namespace core {
class Betacraft {
public:
    static std::atomic<bool> online;
    static bool hasUpdate(std::string &updateVersion);
};
} // namespace core
