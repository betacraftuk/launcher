#pragma once

#include <QFileSystemWatcher>
#include <QFutureWatcher>
#include <QGroupBox>
#include <QPushButton>
#include <QStandardItemModel>
#include <QStyledItemDelegate>
#include <QTimer>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "../../BaseInstanceWidget.hpp"
#include "../../../Tooltip.hpp"
#include "CheckTreeView.hpp"
#include "component/ComponentList.hpp"
#include "instance/Instance.hpp"
#include "loader/Loader.hpp"
#include "mod/ModMetadata.hpp"

Q_DECLARE_METATYPE(core::Instance::Jar)

namespace Ui {
class GameTabWidget;
}

class GameTabWidget final : public BaseInstanceWidget {
    Q_OBJECT
public:
    enum Kind { MINECRAFT = 1, LOADER, COMPONENT, JAR_MOD_GROUP, JAR_MOD, MOD_GROUP, MOD, LOADER_COMPONENT, CUSTOM_COMPONENT, PLACEHOLDER, CORE_MOD_GROUP };

    class ItemDelegate final : public QStyledItemDelegate {
    public:
        using QStyledItemDelegate::QStyledItemDelegate;
        void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
        QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    };

    explicit GameTabWidget(QWidget *parent = nullptr, const std::shared_ptr<core::Instance> &instance = nullptr);
    ~GameTabWidget() override;
    void writeTo(core::Instance &target) const;
    [[nodiscard]] bool hasPendingChanges() const;
    void applyChanges();
signals:
    void signal_componentToggled(const QString &id, bool enabled);
    void signal_minecraftVersionChanged(const QString &version);
    void signal_loaderChanged(const QString &uid);
public slots:
    void setComponentEnabled(const QString &id, bool enabled);
private slots:
    void onCurrentRowChanged(const QModelIndex &to, const QModelIndex &from);
    void onItemChanged(QStandardItem *item);
    void onInstallLoaderClicked();
    void onChangeVersionClicked();
    void onRemoveClicked();
    void onMoveUpClicked();
    void onMoveDownClicked();
    void onAddJarModClicked();
    void onReplaceJarClicked();
    void onAddModClicked();
    void onAddComponentClicked();
    void onEditComponentClicked();
    void onOpenFolderClicked();
    void onFilesDropped(const QStringList &paths, const QModelIndex &index);
    void populateMods();
    void onLoaderComponentsFetched();
    void onMetadataScanned();
    void onSelectionChanged();
    void onTreeExpanded();

private:
    static constexpr int ListIconSize = 28;
    static constexpr int ListGlyphSize = 16;

    void populate();
    void populateComponents();
    void updateLoaderRow();
    void addJarRow(const core::Instance::Jar &jar, int row = -1);
    void populateModGroup(QStandardItem *group, const std::string &directory);
    void addModRow(QStandardItem *group, const std::string &path, bool checked);
    void updateMetadata(QStandardItem *group);
    void addMods(const QStringList &paths);
    void addModFiles(const QStringList &paths, const std::string &directory);
    [[nodiscard]] QStringList filterJarMods(const QStringList &paths);
    [[nodiscard]] QStringList filterCoreMods(const QStringList &paths);
    [[nodiscard]] bool confirmDetected(const std::string &key, const QStringList &paths);
    [[nodiscard]] bool usesJarMods() const;
    [[nodiscard]] bool detectsJarMods() const;
    [[nodiscard]] bool usesCoreMods() const;
    [[nodiscard]] bool isCoreModTarget(const QStandardItem *item) const;
    void updateGroupVisibility();
    [[nodiscard]] static QIcon listIcon(const QString &name);
    [[nodiscard]] static QList<QStandardItem *> makeGroupRow(const QString &name, const QString &placeholder, const QString &icon, Kind kind);
    void updatePlaceholder(QStandardItem *group);
    [[nodiscard]] const std::set<std::string> &getBaseJarClasses();
    void addJarMods(const QStringList &paths, int row);
    void removeItem(QStandardItem *item);
    [[nodiscard]] QList<QStandardItem *> selectedItems() const;
    void addCustomComponents(const QStringList &paths);
    void addCustomComponentRow(const std::string &file, const std::string &path, bool enabled);
    [[nodiscard]] std::string getModsDirectory() const;
    [[nodiscard]] std::string getCoreModsDirectory() const;
    void moveSelected(int offset);
    void validateLoader();
    void changeMinecraftVersion();
    [[nodiscard]] QStandardItem *currentItem() const;
    [[nodiscard]] static Kind kindOf(const QStandardItem *item);
    [[nodiscard]] std::string queueCopy(const QString &source, const std::string &directory, const std::string &extension);

    std::shared_ptr<core::Instance> _instance;
    std::string _minecraftVersion;
    std::string _loaderUid;
    std::string _loaderVersion;
    std::set<std::string> _disabledLoaderComponents;
    QFutureWatcher<std::vector<core::Loader::Component>> _loaderComponentsWatcher;
    QString _loaderComponentsKey;
    std::map<std::string, std::string> _componentVersions;
    std::vector<core::ComponentList::Info> _components;
    std::string _baseJarClassesPath;
    std::set<std::string> _baseJarClasses;
    QFutureWatcher<void> _metadataWatcher;
    std::set<std::string> _metadataQueue;

    std::map<std::string, std::string> _toCopy;
    std::vector<std::string> _toRemove;

    Ui::GameTabWidget *_ui;
    QStandardItemModel *_model;
    QStandardItem *_minecraftItem = nullptr;
    QStandardItem *_loaderItem = nullptr;
    QStandardItem *_jarModsItem = nullptr;
    QStandardItem *_coreModsItem = nullptr;
    QStandardItem *_modsItem = nullptr;

    Tooltip::Controller *_tooltipController;
    QFileSystemWatcher *_modsWatcher;
    QTimer *_modsReloadTimer;
};
