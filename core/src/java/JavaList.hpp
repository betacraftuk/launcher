#pragma once

#include <map>

#include <nlohmann/json.hpp>

#include "Java.hpp"
#include "JavaRepo.hpp"

namespace core {

enum JavaDefault { JAVA_8 = 8, JAVA_17 = 17, JAVA_21 = 21, JAVA_25 = 25, JAVA_29 = 29 };

static std::vector<JavaDefault> defaults{JAVA_8, JAVA_17, JAVA_21, JAVA_25, JAVA_29};

class JavaList {
public:
    static void init() { init("java.json"); }
    static void init(const std::string &pathToList);
    static void update();

    static std::shared_ptr<Java> add(const std::string &path);
    static void remove(const std::string &path);
    static void findJavaInstallations();
    static bool refresh(bool all = false);
    static bool isUnversioned(const std::string &path);
    static void setDefault(JavaDefault def, const Java &java);
    static bool setDefaultIfUnset(const Java &java);

    static std::map<JavaDefault, std::shared_ptr<Java>> getDefaults();
    static std::shared_ptr<Java> getDefault(JavaDefault def);
    static std::shared_ptr<Java> getByPath(const std::string &path);
    static std::shared_ptr<JavaRepo> getRecommended(const nlohmann::json &javaVersion);
    static std::vector<Java> getRegistered();
    static std::shared_ptr<Java> matchByData(const nlohmann::json &j);

private:
    static void readDefault(const nlohmann::json &j, JavaDefault def);

    static std::map<JavaDefault, std::shared_ptr<Java>> selected;
    static std::vector<Java> list;
};
} // namespace core
