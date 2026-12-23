#include "GameTabWidget.hpp"

#include <algorithm>
#include <set>

#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHeaderView>
#include <QInputDialog>
#include <QPainter>
#include <QtConcurrent>
#include <QUrl>
#include <QVBoxLayout>

#include "../../../../theme/LauncherStyle.hpp"
#include "../../../../theme/icons/Icons.hpp"
#include "../../../MessageDialog.hpp"
#include "../../VersionSelectionWidget.hpp"
#include "../LoaderDialog.hpp"
#include "Betacraft.hpp"
#include "Game.hpp"
#include "component/CustomComponent.hpp"
#include "loader/Loader.hpp"
#include "util/JsonUtils.hpp"
#include "ui_GameTabWidget.h"
#include "util/StringUtils.hpp"

static constexpr int KindRole = Qt::UserRole + 1;
static constexpr int ValueRole = Qt::UserRole + 2;
static constexpr int TooltipRole = Qt::UserRole + 3;
static constexpr int PlaceholderRole = Qt::UserRole + 4;
static constexpr int MinimumRowHeight = 32;
static constexpr int CheckRole = CheckTreeView::CheckRole;

static bool isChecked(const QStandardItem *item) {
    return item->data(CheckRole).toBool();
}

static QList<QStandardItem *> makeRow(const QString &name, const QString &version, GameTabWidget::Kind kind, bool checkable = false) {
    auto *nameItem = new QStandardItem(name);
    auto *versionItem = new QStandardItem(version);
    nameItem->setEditable(false);
    versionItem->setEditable(false);
    if (checkable) {
        nameItem->setData(true, CheckRole);
    }
    nameItem->setData(kind, KindRole);
    versionItem->setData(kind, KindRole);
    return {nameItem, versionItem};
}

static bool isGroup(const QModelIndex &index) {
    const auto kind = index.data(KindRole).toInt();
    return kind == GameTabWidget::JAR_MOD_GROUP || kind == GameTabWidget::CORE_MOD_GROUP || kind == GameTabWidget::MOD_GROUP;
}

static int entryCount(const QModelIndex &group) {
    const auto *model = group.model();
    const int rows = model->rowCount(group);
    return rows == 1 && model->index(0, 0, group).data(KindRole).toInt() == GameTabWidget::PLACEHOLDER ? 0 : rows;
}

static QString countText(const QModelIndex &index) {
    return isGroup(index) && index.column() == 0 ? QStringLiteral(" (%1)").arg(entryCount(index)) : QString();
}

void GameTabWidget::ItemDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const {
    QStyledItemDelegate::paint(painter, option, index);
    const QString count = countText(index);
    if (count.isEmpty()) {
        return;
    }

    const QStyle *style = option.widget != nullptr ? option.widget->style() : QApplication::style();
    QStyleOptionViewItem opt = option;
    initStyleOption(&opt, index);
    const auto *launcherStyle = dynamic_cast<const LauncherStyle *>(style);
    QRect textRect;
    if (launcherStyle != nullptr) {
        textRect = launcherStyle->itemViewTextRect(opt, opt.widget);
    } else {
        const int margin = style->pixelMetric(QStyle::PM_FocusFrameHMargin, &opt, opt.widget) + 1;
        textRect = style->subElementRect(QStyle::SE_ItemViewItemText, &opt, opt.widget).adjusted(margin, 0, -margin, 0);
    }
    textRect.setLeft(textRect.left() + opt.fontMetrics.horizontalAdvance(opt.text));

    painter->save();
    painter->setFont(opt.font);
    painter->setPen(LauncherStyle::itemViewDimmedTextColor(opt));
    painter->drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter, count);
    painter->restore();
}

QSize GameTabWidget::ItemDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const {
    QSize size = QStyledItemDelegate::sizeHint(option, index);
    size.rwidth() += option.fontMetrics.horizontalAdvance(countText(index));
    size.setHeight(qMax(size.height(), MinimumRowHeight));
    return size;
}

static bool isModFile(const std::string &name) {
    for (const auto &extension : {".jar", ".zip", ".jar.disabled", ".zip.disabled"}) {
        if (stringutils::ends_with(name, extension)) {
            return true;
        }
    }
    return false;
}

