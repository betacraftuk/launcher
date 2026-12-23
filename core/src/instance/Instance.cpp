#include "Instance.hpp"

#include "../java/JavaList.hpp"
#include "../util/JsonUtils.hpp"
#include "../util/StringUtils.hpp"

#define INSTANCE_HEIGHT_DEFAULT_SIZE 480
#define INSTANCE_WIDTH_DEFAULT_SIZE 854

namespace core {
std::string Instance::getDefaultPath(const std::string &name) {
    return "instances/" + name + "/bc_instance.json";
}

std::string Instance::generatePath() {
    return "instances/" + FileSystem::getRandomUuid() + "/bc_instance.json";
}

void createDefaultData(nlohmann::json &j, const std::string &name, const std::string &version) {
    j = {{"file_version", 1},
        {"name", name},
        {"version", version},
        {"jvm_args_newlines", false},
        {"jvm_args", ""},
        {"jvm_args_enabled", true},
        {"jvm_arg_settings", {{"intel_performance", true}, {"open_modules", true}}},
        {"memory", {{"min", 1024}, {"max", 1024}, {"enabled", true}}},
        {"height", INSTANCE_HEIGHT_DEFAULT_SIZE},
        {"width", INSTANCE_WIDTH_DEFAULT_SIZE},
        {"maximized", false},
        {"fullscreen", false},
        {"game_log", true},
        {"join_server", false},
        {"server_ip", ""},
        {"server_port", ""},
        {"account_uuid", ""},
        {"pvn", ""},
        {"mods", nlohmann::json::array()}};
}

static bool isCharacterAllowed(const char name_char) {
#ifdef _WIN32
    // assume ntfs
    switch (name_char) {
        case '\\':
        case '/':
        case ':':
        case '*':
        case '"':
        case '?':
        case '<':
        case '>':
        case '|':
        case '\0': return false;
        default: return true;
    }
#elif defined(__linux__) || defined(__APPLE__)
    // assume ext4 or apfs
    if (name_char == '/' || name_char == '\0' || name_char == ':') {
        return false;
    }
#endif

    return true;
}

Instance::Instance(const std::string &name, const std::string &group_name, const std::string &version) {
    createDefaultData(this->data, name, version);
    this->group = group_name;
    this->path = getDefaultPath(getName());

    if (!validateName(getName()) || FileSystem::exists(this->path)) {
        this->path = generatePath();
    }
}

Instance::Instance(const std::string &path, const std::string &group_name) {
    this->path = path;
    this->group = group_name;

    jsonutils::readFile(path, this->data);
    this->readJars();
}

bool Instance::validateName(const std::string &name) {
    if (name.empty() || name[0] == '.') {
        return false;
    }

    return std::all_of(name.begin(), name.end(), isCharacterAllowed);
}

bool Instance::create() {
    if (FileSystem::exists(this->path)) {
        throw std::invalid_argument("Instance already exists!");
    }

    FileSystem::makePath(this->path, true);
    this->update();
    return true;
}

void Instance::update() {
    this->writeJars();
    jsonutils::writeFile(this->path, this->data);
}

nlohmann::json Instance::toJson() const {
    Instance copy(*this);
    copy.writeJars();
    return copy.data;
}

std::vector<std::string> Instance::getJvmArguments() const {
    const auto jvmArgs = this->data.at("jvm_args").get<std::string>();

    std::vector<std::string> args;
    if (this->usesNewlinesInArgs()) {
        stringutils::split(jvmArgs, '\n', args);
    } else {
        stringutils::split(jvmArgs, "\n ", args);
    }

    return args;
}

std::vector<std::string> Instance::getRawJvmArguments() const {
    const auto jvmArgs = this->data.at("jvm_args").get<std::string>();

    std::vector<std::string> args;
    stringutils::split(jvmArgs, '\n', args);

    return args;
}

bool Instance::enablesJvmArguments() const {
    if (!this->data.contains("jvm_args_enabled")) {
        return true;
    }
    return this->data["jvm_args_enabled"].get<bool>();
}

std::shared_ptr<Java> Instance::getJava() const {
    if (!this->data.contains("java")) {
        return {nullptr};
    }

    std::shared_ptr<Java> found = JavaList::getByPath(this->data.at("java").value("path", ""));

    if (found == nullptr) {
        return JavaList::matchByData(this->data.at("java"));
    }

    return found;
}

void Instance::setWidth(int width) {
    this->data["width"] = width;
}

void Instance::setHeight(int height) {
    this->data["height"] = height;
}

void Instance::setMinMemory(int memory) {
    this->data["memory"]["min"] = memory;
}

void Instance::setMaxMemory(int memory) {
    this->data["memory"]["max"] = memory;
}

void Instance::setMemorySettingsEnabled(bool enabled) {
    this->data["memory"]["enabled"] = enabled;
}

void Instance::setMaximized(bool maximized) {
    this->data["maximized"] = maximized;
}

void Instance::setFullscreen(bool fullscreen) {
    this->data["fullscreen"] = fullscreen;
}

void Instance::setShowsGameLog(bool showsGameLog) {
    this->data["game_log"] = showsGameLog;
}

void Instance::setJoinServer(bool joinServer) {
    this->data["join_server"] = joinServer;
}

void Instance::setName(const std::string &name) {
    this->data["name"] = name;
}

void Instance::setVersion(const std::string &version) {
    this->data["version"] = version;
}

void Instance::setServerIp(const std::string &serverIp) {
    this->data["server_ip"] = serverIp;
}

void Instance::setServerPort(const std::string &serverPort) {
    this->data["server_port"] = serverPort;
}

void Instance::setAccountId(const std::string &accountId) {
    this->data["account_uuid"] = accountId;
}

void Instance::setCustomPVN(const std::string &pvn) {
    this->data["pvn"] = pvn;
}

void Instance::setDiscordRpc(const nlohmann::json &discordRpc) {
    if (discordRpc.is_null()) {
        this->data.erase("discord_rpc");
        return;
    }

    this->data["discord_rpc"] = discordRpc;
}

void Instance::setJava(const Java *java) {
    if (java == nullptr) {
        this->data.erase("java");
        return;
    }

    Java::toJson(*java, this->data["java"]);
}

void Instance::setJvmArguments(const std::string &jvmArgs) {
    this->data["jvm_args"] = jvmArgs;
}

void Instance::setUsesNewlinesInArgs(bool usesNewlines) {
    this->data["jvm_args_newlines"] = usesNewlines;
}

void Instance::setJvmArgumentsEnabled(const bool enabled) {
    this->data["jvm_args_enabled"] = enabled;
}

void Instance::addTotalPlayTime(const uint64_t seconds) {
    this->data["total_play_time"] = this->getTotalPlayTime() + seconds;
}

void Instance::addLastPlayTime(const uint64_t seconds) {
    this->data["last_play_time"] = this->getLastPlayTime() + seconds;
}

void Instance::resetLastPlayTime() {
    this->data["last_play_time"] = 0;
}

std::string Instance::getDirectory() const {
    const ghc::filesystem::path fsPath = this->path;
    return fsPath.parent_path().string() + "/";
}

std::string Instance::getIcon() const {
    const auto icon = fs::path(this->getDirectory()) / "instance_icon.png";
    if (fs::exists(icon)) {
        return icon.string();
    }
    return {};
}

int Instance::getMinMemory() const {
    if (!this->data.contains("memory")) {
        return 1024;
    }
    return this->data.at("memory").at("min");
}

int Instance::getMaxMemory() const {
    if (!this->data.contains("memory")) {
        return 1024;
    }
    return this->data.at("memory").at("max");
}

bool Instance::enablesMemorySettings() const {
    if (!this->data.contains("memory") || !this->data["memory"].contains("enabled")) {
        return true;
    }
    return this->data["memory"]["enabled"].get<bool>();
}

std::vector<Instance::Jar> Instance::getJars() {
    return this->jars;
}

void Instance::readJars() {
    if (!this->data.contains("jars")) {
        return;
    }

    nlohmann::json array = this->data.at("jars");
    for (const auto &jarModEntry : array) {
        Jar jarMod{};
        if (!jarModEntry.contains("uid")) {
            continue;
        }

        jarMod.uid = jarModEntry.at("uid").get<std::string>();
        jarMod.type = static_cast<JarType>(jarModEntry.value("type", 0));

        if (jarMod.type == MOD && !FileSystem::exists(this->getDirectory() + "jarmods/" + jarMod.uid + ".jar")) {
            continue;
        }

        if (jarMod.type == CUSTOM && !FileSystem::exists(this->getDirectory() + "libraries/" + jarMod.uid + ".jar")) {
            continue;
        }

        jarMod.name = jarModEntry.value("name", "");
        jarMod.version = jarModEntry.value("version", "");
        jarMod.active = jarModEntry.value("active", false);

        this->jars.push_back(jarMod);
    }
}

std::string Instance::getBaseJar() const {
    for (const auto &jar : this->jars) {
        if (jar.type != CUSTOM || !jar.active)
            continue;

        return this->getDirectory() + "libraries/" + jar.uid + ".jar";
    }

    return "";
}

void Instance::setJars(const std::vector<Jar> &jars) {
    this->jars = jars;
}

void Instance::writeJars() {
    nlohmann::json array = nlohmann::json::array();

    for (const auto &jarMod : this->jars) {
        nlohmann::json jarModEntry = nlohmann::json::object();
        jarModEntry["name"] = jarMod.name;
        jarModEntry["version"] = jarMod.version;
        jarModEntry["uid"] = jarMod.uid;
        jarModEntry["type"] = jarMod.type;
        jarModEntry["active"] = jarMod.active;

        array.push_back(jarModEntry);
    }

    this->data["jars"] = array;
}

nlohmann::json Instance::getVersionJson() const {
    nlohmann::json json;
    if (this->hasCustomJson()) {
        jsonutils::readFile(this->getDirectory() + "client.json", json);
        return json;
    }

    jsonutils::readFile("versions/" + this->getVersion() + ".json", json);
    return json;
}

void Instance::resetVersionJson() const {
    if (this->hasCustomJson()) {
        fs::remove(this->getDirectory() + "client.json");
    }
}

void Instance::setCustomVersionJson() const {
    jsonutils::copyFilePretty("versions/" + this->getVersion() + ".json", this->getDirectory() + "client.json");
}

bool Instance::isComponentEnabled(const std::string &id) const {
    if (!this->data.contains("components") || !this->data["components"].contains(id)) {
        return true;
    }
    return this->data["components"][id].value("enabled", true);
}

std::string Instance::getComponentVersion(const std::string &id) const {
    if (!this->data.contains("components") || !this->data["components"].contains(id)) {
        return "";
    }
    return this->data["components"][id].value("version", "");
}

std::string Instance::getLoaderUid() const {
    if (!this->data.contains("loader")) {
        return "";
    }
    return this->data["loader"].value("uid", "");
}

std::string Instance::getLoaderVersion() const {
    if (!this->data.contains("loader")) {
        return "";
    }
    return this->data["loader"].value("version", "");
}

std::vector<std::string> Instance::getDisabledLoaderComponents() const {
    if (!this->data.contains("loader") || !this->data["loader"].contains("disabled") || !this->data["loader"]["disabled"].is_array()) {
        return {};
    }
    return this->data["loader"]["disabled"].get<std::vector<std::string>>();
}

void Instance::setComponentEnabled(const std::string &id, const bool enabled) {
    this->data["components"][id]["enabled"] = enabled;
    this->cleanComponent(id);
}

void Instance::setComponentVersion(const std::string &id, const std::string &version) {
    if (version.empty()) {
        if (this->data.contains("components") && this->data["components"].contains(id)) {
            this->data["components"][id].erase("version");
        }
    } else {
        this->data["components"][id]["version"] = version;
    }
    this->cleanComponent(id);
}

void Instance::cleanComponent(const std::string &id) {
    auto &components = this->data["components"];
    if (components.contains(id) && components[id].value("enabled", true) && !components[id].contains("version")) {
        components.erase(id);
    }
    if (components.empty()) {
        this->data.erase("components");
    }
}

void Instance::setLoader(const std::string &uid, const std::string &version) {
    this->data["loader"] = {{"uid", uid}};
    if (!version.empty()) {
        this->data["loader"]["version"] = version;
    }
}

void Instance::removeLoader() {
    this->data.erase("loader");
}

std::vector<Instance::CustomComponent> Instance::getCustomComponents() const {
    std::vector<CustomComponent> components;
    if (!this->data.contains("customComponents") || !this->data["customComponents"].is_array()) {
        return components;
    }
    for (const auto &entry : this->data["customComponents"]) {
        if (entry.is_object() && entry.contains("file")) {
            components.push_back({entry.value("file", ""), entry.value("enabled", true)});
        }
    }
    return components;
}

void Instance::setCustomComponents(const std::vector<CustomComponent> &components) {
    if (components.empty()) {
        this->data.erase("customComponents");
        return;
    }
    this->data["customComponents"] = nlohmann::json::array();
    for (const auto &component : components) {
        nlohmann::json entry = {{"file", component.file}};
        if (!component.enabled) {
            entry["enabled"] = false;
        }
        this->data["customComponents"].push_back(entry);
    }
}

void Instance::setDisabledLoaderComponents(const std::vector<std::string> &ids) {
    if (!this->data.contains("loader")) {
        return;
    }
    if (ids.empty()) {
        this->data["loader"].erase("disabled");
    } else {
        this->data["loader"]["disabled"] = ids;
    }
}
} // namespace core
