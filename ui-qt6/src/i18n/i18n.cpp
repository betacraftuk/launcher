#include "i18n.hpp"

#include <QCoreApplication>
#include <QDir>
#include <fstream>

#include "Logger.hpp"
#include "Settings.hpp"
#include "util/FileSystem.hpp"

json i18n::fallbackLangJson;
json i18n::langJson;
json i18n::langMap;

void i18n::init() {
    std::string workDir = core::FileSystem::applicationSupportPath;

    if (std::string pathToLangMap = workDir + "/lang/languages.json"; core::FileSystem::exists(pathToLangMap)) {
        std::ifstream langMapFile(pathToLangMap);
        langMap = json::parse(langMapFile);
    } else {
        if (QFile file(":/lang/languages.json"); file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            langMap = json::parse(file.readAll().toStdString());
        }
    }

    std::string langCode = core::Settings::get()->language;
    std::string langFile = workDir + "lang/" + langCode + ".json";
    std::string fallbackLang = ":/lang/en-GB.json";

    if (QFile fallback_file(QString::fromStdString(fallbackLang)); fallback_file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        fallbackLangJson = json::parse(fallback_file.readAll().toStdString());
    }

    if (core::FileSystem::exists(langFile)) {
        std::string absolutePathToLang = core::FileSystem::getAbsolutePath(langFile);
        std::ifstream file(absolutePathToLang);
        langJson = json::parse(file);
    } else {
        if (QFile file(QString::fromStdString(":/lang/" + langCode + ".json")); file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            langJson = json::parse(file.readAll().toStdString());
        } else {
            qWarning() << "Failed to load language file:" << QString::fromStdString(langFile);
            langJson = fallbackLangJson;
        }
    }

    langJson = langJson.flatten();
    fallbackLangJson = fallbackLangJson.flatten();
    core::Logger::log("init", "Languages: % entries", {std::to_string(langMap.size())});
}

QString i18n::translate(const std::string &key) {
    std::string newKey;
    if (key.find('/') == std::string::npos) {
        newKey = "/" + key;
        std::replace(newKey.begin(), newKey.end(), '.', '/');
    } else {
        newKey = key;
    }

    if (langJson.contains(newKey)) {
        return QString::fromStdString(langJson[newKey]);
    }

    if (fallbackLangJson.contains(newKey)) {
        return QString::fromStdString(fallbackLangJson[newKey]);
    }

    return QString::fromStdString(key);
}

void i18n::setLang(const std::string &lang) {
    const auto settings = core::Settings::get();
    settings->language = lang;
    settings->save();

    init();
}

std::string i18n::getLang() {
    return core::Settings::get()->language;
}

json i18n::getLangMap() {
    return langMap;
}