GameTabWidget::GameTabWidget(QWidget *parent, const std::shared_ptr<core::Instance> &instance) :
    BaseInstanceWidget("edit.tab.game", parent), _instance(instance), _minecraftVersion(instance->getVersion()),
    _loaderUid(instance->getLoaderUid()), _loaderVersion(instance->getLoaderVersion()), _ui(new Ui::GameTabWidget),
    _model(new QStandardItemModel(this)), _tooltipController(new Tooltip::Controller(this, [this] { return isVisible(); })),
    _modsWatcher(new QFileSystemWatcher(this)), _modsReloadTimer(new QTimer(this)) {
    auto *form = new QWidget(this);
    setupForm(_ui, form);
    _layout->addWidget(form);

    _ui->installLoaderButton->setIcon(Icons::getIcon("puzzle-piece"));
    _ui->changeVersionButton->setIcon(Icons::getIcon("tag"));
    _ui->removeButton->setIcon(Icons::getIcon("trash-can", QColorConstants::Svg::indianred));
    _ui->moveUpButton->setIcon(Icons::getIcon("arrow-up"));
    _ui->moveDownButton->setIcon(Icons::getIcon("arrow-down"));
    _ui->addComponentButton->setIcon(Icons::getIcon("plus"));
    _ui->editComponentButton->setIcon(Icons::getIcon("pen-to-square"));
    _ui->addJarModButton->setIcon(Icons::getIcon("file-circle-plus"));
    _ui->replaceJarButton->setIcon(Icons::getIcon("file"));
    _ui->addModButton->setIcon(Icons::getIcon("circle-plus"));
    _ui->openFolderButton->setIcon(Icons::getIcon("folder-open"));

    _ui->treeView->header()->setDefaultAlignment(Qt::AlignLeft);
    _ui->treeView->setModel(_model);
    _ui->treeView->setItemDelegate(new ItemDelegate(_ui->treeView));
    _ui->treeView->setIconSize(QSize(ListIconSize + LauncherStyle::itemViewIconPadding * 2, ListIconSize));

    for (const auto &id : instance->getDisabledLoaderComponents()) {
        _disabledLoaderComponents.insert(id);
    }
    populate();

    connect(_model, SIGNAL(itemChanged(QStandardItem *)), this, SLOT(onItemChanged(QStandardItem *)));
    connect(_ui->treeView->selectionModel(),
        SIGNAL(currentRowChanged(QModelIndex, QModelIndex)),
        this,
        SLOT(onCurrentRowChanged(QModelIndex, QModelIndex)));
    connect(_ui->treeView->selectionModel(), SIGNAL(selectionChanged(QItemSelection, QItemSelection)), this, SLOT(onSelectionChanged()));
    connect(_ui->installLoaderButton, SIGNAL(clicked(bool)), this, SLOT(onInstallLoaderClicked()));
    connect(_ui->changeVersionButton, SIGNAL(clicked(bool)), this, SLOT(onChangeVersionClicked()));
    connect(_ui->removeButton, SIGNAL(clicked(bool)), this, SLOT(onRemoveClicked()));
    connect(_ui->moveUpButton, SIGNAL(clicked(bool)), this, SLOT(onMoveUpClicked()));
    connect(_ui->moveDownButton, SIGNAL(clicked(bool)), this, SLOT(onMoveDownClicked()));
    connect(_ui->addJarModButton, SIGNAL(clicked(bool)), this, SLOT(onAddJarModClicked()));
    connect(_ui->replaceJarButton, SIGNAL(clicked(bool)), this, SLOT(onReplaceJarClicked()));
    connect(_ui->addModButton, SIGNAL(clicked(bool)), this, SLOT(onAddModClicked()));
    connect(_ui->addComponentButton, SIGNAL(clicked(bool)), this, SLOT(onAddComponentClicked()));
    connect(_ui->editComponentButton, SIGNAL(clicked(bool)), this, SLOT(onEditComponentClicked()));
    connect(_ui->openFolderButton, SIGNAL(clicked(bool)), this, SLOT(onOpenFolderClicked()));
    connect(_ui->treeView, SIGNAL(signal_filesDropped(QStringList, QModelIndex)), this, SLOT(onFilesDropped(QStringList, QModelIndex)));
    connect(_ui->treeView, SIGNAL(expanded(QModelIndex)), this, SLOT(onTreeExpanded()));

    // shown right of the row's name, over the version column
    _tooltipController->addRightOfArea(_ui->treeView->viewport(), [this](const QPoint &globalPos, QString *text, QRect *rect) {
        const auto viewport = _ui->treeView->viewport();
        const auto index = _ui->treeView->indexAt(viewport->mapFromGlobal(globalPos));
        const auto item = index.isValid() ? _model->itemFromIndex(index.siblingAtColumn(0)) : nullptr;
        if (item == nullptr || !item->data(TooltipRole).isValid()) {
            return false;
        }

        const auto cell = _ui->treeView->visualRect(item->index());
        const int margin = _ui->treeView->style()->pixelMetric(QStyle::PM_FocusFrameHMargin, nullptr, _ui->treeView) + 1;
        const int textWidth = QFontMetrics(item->font()).horizontalAdvance(item->text()) + margin * 2;
        const QRect name(cell.left(), cell.top(), qMin(cell.width(), textWidth), cell.height());
        *text = item->data(TooltipRole).toString();
        *rect = QRect(viewport->mapToGlobal(name.topLeft()), name.size());
        return true;
    });
    connect(&_loaderComponentsWatcher, SIGNAL(finished()), this, SLOT(onLoaderComponentsFetched()));
    connect(&_metadataWatcher, SIGNAL(finished()), this, SLOT(onMetadataScanned()));

    _modsReloadTimer->setSingleShot(true);
    _modsReloadTimer->setInterval(200);
    connect(_modsWatcher, SIGNAL(directoryChanged(QString)), _modsReloadTimer, SLOT(start()));
    connect(_modsReloadTimer, SIGNAL(timeout()), this, SLOT(populateMods()));
}

GameTabWidget::~GameTabWidget() {
    delete _ui;
}

void GameTabWidget::onSelectionChanged() {
    onCurrentRowChanged(QModelIndex(), QModelIndex());
}

void GameTabWidget::onTreeExpanded() {
    QTimer::singleShot(0, _ui->treeView, SLOT(fitFirstColumn()));
}

std::string GameTabWidget::getModsDirectory() const {
    return _instance->getGameDirectory() + "mods/";
}

std::string GameTabWidget::getCoreModsDirectory() const {
    return _instance->getGameDirectory() + "coremods/";
}

GameTabWidget::Kind GameTabWidget::kindOf(const QStandardItem *item) {
    return item == nullptr ? static_cast<Kind>(0) : static_cast<Kind>(item->data(KindRole).toInt());
}

QStandardItem *GameTabWidget::currentItem() const {
    const auto index = _ui->treeView->currentIndex();
    if (!index.isValid()) {
        return nullptr;
    }
    return _model->itemFromIndex(index.siblingAtColumn(0));
}

