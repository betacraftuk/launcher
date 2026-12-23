#pragma once

#include <fstream>
#include <string>

#include <nlohmann/json.hpp>

#include "FileSystem.hpp"

namespace jsonutils {
static void readFile(const std::string &path, nlohmann::json &json) {
    if (!core::FileSystem::exists(path)) {
        return;
    }

    std::ifstream file(path);
    file >> json;
}

static void writeFile(const std::string &path, const nlohmann::json &json) {
    std::ofstream out(path);
    out << json.dump(4);
}

static void copyFilePretty(const std::string &src, const std::string &dst) {
    nlohmann::json json;
    readFile(src, json);
    writeFile(dst, json);
}
} // namespace jsonutils
