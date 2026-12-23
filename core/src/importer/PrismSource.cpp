#include "PrismSource.hpp"

#include <algorithm>
#include <fstream>
#include <iterator>

#include "../Logger.hpp"
#include "../util/FileSystem.hpp"
#include "../util/StringUtils.hpp"

namespace core {
PrismSource::PrismSource(const std::string &path) : path(path), folder(FileSystem::isDir(path)), valid(false) {
    if (this->folder) {
        this->root = path + "/";
        this->valid = FileSystem::exists(this->root + "mmc-pack.json") && FileSystem::exists(this->root + "instance.cfg");
        return;
    }

    this->valid = FileSystem::listArchiveEntries(path, this->entries) && this->findRoot();
}

bool PrismSource::findRoot() {
    for (const auto &entry : this->entries) {
        if (!stringutils::ends_with(entry, "mmc-pack.json")) {
            continue;
        }

        const auto candidate = entry.substr(0, entry.size() - std::string("mmc-pack.json").size());
        if (std::count(candidate.begin(), candidate.end(), '/') > 1 || (!candidate.empty() && candidate.back() != '/')) {
            continue;
        }

        if (std::find(this->entries.begin(), this->entries.end(), candidate + "instance.cfg") != this->entries.end()) {
            this->root = candidate;
            return true;
        }
    }
    return false;
}

std::string PrismSource::getName() const {
    const fs::path source(this->path);
    return this->folder ? source.filename().string() : source.stem().string();
}

std::vector<std::string> PrismSource::list(const std::string &directory) const {
    std::vector<std::string> files;
    if (this->folder) {
        if (!FileSystem::isDir(this->root + directory)) {
            return files;
        }

        for (const auto &file : FileSystem::getFiles(this->root + directory)) {
            if (!file.directory) {
                files.push_back(directory + "/" + file.name);
            }
        }
        return files;
    }

    for (const auto &entry : this->entries) {
        if (stringutils::starts_with(entry, this->root + directory + "/")) {
            files.push_back(entry.substr(this->root.size()));
        }
    }
    return files;
}

bool PrismSource::hasDirectory(const std::string &directory) const {
    return this->folder ? FileSystem::isDir(this->root + directory) : !this->list(directory).empty();
}

bool PrismSource::readFile(const std::string &path, std::string &contents) {
    if (!fs::is_regular_file(path)) {
        return false;
    }

    std::ifstream input(path, std::ios::binary);
    contents.assign(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
    return !input.bad();
}

bool PrismSource::read(const std::string &entry, std::string &contents) const {
    return this->folder ? readFile(this->root + entry, contents) : FileSystem::readArchiveEntry(this->path, this->root + entry, contents);
}

bool PrismSource::extract(const std::string &directory, const std::string &destination) const {
    if (!this->folder) {
        return FileSystem::extractArchiveEntries(this->path, this->root + directory + "/", destination);
    }

    if (!this->hasDirectory(directory)) {
        return true;
    }

    try {
        FileSystem::copyDir(this->root + directory, destination);
    } catch (const fs::filesystem_error &e) {
        Logger::log("import", "Failed to copy '%': %", {this->root + directory, e.what()});
        return false;
    }
    return true;
}
} // namespace core
