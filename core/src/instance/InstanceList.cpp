#include "InstanceList.hpp"

#include <nlohmann/json.hpp>

#include "../util/JsonUtils.hpp"
#include "Logger.hpp"

namespace core {
std::string InstanceList::selected;
std::vector<InstanceGroup> InstanceList::registered;
// NOTE: Paths to instances should be relative when the user doesn't specifically tell to store them elsewhere
// {
//     "selected": "/path/to/instance",
//     "registered": [
//         "/path/to/instance",
//         "/path/to/another/instance",
//         {
//             "name": "group name",
//             "instances": [
//                 "/path/to/instance"
//             ]
//         }
//     ]
// }

void readGroups(const nlohmann::json &registered, std::vector<InstanceGroup> &groups) {
    for (auto &group : registered) {
        if (!group.is_object()) {
            auto singleInstanceGroup = InstanceGroup(group.get<std::string>());

            groups.push_back(singleInstanceGroup);
            continue;
        }

        groups.emplace_back(group);
    }
}

void InstanceList::init(const std::string &pathToList) {
    nlohmann::json instances;
    jsonutils::readFile(pathToList, instances);

    selected = instances.value("selected", "");

    readGroups(instances["registered"], registered);
    Logger::log("init", "Instances: % entries", {std::to_string(registered.size())});
}

void InstanceList::update() {
    nlohmann::json instances;
    instances["selected"] = selected;
    instances["registered"] = nlohmann::json::array();

    for (auto &group : registered) {
        if (!group.isGroup()) {
            // no group, write as standalone
            for (auto &path : group.getInstancePaths()) {
                instances["registered"].push_back(path);
            }
        } else {
            instances["registered"].push_back(group.toJson());
        }
    }

    jsonutils::writeFile("instances.json", instances);
}

std::shared_ptr<InstanceGroup> readGroup(const nlohmann::json &group) {
    return std::make_shared<InstanceGroup>(group);
}

std::vector<Instance> InstanceList::getInstances() {
    std::vector<Instance> instances;

    for (auto &group : registered) {
        if (!group.isGroup()) {
            instances.emplace_back(group.getInstancePaths().at(0), "");
        } else {
            std::vector<std::string> instancePaths = group.getInstancePaths();

            for (auto &path : instancePaths) {
                instances.emplace_back(path, group.getName());
            }
        }
    }

    return instances;
}

std::shared_ptr<InstanceGroup> InstanceList::getGroup(const std::string &uid) {
    if (uid.empty()) {
    label1:
        return {nullptr};
    }

    for (auto &group : registered) {
        if (uid == group.getUid()) {
            return group.clone();
        }
    }

    goto label1;
}

// Standalone instances (belonging to no group) appear as
// the only Instance in their InstanceGroup object with blank group name ("")
std::vector<InstanceGroup> InstanceList::getGroups() {
    return registered;
}

void InstanceList::replace(const std::vector<InstanceGroup> &groups) {
    registered = std::vector<InstanceGroup>(groups);
}

void InstanceList::replace(const InstanceGroup &group) {
    std::vector<InstanceGroup> newGroups;
    for (const auto &regGroup : registered) {
        if (regGroup.getUid() == group.getUid()) {
            newGroups.push_back(group);
        } else {
            newGroups.push_back(regGroup);
        }
    }
    registered = newGroups;
}

void InstanceList::setSelected(const std::string &pathToSelected) {
    selected = pathToSelected;
}

std::shared_ptr<Instance> InstanceList::getSelected() {
    if (!selected.empty()) {
        return get(selected);
    }

    return {nullptr};
}

std::string InstanceList::getSelectedPath() {
    return selected;
}

std::shared_ptr<Instance> InstanceList::get(const std::string &path) {
    if (!FileSystem::exists(path)) {
        return nullptr;
    }

    std::string groupName;
    const std::vector<InstanceGroup> groups = getGroups();

    for (auto &group : groups) {
        std::vector<std::string> instancePaths = group.getInstancePaths();
        if (instancePaths.empty()) {
            continue;
        }

        if (std::find(instancePaths.begin(), instancePaths.end(), path) == instancePaths.end()) {
            continue;
        }

        groupName = group.getName();
        break;
    }

    return std::make_shared<Instance>(path, groupName);
}

bool InstanceList::existsGroup(const std::string &uid) {
    if (uid.empty()) {
        return false;
    }

    for (auto &group : registered) {
        if (uid == group.getUid()) {
            return true;
        }
    }

    return false;
}

void InstanceList::addGroup(const std::shared_ptr<InstanceGroup> &group) {
    if (!existsGroup(group->getUid())) {
        registered.push_back(*group);
    }
    // TODO: maybe handle when group doesn't get added? rare edge-case if two uuids collide
}

void InstanceList::renameGroup(const std::string &uid, const std::string &name) {
    const auto it =
        std::find_if(registered.begin(), registered.end(), [&uid](const InstanceGroup &group) { return group.getUid() == uid; });

    if (it != registered.end()) {
        it->setName(name);
    }
}

void InstanceList::renameInstancePath(const std::string &oldPath, const std::string &newPath) {
    for (auto &group : registered) {
        const auto paths = group.getInstancePaths();
        if (std::find(paths.begin(), paths.end(), oldPath) == paths.end()) {
            continue;
        }
        group.remove(oldPath);
        group.add(newPath);
        break;
    }
    if (selected == oldPath) {
        selected = newPath;
    }
}

void InstanceList::removeInstance(const std::string &path, const bool deleteFiles) {
    for (long i = 0; i < static_cast<long>(registered.size()); i++) {
        auto &group = registered[i];
        const auto paths = group.getInstancePaths();
        if (std::find(paths.begin(), paths.end(), path) == paths.end()) {
            continue;
        }

        if (!group.isGroup()) {
            registered.erase(registered.begin() + i);
        } else {
            group.remove(path);
            if (group.getInstancePaths().empty()) {
                registered.erase(registered.begin() + i);
            }
        }

        if (deleteFiles) {
            const fs::path fsPath = path;
            FileSystem::removeDir(fsPath.parent_path().string());
        }

        if (selected == path) {
            selected.clear();
        }
        break;
    }
}

void InstanceList::removeGroup(const std::string &uid, const bool removeInstances, const bool deleteFiles) {
    for (long i = 0; i < registered.size(); i++) {
        auto instanceGroup = registered.at(i);
        if (instanceGroup.getUid() != uid) {
            continue;
        }

        if (!removeInstances) {
            auto paths = instanceGroup.getInstancePaths();
            // preserve order
            std::reverse(paths.begin(), paths.end());

            for (auto &path : paths) {
                InstanceGroup group(path);
                registered.insert(registered.begin() + i + 1, group);
            }
        } else if (deleteFiles) {
            const auto paths = instanceGroup.getInstancePaths();
            for (auto &path : paths) {
                fs::path fsPath = path;
                FileSystem::removeDir(fsPath.parent_path().string());
            }
        }

        registered.erase(registered.begin() + i);
        break;
    }
}
} // namespace core