void GameTabWidget::populate() {
    _model->clear();
    _jarModsItem = nullptr;
    _coreModsItem = nullptr;
    _modsItem = nullptr;
    _model->setHorizontalHeaderLabels({translate("list.column.name"), translate("list.column.version")});

    auto minecraftRow = makeRow("Minecraft", QString::fromStdString(_minecraftVersion), MINECRAFT);
    _minecraftItem = minecraftRow.at(0);
    _minecraftItem->setIcon(listIcon("cube"));
    _model->appendRow(minecraftRow);
    for (const auto &component : _instance->getCustomComponents()) {
        addCustomComponentRow(component.file, _instance->getCustomComponentsDirectory() + component.file, component.enabled);
    }

    _loaderItem = nullptr;
    updateLoaderRow();
    populateComponents();

    auto jarModsRow = makeGroupRow(translate("list.jar_mods"), translate("list.no_jar_mods"), "layer-group", JAR_MOD_GROUP);
    _jarModsItem = jarModsRow.at(0);
    _model->appendRow(jarModsRow);
    for (const auto &jar : _instance->getJars()) {
        addJarRow(jar);
    }
    updatePlaceholder(_jarModsItem);

    auto coreModsRow = makeGroupRow(translate("list.core_mods"), translate("list.no_core_mods"), "gear", CORE_MOD_GROUP);
    _coreModsItem = coreModsRow.at(0);
    _model->appendRow(coreModsRow);

    auto modsRow = makeGroupRow(translate("list.mods"), translate("list.no_mods"), "box", MOD_GROUP);
    _modsItem = modsRow.at(0);
    _model->appendRow(modsRow);
    populateMods();

    _ui->treeView->expand(_minecraftItem->index());
    _ui->treeView->setExpanded(_jarModsItem->index(), entryCount(_jarModsItem->index()) > 0);
    _ui->treeView->fitFirstColumn();

    // Qt accessibilty warning workaround
    _ui->treeView->selectionModel()->setCurrentIndex(_minecraftItem->index(), QItemSelectionModel::NoUpdate);
    onCurrentRowChanged(QModelIndex(), QModelIndex());
}

QIcon GameTabWidget::listIcon(const QString &name) {
    return Icons::getIcon(name, QApplication::palette().text().color(), ListGlyphSize / static_cast<qreal>(ListIconSize));
}

QList<QStandardItem *> GameTabWidget::makeGroupRow(const QString &name, const QString &placeholder, const QString &icon, const Kind kind) {
    auto row = makeRow(name, QString(), kind);
    row.at(0)->setIcon(listIcon(icon));
    row.at(0)->setData(placeholder, PlaceholderRole);
    return row;
}

void GameTabWidget::updatePlaceholder(QStandardItem *group) {
    const bool hasPlaceholder = group->rowCount() > 0 && kindOf(group->child(0, 0)) == PLACEHOLDER;
    if (hasPlaceholder && group->rowCount() > 1) {
        group->removeRow(0);
    } else if (!hasPlaceholder && group->rowCount() == 0) {
        auto row = makeRow(group->data(PlaceholderRole).toString(), QString(), PLACEHOLDER);
        for (auto *item : row) {
            item->setFlags(Qt::NoItemFlags);
        }
        group->appendRow(row);
    }
}

bool GameTabWidget::usesJarMods() const {
    return _loaderUid.empty()
        || _loaderUid == "risugami"
        || (_loaderUid == "forge" && stringutils::version_less(_minecraftVersion, "1.3"));
}

bool GameTabWidget::detectsJarMods() const {
    return usesJarMods() || (_loaderUid == "forge" && stringutils::version_less(_minecraftVersion, "1.6"));
}

bool GameTabWidget::usesCoreMods() const {
    return _loaderUid == "forge"
        && !stringutils::version_less(_minecraftVersion, "1.4")
        && stringutils::version_less(_minecraftVersion, "1.6");
}

bool GameTabWidget::isCoreModTarget(const QStandardItem *item) const {
    if (kindOf(item) == PLACEHOLDER || kindOf(item) == MOD) {
        item = item->parent();
    }
    return item != nullptr && item == _coreModsItem;
}

void GameTabWidget::updateGroupVisibility() {
    if (_jarModsItem != nullptr) {
        _ui->treeView->setRowHidden(_jarModsItem->row(), QModelIndex(), !usesJarMods() && entryCount(_jarModsItem->index()) == 0);
    }
    if (_coreModsItem != nullptr) {
        _ui->treeView->setRowHidden(_coreModsItem->row(), QModelIndex(), !usesCoreMods() && entryCount(_coreModsItem->index()) == 0);
    }
}

void GameTabWidget::updateLoaderRow() {
    if (_loaderItem != nullptr) {
        _model->removeRow(_loaderItem->row());
        _loaderItem = nullptr;
    }

    _ui->installLoaderButton->setText(translate(_loaderUid.empty() ? "actions.install_loader" : "actions.change_loader"));
    emit signal_loaderChanged(QString::fromStdString(_loaderUid));
    updateGroupVisibility();
    if (_loaderUid.empty()) {
        return;
    }

    const auto version = _loaderVersion.empty() ? translate("list.auto_update")
                                                : QString::fromStdString(core::Loader::getDisplayVersion(_minecraftVersion, _loaderVersion));
    auto row = makeRow(QString::fromStdString(core::Loader::getName(_loaderUid)), version, LOADER);
    _loaderItem = row.at(0);
    const auto loaderIcon = Icons::getLoaderIcon(_loaderUid, 0.7);
    _loaderItem->setIcon(loaderIcon.isNull() ? listIcon("puzzle-piece") : loaderIcon);
    _model->insertRow(1, row);

    const auto uid = _loaderUid;
    const auto minecraftVersion = _minecraftVersion;
    const auto loaderVersion = _loaderVersion;
    _loaderComponentsKey = QString::fromStdString(uid + "|" + minecraftVersion + "|" + loaderVersion);
    _loaderComponentsWatcher.setFuture(QtConcurrent::run([uid, minecraftVersion, loaderVersion] {
        return core::Loader::getComponents(uid, minecraftVersion, loaderVersion);
    }));
}

