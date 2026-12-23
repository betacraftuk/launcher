#include "InstanceGroup.hpp"

namespace core {
void InstanceGroup::toJson(const InstanceGroup &group, nlohmann::json &j) {
    j["uid"] = group.uid;
    j["name"] = group.name;
    j["instances"] = group.instancePaths;
    j["expanded"] = group.expanded;
}

nlohmann::json InstanceGroup::toJson() const {
    nlohmann::json j;
    toJson(*this, j);
    return j;
}

std::shared_ptr<Instance> InstanceGroup::getInstanceAt(const long index) const {
    return std::make_shared<Instance>(this->instancePaths.at(index), this->name);
}

std::shared_ptr<InstanceGroup> InstanceGroup::clone() const {
    return std::make_shared<InstanceGroup>(std::string(this->uid), std::string(this->name), std::vector<std::string>(this->instancePaths));
}

void InstanceGroup::replace(const std::vector<std::string> &instancePaths) {
    this->instancePaths = std::vector<std::string>(instancePaths);
}

void InstanceGroup::setGroup(const bool group) {
    if (group) {
        this->uid = FileSystem::getRandomUuid();
    } else {
        this->uid = "";
    }
}

void InstanceGroup::move(const long index, long to) {
    const std::string objToMove = this->instancePaths.at(index);

    if (index < to) {
        to--;
    }

    this->instancePaths.erase(this->instancePaths.begin() + index);
    this->instancePaths.insert(this->instancePaths.begin() + to, objToMove);
}

void InstanceGroup::remove(const long index) {
    this->instancePaths.erase(this->instancePaths.begin() + index);
}

void InstanceGroup::remove(const std::string &path) {
    for (size_t i = 0; i < this->instancePaths.size(); i++) {
        if (this->instancePaths.at(i) == path) {
            this->instancePaths.erase(this->instancePaths.begin() + i);
            break;
        }
    }
}
} // namespace core
