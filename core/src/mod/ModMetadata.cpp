#include "ModMetadata.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>
#include <vector>

#include <nlohmann/json.hpp>

#include "../util/FileSystem.hpp"
#include "../util/StringUtils.hpp"

#define MOD_METADATA_CACHE_FILE "cache/mod_metadata.json"

namespace core {
std::map<std::string, ModMetadata::Entry> ModMetadata::_entries;
std::mutex ModMetadata::_mutex;
bool ModMetadata::_loaded = false;
bool ModMetadata::_dirty = false;

bool ModMetadata::stat(const std::string &path, uintmax_t &size, int64_t &modified) {
    std::error_code ec;
    size = fs::file_size(path, ec);
    if (ec) {
        return false;
    }

    modified = static_cast<int64_t>(fs::last_write_time(path, ec).time_since_epoch().count());
    return !ec;
}

void ModMetadata::load() {
    if (_loaded) {
        return;
    }

    _loaded = true;

    std::ifstream input(MOD_METADATA_CACHE_FILE);
    const auto json = nlohmann::json::parse(input, nullptr, false);
    if (!json.is_object()) {
        return;
    }

    for (const auto &item : json.items()) {
        const auto &value = item.value();
        if (!value.is_object()) {
            continue;
        }

        _entries[item.key()] = {
            value.value("size", uintmax_t(0)),
            value.value("modified", int64_t(0)),
            value.value("name", ""),
            value.value("version", "")
        };
    }
}

void ModMetadata::save() {
    std::lock_guard<std::mutex> lock(_mutex);
    if (!_dirty) {
        return;
    }

    _dirty = false;

    nlohmann::json entries = nlohmann::json::object();
    for (auto it = _entries.begin(); it != _entries.end();) {
        if (!FileSystem::exists(it->first)) {
            it = _entries.erase(it);
            continue;
        }

        entries[it->first] = {
            {"size", it->second.size},
            {"modified", it->second.modified},
            {"name", it->second.name},
            {"version", it->second.version}
        };
        ++it;
    }

    FileSystem::makePath(MOD_METADATA_CACHE_FILE, true);
    std::ofstream output(MOD_METADATA_CACHE_FILE);
    output << entries.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
}

bool ModMetadata::getCached(const std::string &path, ModMetadata &metadata) {
    uintmax_t size;
    int64_t modified;
    if (!stat(path, size, modified)) {
        return false;
    }

    std::lock_guard<std::mutex> lock(_mutex);
    load();
    const auto it = _entries.find(FileSystem::getAbsolutePath(path));
    if (it == _entries.end() || it->second.size != size || it->second.modified != modified) {
        return false;
    }

    metadata.name = it->second.name;
    metadata.version = it->second.version;
    return true;
}

ModMetadata ModMetadata::get(const std::string &path) {
    ModMetadata metadata;
    if (getCached(path, metadata)) {
        return metadata;
    }

    uintmax_t size;
    int64_t modified;
    if (!stat(path, size, modified)) {
        return metadata;
    }

    metadata = scan(path);

    std::lock_guard<std::mutex> lock(_mutex);
    _entries[FileSystem::getAbsolutePath(path)] = {size, modified, metadata.name, metadata.version};
    _dirty = true;
    return metadata;
}

// nlohmann can't parse invalid UTF-8 but can replace it when dumping
// todo: maybe replace
std::string ModMetadata::lenient(const std::string &text) {
    const auto escaped = nlohmann::json(text).dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
    auto result = nlohmann::json::parse(escaped).get<std::string>();
    std::replace_if(result.begin(), result.end(), [](unsigned char c) { return std::iscntrl(c); }, ' ');
    return result;
}

std::string ModMetadata::clean(const std::string &value) {
    return value.find("${") == std::string::npos ? value : std::string();
}

void ModMetadata::parseFabric(const std::string &text, ModMetadata &metadata) {
    const auto json = nlohmann::json::parse(lenient(text), nullptr, false);
    if (!json.is_object()) {
        return;
    }

    const auto string = [&json](const char *key) {
        return json.contains(key) && json[key].is_string() ? json[key].get<std::string>() : std::string();
    };
    metadata.name = string("name").empty() ? string("id") : string("name");
    metadata.version = clean(string("version"));
}

void ModMetadata::parseToml(const std::string &text, ModMetadata &metadata) {
    std::istringstream stream(text);
    std::string line;
    bool inMods = false;
    bool inMultiline = false;
    while (std::getline(stream, line)) {
        const auto begin = line.find_first_not_of(" \t");
        line = begin == std::string::npos ? std::string() : line.substr(begin);

        const auto occurrences = [&line](const std::string &token) {
            int count = 0;
            for (auto i = line.find(token); i != std::string::npos; i = line.find(token, i + token.size())) {
                count++;
            }
            return count;
        };
        const auto quotes = occurrences("'''") + occurrences("\"\"\"");
        const bool skip = inMultiline;
        inMultiline = inMultiline != (quotes % 2 == 1);
        if (skip || line.empty() || line[0] == '#') {
            continue;
        }

        if (line[0] == '[') {
            if (inMods) {
                break;
            }

            inMods = stringutils::starts_with(line, "[[mods]]");
            continue;
        }

        if (!inMods) {
            continue;
        }

        const auto separator = line.find('=');
        if (separator == std::string::npos) {
            continue;
        }

        auto key = line.substr(0, separator);
        key = key.substr(0, key.find_last_not_of(" \t") + 1);

        auto value = line.substr(separator + 1);
        value = value.substr(std::min(value.size(), value.find_first_not_of(" \t")));
        if (value.empty() || (value[0] != '"' && value[0] != '\'')) {
            continue;
        }

        const auto end = value.find(value[0], 1);
        value = (end == std::string::npos)
            ? std::string()
            : value.substr(1, end - 1);

        if (key == "displayName") {
            metadata.name = value;
        } else if (key == "version") {
            metadata.version = value;
        }
    }
}

void ModMetadata::parseMcmod(const std::string &text, ModMetadata &metadata) {
    const auto json = nlohmann::json::parse(lenient(text), nullptr, false);
    const nlohmann::json *list = &json;
    if (json.is_object() && json.contains("modList")) {
        list = &json["modList"];
    }

    if (!list->is_array() || list->empty() || !(*list)[0].is_object()) {
        return;
    }

    const auto &mod = (*list)[0];
    metadata.name = mod.contains("name") && mod["name"].is_string() ? mod["name"].get<std::string>() : "";
    metadata.version = mod.contains("version") && mod["version"].is_string() ? clean(mod["version"].get<std::string>()) : "";
}

std::string ModMetadata::parseManifestVersion(const std::string &text) {
    std::istringstream stream(text);
    std::string line;
    while (std::getline(stream, line)) {
        if (!stringutils::starts_with(line, "Implementation-Version:")) {
            continue;
        }

        line = line.substr(std::string("Implementation-Version:").size());
        const auto begin = line.find_first_not_of(' ');
        const auto end = line.find_last_not_of(" \r");
        return (begin == std::string::npos)
            ? std::string()
            : line.substr(begin, end - begin + 1);
    }
    return "";
}

// will only parse Version()Ljava/lang/String with a body of exactly ldc <str> + areturn
std::string ModMetadata::parseRisugamiVersion(const std::string &bytes) {
    const auto size = bytes.size();
    const auto u1 = [&bytes, size](size_t at) -> uint32_t {
        return at < size
            ? static_cast<unsigned char>(bytes[at])
            : 0;
    };
    const auto u2 = [&u1](size_t at) -> uint32_t {
        return u1(at) << 8 | u1(at + 1);
    };
    const auto u4 = [&u2](size_t at) -> uint32_t {
        return u2(at) << 16 | u2(at + 2);
    };
    if (u4(0) != 0xCAFEBABE) {
        return "";
    }

    const auto count = u2(8);
    std::vector<size_t> pool(count, 0);
    size_t pos = 10;
    for (uint32_t i = 1; i < count; i++) {
        if (pos >= size) {
            return "";
        }

        pool[i] = pos;
        switch (u1(pos)) {
            case 1:
                pos += 3 + u2(pos + 1);
                break;

            case 7: case 8: case 16: case 19: case 20:
                pos += 3;
                break;

            case 15:
                pos += 4;
                break;

            case 3: case 4: case 9: case 10: case 11: case 12: case 17: case 18:
                pos += 5;
                break;

            case 5: case 6:
                pos += 9;
                i++;
                break;

            default:
                return "";
        }
    }

    const auto utf8 = [&](uint32_t index) -> std::string {
        if (index == 0 || index >= count || u1(pool[index]) != 1 || pool[index] + 3 + u2(pool[index] + 1) > size) {
            return "";
        }

        return bytes.substr(pool[index] + 3, u2(pool[index] + 1));
    };

    pos += 6;
    pos += 2 + 2 * u2(pos);

    for (int members = 0; members < 2; members++) {
        const auto memberCount = u2(pos);
        pos += 2;
        for (uint32_t m = 0; m < memberCount; m++) {
            if (pos >= size) {
                return "";
            }

            const bool target = members == 1
                && utf8(u2(pos + 2)) == "Version"
                && utf8(u2(pos + 4)) == "()Ljava/lang/String;";
            const auto attributeCount = u2(pos + 6);
            pos += 8;
            for (uint32_t a = 0; a < attributeCount; a++) {
                const auto length = u4(pos + 2);
                const auto data = pos + 6;
                pos = data + length;
                if (pos > size) {
                    return "";
                }

                if (!target || utf8(u2(data - 6)) != "Code") {
                    continue;
                }

                const auto codeLength = u4(data + 4);
                const auto code = data + 8;
                uint32_t index = 0;
                if (codeLength == 3 && u1(code) == 0x12 && u1(code + 2) == 0xb0) {
                    index = u1(code + 1);
                } else if (codeLength == 4 && u1(code) == 0x13 && u1(code + 3) == 0xb0) {
                    index = u2(code + 1);
                }

                if (index == 0 || index >= count || u1(pool[index]) != 8) {
                    return "";
                }

                return utf8(u2(pool[index] + 1));
            }
        }
    }
    return "";
}

bool ModMetadata::hasManifestAttribute(const std::string &manifest, const std::string &attribute) {
    std::istringstream stream(manifest);
    std::string line;
    while (std::getline(stream, line)) {
        if (stringutils::starts_with(line, attribute + ":")) {
            return true;
        }
    }
    return false;
}

bool ModMetadata::isCoreMod(const std::string &path) {
    std::string manifest;
    return FileSystem::readArchiveEntry(path, "META-INF/MANIFEST.MF", manifest)
        && hasManifestAttribute(manifest, "FMLCorePlugin");
}

bool ModMetadata::isForgeMod(const std::string &path) {
    bool forgeMod = false;
    FileSystem::scanArchive(path, [&forgeMod](const std::string &name, const std::function<std::string()> &read) {
        if (name == "mcmod.info" || name == "META-INF/mods.toml") {
            forgeMod = true;
        } else if (name == "META-INF/MANIFEST.MF") {
            const auto manifest = read();
            forgeMod = hasManifestAttribute(manifest, "FMLCorePlugin") || hasManifestAttribute(manifest, "TweakClass");
        }
        return !forgeMod;
    });
    return forgeMod;
}

ModMetadata ModMetadata::scan(const std::string &path) {
    std::string fabric, toml, mcmod, manifest, risugamiName, risugamiVersion;
    FileSystem::scanArchive(path, [&](const std::string &name, const std::function<std::string()> &read) {
        if (name == "fabric.mod.json") {
            fabric = read();
            return false;
        }

        if (name == "META-INF/mods.toml" || name == "META-INF/neoforge.mods.toml") {
            toml = read();
        } else if (name == "META-INF/MANIFEST.MF") {
            manifest = read();
        } else if (name == "mcmod.info") {
            mcmod = read();
        } else if (risugamiVersion.empty()
            && stringutils::starts_with(name, "mod_")
            && stringutils::ends_with(name, ".class")
            && name.find('/') == std::string::npos
            && name.find('$') == std::string::npos
        ) {
            if (risugamiName.empty()) {
                risugamiName = name.substr(4, name.size() - 10);
            }

            risugamiVersion = parseRisugamiVersion(read());
        }
        return true;
    });

    ModMetadata metadata;
    if (!fabric.empty()) {
        parseFabric(fabric, metadata);
    } else if (!toml.empty()) {
        parseToml(toml, metadata);
        if (metadata.version == "${file.jarVersion}") {
            metadata.version = parseManifestVersion(manifest);
        }

        metadata.version = clean(metadata.version);
    } else if (!mcmod.empty()) {
        parseMcmod(mcmod, metadata);
    } else if (!risugamiName.empty()) {
        metadata.name = risugamiName;
        metadata.version = risugamiVersion;
    }
    return metadata;
}
} // namespace core