void GameTabWidget::onLoaderComponentsFetched() {
    if (_loaderItem == nullptr || _loaderComponentsKey != QString::fromStdString(_loaderUid + "|" + _minecraftVersion + "|" + _loaderVersion)) {
        return;
    }

    for (const auto &component : _loaderComponentsWatcher.result()) {
        QString name = QString::fromStdString(component.name);
        if (component.role == core::Loader::LOADER) {
            name = translate("list.loader_core");
        } else if (component.role == core::Loader::MAPPINGS) {
            name = translate("list.mappings");
        }

        auto row = makeRow(name, QString::fromStdString(component.version), LOADER_COMPONENT, component.role == core::Loader::LIBRARY);
        row.at(0)->setData(QString::fromStdString(component.id), ValueRole);
        if (component.role == core::Loader::LIBRARY) {
            row.at(0)->setData(!_disabledLoaderComponents.count(component.id), CheckRole);
        }
        if (!component.installed) {
            for (auto *item : row) {
                QFont font = item->font();
                font.setItalic(true);
                item->setFont(font);
                item->setData(translate("list.not_installed"), TooltipRole);
            }
        }
        _loaderItem->appendRow(row);
    }
}

void GameTabWidget::populateComponents() {
    std::map<std::string, bool> enabled;
    for (int i = _model->rowCount() - 1; i >= 0; i--) {
        const auto item = _model->item(i, 0);
        if (kindOf(item) != COMPONENT) {
            continue;
        }
        enabled[item->data(ValueRole).toString().toStdString()] = isChecked(item);
        _model->removeRow(i);
    }

    _components = core::ComponentList::list(_instance, _minecraftVersion);
    int row = _loaderItem == nullptr ? 1 : 2;
    for (const auto &info : _components) {
        if (!_componentVersions.count(info.id)) {
            _componentVersions[info.id] = _instance->getComponentVersion(info.id);
        }
        if (!enabled.count(info.id)) {
            enabled[info.id] = _instance->isComponentEnabled(info.id);
        }

        const auto &pinned = _componentVersions[info.id];
        const auto version = pinned.empty() ? translate("list.latest").arg(QString::fromStdString(info.latest)) : QString::fromStdString(pinned);
        auto items = makeRow(QString::fromStdString(info.name), version, COMPONENT, true);
        items.at(0)->setData(QString::fromStdString(info.id), ValueRole);
        items.at(0)->setData(enabled[info.id], CheckRole);
        items.at(0)->setIcon(info.id == "legacyfix"
            ? Icons::getResourceIcon(":/icons/legacyfix.svg", QApplication::palette().text().color(), ListGlyphSize / static_cast<qreal>(ListIconSize))
            : listIcon("toolbox"));
        _model->insertRow(row++, items);
    }
}

void GameTabWidget::addJarRow(const core::Instance::Jar &jar, const int row) {
    auto items = makeRow(QString::fromStdString(jar.name), QString::fromStdString(jar.version), JAR_MOD, true);
    QVariant value;
    value.setValue(jar);
    items.at(0)->setData(value, ValueRole);
    items.at(0)->setData(jar.active, CheckRole);
    if (row < 0 || row > _jarModsItem->rowCount()) {
        _jarModsItem->appendRow(items);
    } else {
        _jarModsItem->insertRow(row, items);
    }
    updatePlaceholder(_jarModsItem);
    updateGroupVisibility();
    updateMetadata(_jarModsItem);
    _ui->treeView->expand(_jarModsItem->index());
    QTimer::singleShot(0, _ui->treeView, &CheckTreeView::fitFirstColumn);
}

void GameTabWidget::populateMods() {
    if (_modsWatcher->directories().isEmpty()) {
        core::FileSystem::makePath(getModsDirectory());
        _modsWatcher->addPath(QString::fromStdString(core::FileSystem::getAbsolutePath(getModsDirectory())));
    }

    populateModGroup(_coreModsItem, getCoreModsDirectory());
    populateModGroup(_modsItem, getModsDirectory());
    updateGroupVisibility();
    QTimer::singleShot(0, _ui->treeView, &CheckTreeView::fitFirstColumn);
}

void GameTabWidget::populateModGroup(QStandardItem *group, const std::string &directory) {
    std::map<std::string, bool> checked;
    for (int i = 0; i < group->rowCount(); i++) {
        const auto item = group->child(i, 0);
        if (kindOf(item) == MOD) {
            checked[item->data(ValueRole).toString().toStdString()] = isChecked(item);
        }
    }
    const auto current = currentItem();
    const auto selected = kindOf(current) == MOD ? current->data(ValueRole).toString() : QString();

    std::set<std::string> paths;
    if (core::FileSystem::exists(directory)) {
        const auto absolute = QString::fromStdString(core::FileSystem::getAbsolutePath(directory));
        if (!_modsWatcher->directories().contains(absolute)) {
            _modsWatcher->addPath(absolute);
        }

        for (const auto &file : core::FileSystem::getFiles(directory)) {
            const auto path = file.path.string();
            if (!file.directory && isModFile(file.name) && std::find(_toRemove.begin(), _toRemove.end(), path) == _toRemove.end()) {
                paths.insert(path);
            }
        }
    }
    for (const auto &entry : _toCopy) {
        if (stringutils::starts_with(entry.first, directory)) {
            paths.insert(entry.first);
        }
    }

    group->removeRows(0, group->rowCount());
    for (const auto &path : paths) {
        const auto it = checked.find(path);
        addModRow(group, path, it != checked.end() ? it->second : !stringutils::ends_with(path, ".disabled"));
        if (QString::fromStdString(path) == selected) {
            _ui->treeView->setCurrentIndex(group->child(group->rowCount() - 1, 0)->index());
        }
    }
    updatePlaceholder(group);
    updateMetadata(group);
    if (!paths.empty()) {
        _ui->treeView->expand(group->index());
    }
}

void GameTabWidget::addModRow(QStandardItem *group, const std::string &path, const bool checked) {
    const fs::path fsPath = path;
    auto name = fsPath.filename().u8string();
    const bool disabled = stringutils::ends_with(name, ".disabled");
    if (disabled) {
        name = name.substr(0, name.size() - std::string(".disabled").size());
    }

    auto items = makeRow(QString::fromStdString(name), QString(), MOD, true);
    items.at(0)->setData(QString::fromStdString(path), ValueRole);
    items.at(0)->setData(checked, CheckRole);
    group->appendRow(items);
}

