#pragma once

#include "Instance.hpp"
#include "InstanceGroup.hpp"

namespace core {
class InstanceList {
public:
    static void init() { init("instances.json"); }
    static void init(const std::string &pathToList);
    static void update();

    static void setSelected(const std::string &pathToSelected);

    static void replace(const std::vector<InstanceGroup> &groups);
    static void replace(const InstanceGroup &group);

    static void addGroup(const std::shared_ptr<InstanceGroup> &group);
    static void renameGroup(const std::string &uid, const std::string &name);
    static void removeGroup(const std::string &uid, bool removeInstances, bool deleteFiles);
    static void removeInstance(const std::string &path, bool deleteFiles);
    static void renameInstancePath(const std::string &oldPath, const std::string &newPath);

    static std::shared_ptr<Instance> get(const std::string &path);
    static std::shared_ptr<Instance> getSelected();
    static std::string getSelectedPath();
    static std::vector<Instance> getInstances();

    static std::shared_ptr<InstanceGroup> getGroup(const std::string &uid);
    static std::vector<InstanceGroup> getGroups();
    static bool existsGroup(const std::string &uid);

private:
    static std::string selected;
    static std::vector<InstanceGroup> registered;
};
} // namespace core
