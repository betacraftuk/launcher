#pragma once

#include <string>
#include <vector>

namespace core {
struct ImportResult {
    enum Error { NONE, UNSUPPORTED_FORMAT, UNKNOWN_VERSION, FAILED };

    Error error = NONE;
    std::string instancePath;
    std::string minecraftVersion;
    std::string missingLoaderVersion;
    std::vector<std::string> unsupportedComponents;
};

class InstanceImport {
public:
    static bool canImport(const std::string &file);
    static ImportResult importFiles(const std::string &file);
};
} // namespace core
