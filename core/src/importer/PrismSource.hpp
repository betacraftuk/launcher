#pragma once

#include <string>
#include <vector>

namespace core {
class PrismSource {
public:
    explicit PrismSource(const std::string &path);

    bool isValid() const { return this->valid; }
    std::string getName() const;
    std::vector<std::string> list(const std::string &directory) const;
    bool hasDirectory(const std::string &directory) const;
    bool read(const std::string &entry, std::string &contents) const;
    bool extract(const std::string &directory, const std::string &destination) const;

    static bool readFile(const std::string &path, std::string &contents);

private:
    bool findRoot();

    std::string path;
    std::string root;
    std::vector<std::string> entries;
    bool folder;
    bool valid;
};
} // namespace core