void GameTabWidget::updateMetadata(QStandardItem *group) {
    for (int i = 0; i < group->rowCount(); i++) {
        auto *nameItem = group->child(i, 0);
        const auto kind = kindOf(nameItem);
        std::string path;
        core::Instance::Jar jar{};
        if (kind == MOD) {
            path = nameItem->data(ValueRole).toString().toStdString();
        } else if (kind == JAR_MOD) {
            jar = nameItem->data(ValueRole).value<core::Instance::Jar>();
            if (jar.type != core::Instance::MOD) {
                continue;
            }

            path = jar.getPath(_instance->getDirectory());
        } else {
            continue;
        }

        const auto source = _toCopy.count(path) ? _toCopy.at(path) : path;
        core::ModMetadata metadata;
        if (!core::ModMetadata::getCached(source, metadata)) {
            if (core::FileSystem::exists(source)) {
                _metadataQueue.insert(source);
            }

            continue;
        }

        if (!metadata.name.empty()) {
            nameItem->setData(nameItem->text(), TooltipRole);
            nameItem->setText(QString::fromStdString(metadata.name));
        }

        auto *versionItem = group->child(i, 1);
        if (!metadata.version.empty() && (kind == MOD || jar.version.empty())) {
            versionItem->setText(QString::fromStdString(metadata.version));
        }
    }

    if (!_metadataQueue.empty() && !_metadataWatcher.isRunning()) {
        const auto paths = _metadataQueue;
        _metadataQueue.clear();
        _metadataWatcher.setFuture(QtConcurrent::run([paths] {
            for (const auto &path : paths) {
                core::ModMetadata::get(path);
            }
            core::ModMetadata::save();
        }));
    }

    QTimer::singleShot(0, _ui->treeView, &CheckTreeView::fitFirstColumn);
}

void GameTabWidget::onMetadataScanned() {
    updateMetadata(_jarModsItem);
    updateMetadata(_coreModsItem);
    updateMetadata(_modsItem);
}

QList<QStandardItem *> GameTabWidget::selectedItems() const {
    QList<QStandardItem *> items;
    for (const auto &index : _ui->treeView->selectionModel()->selectedRows()) {
        items << _model->itemFromIndex(index);
    }
    return items;
}

void GameTabWidget::onCurrentRowChanged(const QModelIndex &, const QModelIndex &) {
    const auto kind = kindOf(currentItem());
    const auto selected = selectedItems();
    const bool single = selected.size() <= 1;
    bool removable = false;
    for (const auto *item : selected) {
        const auto itemKind = kindOf(item);
        removable |= itemKind == LOADER || itemKind == JAR_MOD || itemKind == MOD || itemKind == CUSTOM_COMPONENT;
    }

    _ui->changeVersionButton->setEnabled(
        single && (kind == LOADER || kind == LOADER_COMPONENT || kind == COMPONENT || (kind == MINECRAFT && core::Betacraft::online)));
    _ui->removeButton->setEnabled(removable);
    _ui->moveUpButton->setEnabled(single && (kind == JAR_MOD || kind == CUSTOM_COMPONENT));
    _ui->moveDownButton->setEnabled(single && (kind == JAR_MOD || kind == CUSTOM_COMPONENT));
    const auto item = currentItem();
    _ui->editComponentButton->setEnabled(
        kind == CUSTOM_COMPONENT &&
        !_toCopy.count(_instance->getCustomComponentsDirectory() + item->data(ValueRole).toString().toStdString())
    );
}

void GameTabWidget::onItemChanged(QStandardItem *item) {
    if (kindOf(item) == LOADER_COMPONENT && item->column() == 0 && item->data(CheckRole).isValid()) {
        const auto id = item->data(ValueRole).toString().toStdString();
        if (isChecked(item)) {
            _disabledLoaderComponents.erase(id);
        } else {
            _disabledLoaderComponents.insert(id);
        }
    }
    if (kindOf(item) == COMPONENT && item->column() == 0) {
        emit signal_componentToggled(item->data(ValueRole).toString(), isChecked(item));
    }
}

void GameTabWidget::setComponentEnabled(const QString &id, const bool enabled) {
    for (int i = 0; i < _model->rowCount(); i++) {
        const auto item = _model->item(i, 0);
        if (kindOf(item) != COMPONENT || item->data(ValueRole).toString() != id) {
            continue;
        }
        if (isChecked(item) != enabled) {
            item->setData(enabled, CheckRole);
        }
    }
}

void GameTabWidget::changeMinecraftVersion() {
    QDialog dialog(this);
    dialog.setWindowTitle(translate("version_dialog.title").arg("Minecraft"));
    dialog.resize(600, 500);

    auto *versions = new VersionSelectionWidget(&dialog);
    versions->setSelectedVersionId(_minecraftVersion);
    versions->populateVersionList();

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    auto *layout = new QVBoxLayout(&dialog);
    layout->addWidget(versions);
    layout->addWidget(buttons);

    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(versions->_versionTreeView, &QTreeView::doubleClicked, &dialog, &QDialog::accept);

    if (dialog.exec() != QDialog::Accepted || versions->currentVersionId().isEmpty()) {
        return;
    }

    const auto version = versions->currentVersionId();
    if (version.toStdString() == _minecraftVersion) {
        return;
    }

    _minecraftVersion = version.toStdString();
    _model->item(_minecraftItem->row(), 1)->setText(version);
    updateLoaderRow();
    populateComponents();
    emit signal_minecraftVersionChanged(version);
}

void GameTabWidget::onInstallLoaderClicked() {
    LoaderDialog dialog(this, _minecraftVersion, _loaderUid, _loaderVersion);
    if (dialog.exec() != QDialog::Accepted || dialog.getUid().empty()) {
        return;
    }

    if (dialog.getUid() != _loaderUid) {
        _disabledLoaderComponents.clear();
    }
    _loaderUid = dialog.getUid();
    _loaderVersion = dialog.getVersion();
    updateLoaderRow();
    populateComponents();
}

