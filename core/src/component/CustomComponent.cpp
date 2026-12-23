#include "CustomComponent.hpp"

#include "../Logger.hpp"
#include "ComponentList.hpp"
#include "../loader/Loader.hpp"
#include "../util/FileSystem.hpp"
#include "../util/JsonUtils.hpp"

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

void CustomComponent::apply(Game::LaunchContext &data) {
    const auto directory = data.instance->getCustomComponentsDirectory();
    for (const auto &entry : data.instance->getCustomComponents()) {
        if (!entry.enabled) {
            continue;
        }

        nlohmann::json component;
        if (!read(directory + entry.file, component)) {
            Logger::log("component", "Skipping custom component %", {entry.file});
            continue;
        }

        if (!ComponentList::matches(component, data)) {
            Logger::log("component", "Custom component % does not apply", {entry.file});
            continue;
        }

        Logger::log("component", "Applying custom component %", {entry.file});
        Loader::merge(data.version, normalize(component), true);
    }
}
} // namespace core
