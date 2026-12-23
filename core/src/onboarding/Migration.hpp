#pragma once

#include <functional>
#include <string>
#include <vector>

#include "account/MicrosoftAuth.hpp"

namespace core {

enum class MigrationSource { LauncherV1, LauncherV2_2023, MultiMcPrism };

enum class InstanceTransferMode { Copy, Move };

struct MigrationItem {
    MigrationItem() = default;
    MigrationItem(const std::string &id, const std::string &name, const std::string &path, bool selected);
    MigrationItem(const std::string &id, const std::string &name, const std::string &uuid, const std::string &refreshToken, bool selected);

    std::string id;
    std::string name;
    std::string path;
    std::string location;
    std::string version;
    std::string refreshToken;
    bool selected = false;
};

struct MigrationPlan {
    MigrationSource source;
    std::vector<MigrationItem> instances;
    std::vector<MigrationItem> microsoftAccounts;
    InstanceTransferMode transferMode = InstanceTransferMode::Copy;
};

struct MigrationProgress {
    MigrationProgress() = default;
    MigrationProgress(int current, int total, const std::string &message, bool fail = false);

    int current = 0;
    int total = 0;
    std::string message;
    bool fail = false;
    bool incomplete = false;
    std::string name;
};

class PreviousLauncherMigration {
public:
    using AccountStageCallback = std::function<void(const MigrationItem &, MicrosoftAuth::Stage)>;

    explicit PreviousLauncherMigration(MigrationSource source);

    void addLocation(const std::string &location);
    void removeLocation(const std::string &location);
    void clearLocations();

    MigrationSource source() const;
    std::string sourceName() const;
    std::string markerPath() const;
    std::vector<std::string> defaultLocations() const;
    std::vector<std::string> locations() const;
    std::string locationsStr() const;
    std::string filter() const;

    bool isInstallation(const std::string &location) const;
    bool isAvailable() const;
    std::vector<MigrationItem> discoverInstances() const;
    std::vector<MigrationItem> discoverMicrosoftAccounts() const;
    bool migrate(const MigrationPlan &plan, const std::function<void(const MigrationProgress &)> &progressCallback,
        const AccountStageCallback &accountStageCallback = AccountStageCallback()) const;

private:
    std::vector<MigrationItem> readV1InstancesFallback() const;
    std::vector<MigrationItem> readV2Instances() const;
    std::vector<MigrationItem> readPrismInstances() const;
    static MigrationProgress migratePrismInstance(const MigrationPlan &plan, const MigrationItem &instance);
    static void addToGroup(const std::string &instancePath, const std::string &name);
    MigrationSource _source;
    std::vector<std::string> _locations;
};

} // namespace core