void GameTabWidget::onChangeVersionClicked() {
    const auto item = currentItem();
    if (kindOf(item) == MINECRAFT) {
        changeMinecraftVersion();
        return;
    }
    if (kindOf(item) == LOADER || kindOf(item) == LOADER_COMPONENT) {
        onInstallLoaderClicked();
        return;
    }
    if (kindOf(item) != COMPONENT) {
        return;
    }

    const auto id = item->data(ValueRole).toString().toStdString();
    const auto info = std::find_if(_components.begin(), _components.end(), [&id](const core::ComponentList::Info &c) { return c.id == id; });
    if (info == _components.end()) {
        return;
    }

    QStringList options{translate("list.latest").arg(QString::fromStdString(info->latest))};
    int current = 0;
    for (const auto &version : info->versions) {
        options << QString::fromStdString(version);
        if (version == _componentVersions[id]) {
            current = options.size() - 1;
        }
    }

    bool ok = false;
    const auto choice = QInputDialog::getItem(this, translate("version_dialog.title").arg(QString::fromStdString(info->name)),
        translate("version_dialog.label"), options, current, false, &ok);
    if (!ok) {
        return;
    }

    const auto index = options.indexOf(choice);
    _componentVersions[id] = index <= 0 ? "" : choice.toStdString();
    _model->item(item->row(), 1)->setText(index <= 0 ? options.first() : choice);
}

void GameTabWidget::onRemoveClicked() {
    QStandardItem *loader = nullptr;
    QList<QStandardItem *> items;
    for (auto *item : selectedItems()) {
        const auto kind = kindOf(item);
        if (kind == LOADER) {
            loader = item;
        } else if (kind == JAR_MOD || kind == MOD || kind == CUSTOM_COMPONENT) {
            items << item;
        }
    }
    for (auto *item : items) {
        removeItem(item);
    }
    if (loader != nullptr) {
        removeItem(loader);
    }
}

void GameTabWidget::removeItem(QStandardItem *item) {
    const auto kind = kindOf(item);
    if (kind == LOADER) {
        _loaderUid.clear();
        _loaderVersion.clear();
        _disabledLoaderComponents.clear();
        updateLoaderRow();
        populateComponents();
        return;
    }
    if (kind != JAR_MOD && kind != MOD && kind != CUSTOM_COMPONENT) {
        return;
    }

    std::string path;
    if (kind == MOD) {
        path = item->data(ValueRole).toString().toStdString();
    } else if (kind == CUSTOM_COMPONENT) {
        path = _instance->getCustomComponentsDirectory() + item->data(ValueRole).toString().toStdString();
    } else {
        path = item->data(ValueRole).value<core::Instance::Jar>().getPath(_instance->getDirectory());
    }
    if (_toCopy.count(path)) {
        _toCopy.erase(path);
    } else {
        _toRemove.push_back(path);
    }
    auto *group = item->parent();
    group->removeRow(item->row());
    updatePlaceholder(group);
    updateGroupVisibility();
}

void GameTabWidget::moveSelected(const int offset) {
    const auto item = currentItem();
    if (kindOf(item) != JAR_MOD && kindOf(item) != CUSTOM_COMPONENT) {
        return;
    }

    const auto parent = item->parent();
    const auto row = item->row();
    const auto target = row + offset;
    if (target < 0 || target >= parent->rowCount()) {
        return;
    }

    const auto items = parent->takeRow(row);
    parent->insertRow(target, items);
    _ui->treeView->setCurrentIndex(items.at(0)->index());
}

void GameTabWidget::onMoveUpClicked() {
    moveSelected(-1);
}

void GameTabWidget::onMoveDownClicked() {
    moveSelected(1);
}

std::string GameTabWidget::queueCopy(const QString &source, const std::string &directory, const std::string &extension) {
    const fs::path fsPath = source.toStdString();
    auto uid = fsPath.stem().string();
    const auto taken = [&](const std::string &candidate) {
        const auto dest = directory + candidate + extension;
        return _toCopy.count(dest) || core::FileSystem::exists(dest);
    };
    if (uid.empty() || taken(uid)) {
        uid = core::FileSystem::getRandomUuid();
    }

    _toCopy[directory + uid + extension] = source.toStdString();
    return uid;
}

void GameTabWidget::onAddJarModClicked() {
    const bool insertAfterSelection = QGuiApplication::queryKeyboardModifiers().testFlag(Qt::ShiftModifier);
    const auto paths = QFileDialog::getOpenFileNames(this, translate("actions.add_to_jar_dialog_title"), "", "Archives (*.jar *.zip)");
    const auto current = currentItem();
    addJarMods(paths, insertAfterSelection && kindOf(current) == JAR_MOD ? current->row() + 1 : -1);
}

void GameTabWidget::addJarMods(const QStringList &paths, int row) {
    for (const auto &path : paths) {
        core::Instance::Jar jar{};
        jar.uid = queueCopy(path, _instance->getDirectory() + "jarmods/", ".jar");
        jar.name = fs::path(path.toStdString()).stem().u8string();
        jar.type = core::Instance::MOD;
        jar.active = true;
        addJarRow(jar, row);
        if (row >= 0) {
            row++;
        }
    }
}

void GameTabWidget::onReplaceJarClicked() {
    const auto path = QFileDialog::getOpenFileName(this, translate("actions.replace_jar_dialog_title"), "", "Archives (*.jar *.zip)");
    if (path.isEmpty()) {
        return;
    }

    for (int i = 0; i < _jarModsItem->rowCount(); i++) {
        const auto jar = _jarModsItem->child(i, 0)->data(ValueRole).value<core::Instance::Jar>();
        if (kindOf(_jarModsItem->child(i, 0)) == JAR_MOD && jar.type == core::Instance::CUSTOM) {
            _ui->treeView->setCurrentIndex(_jarModsItem->child(i, 0)->index());
            onRemoveClicked();
            break;
        }
    }

    core::Instance::Jar jar{};
    jar.uid = queueCopy(path, _instance->getDirectory() + "libraries/", ".jar");
    jar.name = fs::path(path.toStdString()).stem().u8string() + " (custom jar)";
    jar.type = core::Instance::CUSTOM;
    jar.active = true;
    addJarRow(jar);
}

