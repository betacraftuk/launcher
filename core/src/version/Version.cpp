#include "Version.hpp"

#include "util/JsonUtils.hpp"
#include "version/VersionList.hpp"

namespace core {
Version::Version(const std::string &versionId) {
    const std::string path = "versions/" + versionId + ".json";
    if (readVersionJson(path)) {
        return;
    }

    if (VersionList::_manifestCache == nullptr) {
        VersionList::fetch();
    }

    if (VersionList::_manifestCache != nullptr) {
        Http::Result result;
        if (VersionList::_manifestCache->download(versionId, result)) {
            readVersionJson(path);
        }
    }
}

JavaDefault Version::getRecommendedMajorJava() const {
    if (!this->data.contains("javaVersion")) {
        return JAVA_8;
    }

    auto javaVersion = this->data.at("javaVersion");
    if (javaVersion.contains("advisedMaxVersion")) {
        return javaVersion.at("advisedMaxVersion").get<JavaDefault>();
    }

    if (javaVersion.contains("majorVersion")) {
        auto major = javaVersion.at("majorVersion").get<int>();
        if (major == 16) {
            major = 17;
        }
        return static_cast<JavaDefault>(major);
    }

    return JAVA_8;
}

bool Version::readVersionJson(const std::string &path) {
    this->data = nullptr;

    try {
        jsonutils::readFile(path, this->data);
    } catch (const nlohmann::json::parse_error &) {
        this->data = nullptr;
    }

    return !this->data.is_null();
}
} // namespace core
