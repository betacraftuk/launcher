#include "CustomComponent.hpp"

#include <algorithm>

#include "../Logger.hpp"
#include "ComponentList.hpp"
#include "../loader/Loader.hpp"
#include "../util/FileSystem.hpp"
#include "../util/JsonUtils.hpp"
#include "../util/StringUtils.hpp"

namespace core {
bool CustomComponent::read(const std::string &path, nlohmann::json &component) {
    component = nullptr;
    try {
        jsonutils::readFile(path, component);
    } catch (const nlohmann::json::exception &e) {
        Logger::log("component", "Failed to parse component %: %", {path, e.what()});
        return false;
    }
    return component.is_object();
}

nlohmann::json CustomComponent::normalize(const nlohmann::json &component) {
    nlohmann::json result = nlohmann::json::object();

    result["libraries"] = nlohmann::json::array();
    for (const auto &key : {"libraries", "+libraries"}) {
        if (component.contains(key) && component[key].is_array()) {
            for (const auto &lib : component[key]) {
                result["libraries"].push_back(lib);
            }
        }
    }
    Loader::normalizeLibraries(result["libraries"]);

    if (component.contains("mainJar") && component["mainJar"].is_object()) {
        nlohmann::json jars = nlohmann::json::array({component["mainJar"]});
        Loader::normalizeLibraries(jars);
        result["mainJar"] = jars[0];
    }

    for (const auto &key : {"mainClass", "minecraftArguments", "logging"}) {
        if (component.contains(key)) {
            result[key] = component[key];
        }
    }

    if (component.contains("arguments") && component["arguments"].is_object()) {
        result["arguments"] = component["arguments"];
    }

    if (component.contains("+jvmArgs") && component["+jvmArgs"].is_array()) {
        for (const auto &argument : component["+jvmArgs"]) {
            result["arguments"]["jvm"].push_back(argument);
        }
    }

    if (component.contains("+tweakers") && component["+tweakers"].is_array()) {
        for (const auto &tweaker : component["+tweakers"]) {
            result["arguments"]["game"].push_back("--tweakClass");
            result["arguments"]["game"].push_back(tweaker);
        }
    }

    bool firstThread = false;
    for (const auto &key : {"traits", "+traits"}) {
        if (!component.contains(key) || !component[key].is_array()) {
            continue;
        }

        for (const auto &trait : component[key]) {
            if (trait.is_string() && trait.get<std::string>() == "FirstThreadOnMacOS") {
                // TODO: Ornithe used to always set this on macOS which broke some versions
                firstThread = true;
                break;
            }
        }
    }

    if (firstThread) {
        nlohmann::json rule = {
            {"action", "allow"},
            {"os", {{"name", "osx"}}}
        };
        result["arguments"]["jvm"].push_back({{"rules", nlohmann::json::array({rule})}, {"value", "-XstartOnFirstThread"}});
    }

    return result;
}

std::string CustomComponent::getName(const nlohmann::json &component, const std::string &file) {
    for (const auto &key : {"name", "id"}) {
        if (component.contains(key) && component[key].is_string() && !component[key].get<std::string>().empty()) {
            return component[key].get<std::string>();
        }
    }
    return file.substr(0, file.rfind(".json"));
}

std::string CustomComponent::getVersion(const nlohmann::json &component) {
    return component.contains("version") && component["version"].is_string() ? component["version"].get<std::string>() : "";
}

int CustomComponent::getRecommendedJava(const std::shared_ptr<Instance> &instance) {
    if (instance == nullptr) {
        return 0;
    }

    int preferred = 0;
    const auto directory = instance->getCustomComponentsDirectory();
    for (const auto &entry : instance->getCustomComponents()) {
        if (!entry.enabled) {
            continue;
        }

        nlohmann::json component;
        if (!read(directory + entry.file, component)) {
            continue;
        }

        if (component.contains("compatibleJavaMajors")
            && component["compatibleJavaMajors"].is_array()
            && !component["compatibleJavaMajors"].empty()
            && component["compatibleJavaMajors"][0].is_number_integer()
        ) {
            preferred = component["compatibleJavaMajors"][0].get<int>();
        } else if (component.contains("javaVersion")
            && component["javaVersion"].is_object()
            && component["javaVersion"].contains("majorVersion")
            && component["javaVersion"]["majorVersion"].is_number_integer()
        ) {
            preferred = component["javaVersion"]["majorVersion"].get<int>();
        }
    }

    return preferred;
}

bool CustomComponent::isBase(const nlohmann::json &component) {
    return component.value("uid", "") == "net.minecraft" || replacesLwjgl(component);
}

bool CustomComponent::replacesLwjgl(const nlohmann::json &component) {
    const auto uid = component.value("uid", "");
    if (uid == "org.lwjgl" || uid == "org.lwjgl3") {
        return true;
    }

    for (const auto &key : {"libraries", "+libraries"}) {
        if (!component.contains(key) || !component[key].is_array()) {
            continue;
        }

        for (const auto &lib : component[key]) {
            const auto name = lib.value("name", "");
            if (stringutils::starts_with(name, "org.lwjgl:lwjgl:") || stringutils::starts_with(name, "org.lwjgl.lwjgl:lwjgl:")) {
                return true;
            }
        }
    }

    return false;
}

void CustomComponent::stripLwjgl(nlohmann::json &version) {
    if (!version.contains("libraries") || !version["libraries"].is_array()) {
        return;
    }

    auto &libraries = version["libraries"];
    libraries.erase(
        std::remove_if(libraries.begin(), libraries.end(), [](const nlohmann::json &lib) {
            const auto name = lib.value("name", "");
            return stringutils::starts_with(name, "org.lwjgl:") || stringutils::starts_with(name, "org.lwjgl.lwjgl:");
        }),
        libraries.end()
    );
}

void CustomComponent::apply(Game::LaunchContext &data, const bool base) {
    const auto directory = data.instance->getCustomComponentsDirectory();
    for (const auto &entry : data.instance->getCustomComponents()) {
        if (!entry.enabled) {
            continue;
        }

        nlohmann::json component;
        if (!read(directory + entry.file, component)) {
            if (base) {
                Logger::log("component", "Skipping custom component %", {entry.file});
            }
            continue;
        }

        if (isBase(component) != base) {
            continue;
        }

        if (!ComponentList::matches(component, data)) {
            Logger::log("component", "Custom component % does not apply", {entry.file});
            continue;
        }

        Logger::log("component", "Applying custom component %", {entry.file});
        if (replacesLwjgl(component)) {
            stripLwjgl(data.version);
        }

        Loader::merge(data.version, normalize(component), true);
    }
}
} // namespace core
