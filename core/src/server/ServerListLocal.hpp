#pragma once

#include <map>
#include <string>
#include <vector>

namespace core {
struct ServerLocal {
    std::string address;
    std::string name;
    std::string description;
    std::string version;
    std::string icon; // base64-encoded PNG, empty if not set
};

struct ServerGroup {
    std::vector<std::string> list;
    bool collapsed = false;
};

class ServerListLocal {
public:
    static void init();
    static void update();

    static void add(const ServerLocal &server);
    static void remove(const std::string &address);
    static bool exists(const std::string &address);
    static std::vector<ServerLocal> getAll();

    static bool isFavorited(const std::string &address);
    static void setFavorited(const std::string &address, bool favorited);
    static std::vector<std::string> getFavorited();

    static bool isGroupCollapsed(const std::string &groupName);
    static void setGroupCollapsed(const std::string &groupName, bool collapsed);

    static std::string getInstanceForServer(const std::string &address);
    static void setInstanceForServer(const std::string &address, const std::string &instancePath);
    static void unsetInstanceForServer(const std::string &address);

private:
    static std::vector<ServerLocal> _servers;
    static std::map<std::string, ServerGroup> _groups;
    static std::map<std::string, std::string> _instanceMap;
};
} // namespace core
