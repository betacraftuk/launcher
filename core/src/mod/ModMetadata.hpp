#pragma once

#include <cstdint>
#include <map>
#include <mutex>
#include <string>

namespace core {
class ModMetadata {
public:
    std::string name;
    std::string version;

    static bool getCached(const std::string &path, ModMetadata &metadata);
    static ModMetadata get(const std::string &path);
    static void save();

    static ModMetadata scan(const std::string &path);
    static std::string parseRisugamiVersion(const std::string &bytes);
    static bool isCoreMod(const std::string &path);
    static bool isForgeMod(const std::string &path);

private:
    struct Entry {
        uintmax_t size;
        int64_t modified;
        std::string name;
        std::string version;
    };

    static bool stat(const std::string &path, uintmax_t &size, int64_t &modified);
    static void load();
    static std::string clean(const std::string &value);
    static std::string lenient(const std::string &text);
    static void parseFabric(const std::string &text, ModMetadata &metadata);
    static void parseToml(const std::string &text, ModMetadata &metadata);
    static void parseMcmod(const std::string &text, ModMetadata &metadata);
    static std::string parseManifestVersion(const std::string &text);
    static bool hasManifestAttribute(const std::string &manifest, const std::string &attribute);

    static std::map<std::string, Entry> _entries;
    static std::mutex _mutex;
    static bool _loaded;
    static bool _dirty;
};
} // namespace core