void GameTabWidget::onAddModClicked() {
    const auto paths = QFileDialog::getOpenFileNames(this, translate("actions.add_mod_dialog_title"), "", "Mods (*.jar *.zip)");
    if (isCoreModTarget(currentItem())) {
        addModFiles(paths, getCoreModsDirectory());
        return;
    }

    addMods(paths);
}

void GameTabWidget::onFilesDropped(const QStringList &paths, const QModelIndex &index) {
    auto *target = index.isValid() ? _model->itemFromIndex(index.siblingAtColumn(0)) : currentItem();
    if (kindOf(target) == PLACEHOLDER) {
        target = target->parent();
    }
    if (isCoreModTarget(target)) {
        addModFiles(paths, getCoreModsDirectory());
        addCustomComponents(paths);
        return;
    }

    const auto kind = kindOf(target);
    if (kind != JAR_MOD && kind != JAR_MOD_GROUP) {
        addMods(paths);
        addCustomComponents(paths);
        return;
    }

    QStringList archives;
    QStringList others;
    for (const auto &path : paths) {
        (path.endsWith(".jar", Qt::CaseInsensitive) || path.endsWith(".zip", Qt::CaseInsensitive) ? archives : others) << path;
    }
    addJarMods(archives, kind == JAR_MOD ? target->row() + 1 : -1);
    addMods(others);
    addCustomComponents(others);
}

void GameTabWidget::onAddComponentClicked() {
    addCustomComponents(QFileDialog::getOpenFileNames(this, translate("actions.add_component_dialog_title"), "", "JSON (*.json)"));
}

void GameTabWidget::addCustomComponents(const QStringList &paths) {
    for (const auto &path : paths) {
        if (!path.endsWith(".json", Qt::CaseInsensitive)) {
            continue;
        }

        nlohmann::json component;
        if (!core::CustomComponent::read(path.toStdString(), component)) {
            MessageDialog::warning(this, translate("component_invalid.title"), translate("component_invalid.text").arg(path));
            continue;
        }

        const auto file = queueCopy(path, _instance->getCustomComponentsDirectory(), ".json") + ".json";
        addCustomComponentRow(file, path.toStdString(), true);
    }
    _ui->treeView->expand(_minecraftItem->index());
}

void GameTabWidget::addCustomComponentRow(const std::string &file, const std::string &path, const bool enabled) {
    nlohmann::json component;
    core::CustomComponent::read(path, component);

    auto row = makeRow(
        QString::fromStdString(core::CustomComponent::getName(component, file)),
        QString::fromStdString(core::CustomComponent::getVersion(component)),
        CUSTOM_COMPONENT, true
    );
    row.at(0)->setData(QString::fromStdString(file), ValueRole);
    row.at(0)->setData(enabled, CheckRole);
    row.at(0)->setIcon(listIcon("file-lines"));
    _minecraftItem->appendRow(row);
}

void GameTabWidget::onEditComponentClicked() {
    const auto item = currentItem();
    if (kindOf(item) != CUSTOM_COMPONENT) {
        return;
    }
    const auto path = _instance->getCustomComponentsDirectory() + item->data(ValueRole).toString().toStdString();
    QDesktopServices::openUrl(QUrl::fromLocalFile(QString::fromStdString(core::FileSystem::getAbsolutePath(path))));
}

const std::set<std::string> &GameTabWidget::getBaseJarClasses() {
    nlohmann::json version;
    if (_minecraftVersion == _instance->getVersion()) {
        version = _instance->getVersionJson();
    } else {
        jsonutils::readFile("versions/" + _minecraftVersion + ".json", version);
    }
    if (!version.is_object()) {
        version = nlohmann::json::object();
    }
    version["id"] = _minecraftVersion;

    const auto baseJar = core::Game::getBaseJar(_instance, version);
    if (baseJar == _baseJarClassesPath) {
        return _baseJarClasses;
    }

    _baseJarClassesPath = baseJar;
    _baseJarClasses.clear();
    std::vector<std::string> entries;
    if (core::FileSystem::exists(baseJar) && core::FileSystem::listArchiveEntries(baseJar, entries)) {
        for (const auto &entry : entries) {
            if (stringutils::ends_with(entry, ".class")) {
                _baseJarClasses.insert(entry);
            }
        }
    }
    return _baseJarClasses;
}

QStringList GameTabWidget::filterJarMods(const QStringList &paths) {
    if (!detectsJarMods()) {
        return paths;
    }

    QStringList jarMods;
    for (const auto &path : paths) {
        if (!path.endsWith(".jar", Qt::CaseInsensitive) && !path.endsWith(".zip", Qt::CaseInsensitive)) {
            continue;
        }
        const auto &classes = getBaseJarClasses();
        if (classes.empty()) {
            break;
        }

        if (_loaderUid == "forge" && core::ModMetadata::isForgeMod(path.toStdString())) {
            continue;
        }

        std::vector<std::string> entries;
        if (!core::FileSystem::listArchiveEntries(path.toStdString(), entries)) {
            continue;
        }
        for (const auto &entry : entries) {
            if (classes.count(entry)) {
                jarMods << path;
                break;
            }
        }
    }
    if (jarMods.isEmpty()) {
        return paths;
    }

    if (!confirmDetected("jar_mod_detected", jarMods)) {
        return paths;
    }

    addJarMods(jarMods, -1);
    QStringList remaining;
    for (const auto &path : paths) {
        if (!jarMods.contains(path)) {
            remaining << path;
        }
    }
    return remaining;
}

