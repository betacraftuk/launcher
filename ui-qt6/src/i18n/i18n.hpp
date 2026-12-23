#pragma once
#include <QString>
#include <string>

#include <nlohmann/json.hpp>

using json = nlohmann::json;
class i18n {
public:
    static void init();
    static QString translate(const std::string &key);
    static void setLang(const std::string &lang);
    static std::string getLang();
    static json getLangMap();

private:
    static json fallbackLangJson;
    static json langJson;
    static json langMap;
};
