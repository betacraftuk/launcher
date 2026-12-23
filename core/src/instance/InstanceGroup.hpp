#pragma once

#include <utility>

#include <nlohmann/json.hpp>

#include "../util/FileSystem.hpp"
#include "Instance.hpp"

namespace core {
class InstanceGroup {
public:
    InstanceGroup() : uid(FileSystem::getRandomUuid()) {}

    explicit InstanceGroup(const std::string &instance) { this->instancePaths.push_back(instance); }

    explicit InstanceGroup(const nlohmann::json &j) {
        j.at("uid").get_to(this->uid);
        j.at("name").get_to(this->name);
        j.at("instances").get_to(this->instancePaths);
        j.at("expanded").get_to(this->expanded);
    }

    InstanceGroup(std::string uid, std::string name, const std::vector<std::string> &instancePaths) :
        instancePaths(instancePaths), name(std::move(name)), uid(std::move(uid)) {}

    std::string getUid() const { return this->uid; }
    std::string getName() const { return this->name; }
    std::vector<std::string> getInstancePaths() const { return this->instancePaths; }
    std::shared_ptr<Instance> getInstanceAt(long index) const;

    bool isGroup() const { return !this->uid.empty(); }
    bool isExpanded() const { return this->expanded; }
    std::shared_ptr<InstanceGroup> clone() const;

    void setName(const std::string &name) { this->name = name; }
    void setExpanded(bool expanded) { this->expanded = expanded; }
    void replace(const std::vector<std::string> &instancePaths);
    void setGroup(bool group);
    void add(const std::string &instance) { this->instancePaths.push_back(instance); }
    void move(long index, long to);
    void remove(long index);
    void remove(const std::string &path);

    static void toJson(const InstanceGroup &group, nlohmann::json &j);
    nlohmann::json toJson() const;

private:
    std::vector<std::string> instancePaths;
    std::string name;
    std::string uid;
    bool expanded = true;
};
} // namespace core