QStringList GameTabWidget::filterCoreMods(const QStringList &paths) {
    if (!usesCoreMods()) {
        return paths;
    }

    QStringList coreMods;
    QStringList remaining;
    for (const auto &path : paths) {
        const bool archive = path.endsWith(".jar", Qt::CaseInsensitive) || path.endsWith(".zip", Qt::CaseInsensitive);
        (archive && core::ModMetadata::isCoreMod(path.toStdString()) ? coreMods : remaining) << path;
    }
    if (coreMods.isEmpty() || !confirmDetected("core_mod_detected", coreMods)) {
        return paths;
    }

    addModFiles(coreMods, getCoreModsDirectory());
    return remaining;
}

bool GameTabWidget::confirmDetected(const std::string &key, const QStringList &paths) {
    QStringList names;
    for (const auto &path : paths) {
        names << QFileInfo(path).fileName();
    }
    return MessageDialog::question(this, translate(key + ".title"), translate(key + ".text").arg(names.join("\n")));
}

void GameTabWidget::addMods(const QStringList &candidates) {
    addModFiles(filterCoreMods(filterJarMods(candidates)), getModsDirectory());
}

void GameTabWidget::addModFiles(const QStringList &paths, const std::string &directory) {
    bool added = false;
    for (const auto &path : paths) {
        const auto name = fs::path(path.toStdString()).filename().u8string();
        const auto dest = directory + name;
        if (!isModFile(name) || _toCopy.count(dest) || core::FileSystem::exists(dest)) {
            continue;
        }
        _toCopy[dest] = path.toStdString();
        added = true;
    }
    if (added) {
        populateMods();
    }
}

void GameTabWidget::onOpenFolderClicked() {
    const auto modsDirectory = isCoreModTarget(currentItem()) ? getCoreModsDirectory() : getModsDirectory();
    core::FileSystem::makePath(modsDirectory);
    QDesktopServices::openUrl(QUrl::fromLocalFile(QString::fromStdString(core::FileSystem::getAbsolutePath(modsDirectory))));
}

void GameTabWidget::validateLoader() {
    if (_loaderUid.empty() || _minecraftVersion == _instance->getVersion()) {
        return;
    }

    const auto versions = core::Loader::getVersions(_loaderUid, _minecraftVersion);
    if (versions.empty()) {
        MessageDialog::warning(this,
            translate("loader_removed.title"),
            translate("loader_removed.text")
                .arg(
                    QString::fromStdString(core::Loader::getName(_loaderUid)),
                    QString::fromStdString(_minecraftVersion)
                )
        );
        _loaderUid.clear();
        _loaderVersion.clear();
        return;
    }

    if (!_loaderVersion.empty() && std::find(versions.begin(), versions.end(), _loaderVersion) == versions.end()) {
        _loaderVersion = core::Loader::getRecommended(_loaderUid, _minecraftVersion);
    }
}

void GameTabWidget::writeTo(core::Instance &target) const {
    target.setVersion(_minecraftVersion);
    if (_loaderUid.empty()) {
        target.removeLoader();
    } else {
        target.setLoader(_loaderUid, _loaderVersion);
        target.setDisabledLoaderComponents({_disabledLoaderComponents.begin(), _disabledLoaderComponents.end()});
    }

    for (int i = 0; i < _model->rowCount(); i++) {
        const auto item = _model->item(i, 0);
        if (kindOf(item) != COMPONENT) {
            continue;
        }
        const auto id = item->data(ValueRole).toString().toStdString();
        target.setComponentEnabled(id, isChecked(item));
        const auto version = _componentVersions.find(id);
        target.setComponentVersion(id, version == _componentVersions.end() ? std::string() : version->second);
    }

    std::vector<core::Instance::Jar> jars;
    for (int i = 0; i < _jarModsItem->rowCount(); i++) {
        const auto item = _jarModsItem->child(i, 0);
        if (kindOf(item) != JAR_MOD) {
            continue;
        }
        auto jar = item->data(ValueRole).value<core::Instance::Jar>();
        jar.active = isChecked(item);
        jars.push_back(jar);
    }
    target.setJars(jars);

    std::vector<core::Instance::CustomComponent> customComponents;
    for (int i = 0; i < _minecraftItem->rowCount(); i++) {
        const auto item = _minecraftItem->child(i, 0);
        customComponents.push_back({item->data(ValueRole).toString().toStdString(), isChecked(item)});
    }
    target.setCustomComponents(customComponents);
}

bool GameTabWidget::hasPendingChanges() const {
    if (!_toCopy.empty() || !_toRemove.empty()) {
        return true;
    }

    for (const auto *group : {_coreModsItem, _modsItem}) {
        for (int i = 0; i < group->rowCount(); i++) {
            const auto item = group->child(i, 0);
            if (kindOf(item) != MOD) {
                continue;
            }

            const auto path = item->data(ValueRole).toString().toStdString();
            if (isChecked(item) == stringutils::ends_with(path, ".disabled")) {
                return true;
            }
        }
    }

    return false;
}

void GameTabWidget::applyChanges() {
    validateLoader();
    writeTo(*_instance);

    for (const auto &path : _toRemove) {
        std::error_code error;
        fs::remove(path, error);
    }
    for (const auto &[dest, source] : _toCopy) {
        core::FileSystem::makePath(dest, true);
        core::FileSystem::copy(source, dest);
    }

    for (const auto *group : {_coreModsItem, _modsItem}) {
        for (int i = 0; i < group->rowCount(); i++) {
            const auto item = group->child(i, 0);
            if (kindOf(item) != MOD) {
                continue;
            }
            const auto path = item->data(ValueRole).toString().toStdString();
            const bool disabled = stringutils::ends_with(path, ".disabled");
            const bool enabled = isChecked(item);
            if (enabled != disabled) {
                continue;
            }

            const auto target = enabled ? path.substr(0, path.size() - std::string(".disabled").size()) : path + ".disabled";
            std::error_code error;
            fs::rename(path, target, error);
        }
    }

    _toRemove.clear();
    _toCopy.clear();
    populateMods();
}
