#include "ServerListLocal.hpp"

#include <algorithm>

#include <nlohmann/json.hpp>

#include "../util/JsonUtils.hpp"

namespace core {
std::vector<ServerLocal> ServerListLocal::_servers;
std::map<std::string, ServerGroup> ServerListLocal::_groups;
std::map<std::string, std::string> ServerListLocal::_instanceMap;

void ServerListLocal::init() {
    _servers.clear();
    _groups.clear();
    _instanceMap.clear();

    nlohmann::json j;
    jsonutils::readFile("server_config.json", j);

    if (!j.is_object()) {
        return;
    }

    if (j.contains("servers") && j["servers"].is_object()) {
        for (auto it = j["servers"].begin(); it != j["servers"].end(); ++it) {
            const std::string &addr = it.key();
            const auto &val = it.value();
            ServerLocal s;
            s.address = addr;
            s.name = val.value("name", addr);
            s.description = val.contains("description") && val["description"].is_string() ? val["description"].get<std::string>() : "";
            s.version = val.value("version", "");
            s.icon = val.contains("icon") && val["icon"].is_string() ? val["icon"].get<std::string>() : "";
            _servers.push_back(s);
        }
    }

    if (j.contains("groups") && j["groups"].is_object()) {
        for (auto it = j["groups"].begin(); it != j["groups"].end(); ++it) {
            const std::string &groupName = it.key();
            const auto &groupVal = it.value();
            if (!groupVal.is_object())
                continue;
            ServerGroup g;
            g.collapsed = groupVal.value("collapsed", false);
            if (groupVal.contains("list") && groupVal["list"].is_array()) {
                for (auto &addr : groupVal["list"]) {
                    if (addr.is_string()) {
                        g.list.push_back(addr.get<std::string>());
                    }
                }
            }
            _groups[groupName] = g;
        }
    }

    if (j.contains("instance_map") && j["instance_map"].is_object()) {
        for (auto it = j["instance_map"].begin(); it != j["instance_map"].end(); ++it) {
            if (it.value().is_string()) {
                _instanceMap[it.key()] = it.value().get<std::string>();
            }
        }
    }
}

void ServerListLocal::update() {
    nlohmann::json j;

    j["servers"] = nlohmann::json::object();
    for (auto &s : _servers) {
        nlohmann::json entry;
        entry["name"] = s.name;
        entry["description"] = s.description.empty() ? nlohmann::json(nullptr) : nlohmann::json(s.description);
        entry["version"] = s.version;
        entry["icon"] = s.icon.empty() ? nlohmann::json(nullptr) : nlohmann::json(s.icon);
        j["servers"][s.address] = entry;
    }

    j["groups"] = nlohmann::json::object();
    for (auto &_group : _groups) {
        const std::string &groupName = _group.first;
        ServerGroup &g = _group.second;
        nlohmann::json groupJson;
        groupJson["collapsed"] = g.collapsed;
        groupJson["list"] = nlohmann::json::array();
        for (auto &addr : g.list) {
            groupJson["list"].push_back(addr);
        }
        j["groups"][groupName] = groupJson;
    }

    j["instance_map"] = nlohmann::json::object();
    for (auto &it : _instanceMap) {
        j["instance_map"][it.first] = it.second;
    }

    jsonutils::writeFile("server_config.json", j);
}

void ServerListLocal::add(const ServerLocal &server) {
    for (auto &s : _servers) {
        if (s.address == server.address) {
            s = server;
            update();
            return;
        }
    }
    _servers.push_back(server);
    update();
}

void ServerListLocal::remove(const std::string &address) {
    _servers.erase(
        std::remove_if(_servers.begin(), _servers.end(), [&](const ServerLocal &s) { return s.address == address; }), _servers.end());

    for (auto &_group : _groups) {
        _group.second.list.erase(std::remove(_group.second.list.begin(), _group.second.list.end(), address), _group.second.list.end());
    }

    update();
}

bool ServerListLocal::exists(const std::string &address) {
    return std::any_of(_servers.begin(), _servers.end(), [&](const ServerLocal &s) { return s.address == address; });
}

std::vector<ServerLocal> ServerListLocal::getAll() {
    return _servers;
}

bool ServerListLocal::isFavorited(const std::string &address) {
    auto it = _groups.find("Favorites");
    if (it == _groups.end())
        return false;
    return std::find(it->second.list.begin(), it->second.list.end(), address) != it->second.list.end();
}

void ServerListLocal::setFavorited(const std::string &address, bool favorited) {
    auto &g = _groups["Favorites"];
    auto it = std::find(g.list.begin(), g.list.end(), address);
    if (favorited && it == g.list.end()) {
        g.list.push_back(address);
    } else if (!favorited && it != g.list.end()) {
        g.list.erase(it);
    }
    update();
}

std::vector<std::string> ServerListLocal::getFavorited() {
    auto it = _groups.find("Favorites");
    if (it == _groups.end())
        return {};
    return it->second.list;
}

bool ServerListLocal::isGroupCollapsed(const std::string &groupName) {
    auto it = _groups.find(groupName);
    if (it == _groups.end())
        return false;
    return it->second.collapsed;
}

void ServerListLocal::setGroupCollapsed(const std::string &groupName, bool collapsed) {
    _groups[groupName].collapsed = collapsed;
    update();
}

std::string ServerListLocal::getInstanceForServer(const std::string &address) {
    auto it = _instanceMap.find(address);
    if (it == _instanceMap.end())
        return {};
    return it->second;
}

void ServerListLocal::setInstanceForServer(const std::string &address, const std::string &instancePath) {
    _instanceMap[address] = instancePath;
    update();
}

void ServerListLocal::unsetInstanceForServer(const std::string &address) {
    _instanceMap.erase(address);
    update();
}
} // namespace core
