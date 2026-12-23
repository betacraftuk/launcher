#include "InstancesViewWidget.hpp"

#include <QDateTime>
#include <QDesktopServices>
#include <QFileDialog>
#include <QFutureWatcher>
#include <QProgressDialog>
#include <QtConcurrent>
#include <QDialogButtonBox> // for qt 6.4 compat
#include <QFile>
#include <QFileInfo>
#include <QHeaderView>
#include <QInputDialog>
#include <QLineEdit>
#include <QMenu>
#include <QMimeData>
#include <QPainter>
#include <QScrollBar>
#include <QStackedWidget>
#include <QStyle>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QWidget>
#include <qevent.h>

#include "../../i18n/UiTranslator.hpp"
#include "../../i18n/i18n.hpp"
#include "../../MainWindow.hpp"
#include "../../theme/LauncherStyle.hpp"
#include "../../theme/icons/Icons.hpp"
#include "../AboutWidget.hpp"
#include "../BottomWidget.hpp"
#include "../MessageDialog.hpp"
#include "CreateInstanceWidget.hpp"
#include "edit/EditInstanceWidget.hpp"
#include "importer/InstanceImport.hpp"
#include "instance/InstanceList.hpp"
#include "ui_InstancesViewWidget.h"
#include "version/Version.hpp"
#include "version/VersionList.hpp"

QDataStream &operator<<(QDataStream &out, const core::Instance &inst) {
    out << QString::fromStdString(inst.getPath()) << QString::fromStdString(inst.getGroup());
    return out;
}

QDataStream &operator>>(QDataStream &in, core::Instance &inst) {
    QString path, group;
    in >> path >> group;
    if (!path.isEmpty()) {
        inst = core::Instance(path.toStdString(), group.toStdString());
    }
    return in;
}

QDataStream &operator<<(QDataStream &out, const core::InstanceGroup &grp) {
    QStringList paths;
    for (const auto &p : grp.getInstancePaths()) {
        paths << QString::fromStdString(p);
    }
    out << QString::fromStdString(grp.getUid()) << QString::fromStdString(grp.getName()) << paths << grp.isExpanded();
    return out;
}

QDataStream &operator>>(QDataStream &in, core::InstanceGroup &grp) {
    QString uid, name;
    QStringList paths;
    bool expanded = true;
    in >> uid >> name >> paths >> expanded;
    std::vector<std::string> instancePaths;
    for (const auto &p : paths) {
        instancePaths.push_back(p.toStdString());
    }
    grp = core::InstanceGroup(uid.toStdString(), name.toStdString(), instancePaths);
    grp.setExpanded(expanded);
    return in;
}

QStringList InstanceListWidget::localFiles(const QDropEvent *event) {
    QStringList paths;
    if (event->source() != nullptr) {
        return paths;
    }

    for (const auto &url : event->mimeData()->urls()) {
        if (url.isLocalFile() && QFileInfo(url.toLocalFile()).isFile()) {
            paths << url.toLocalFile();
        }
    }
    return paths;
}

void InstanceListWidget::dragEnterEvent(QDragEnterEvent *event) {
    if (localFiles(event).isEmpty()) {
        QTreeWidget::dragEnterEvent(event);
        return;
    }

    event->acceptProposedAction();
}

void InstanceListWidget::dragMoveEvent(QDragMoveEvent *event) {
    if (localFiles(event).isEmpty()) {
        QTreeWidget::dragMoveEvent(event);
        return;
    }

    event->acceptProposedAction();
}

void InstanceListWidget::dropEvent(QDropEvent *event) {
    const auto paths = localFiles(event);
    if (paths.isEmpty()) {
        // instance move + scroll workaround
        const bool autoScroll = hasAutoScroll();
        setAutoScroll(false);
        QTreeWidget::dropEvent(event);
        setAutoScroll(autoScroll);
        emit signal_itemsMoved();
        return;
    }

    event->acceptProposedAction();
    emit signal_filesDropped(paths);
}

InstancesViewWidget::InstancesViewWidget(QWidget *parent) :
    TabWidget(parent), _tooltipController(new Tooltip::Controller(this, [this] { return activated(); })) {
    auto *ui = new Ui::InstancesViewWidget;
    UiTranslator::setup(ui, this, "instance.view.");
    _ui = ui;

    _ui->joinCancelButton->setIcon(Icons::getIcon("xmark", Qt::white, 0.75));

    connect(_ui->instancesListView, SIGNAL(clicked(QModelIndex)), this, SLOT(onListClicked()));
    connect(_ui->instancesListView, SIGNAL(itemExpanded(QTreeWidgetItem *)), this, SLOT(onItemExpanded(QTreeWidgetItem *)));
    connect(_ui->instancesListView, SIGNAL(itemCollapsed(QTreeWidgetItem *)), this, SLOT(onItemCollapsed(QTreeWidgetItem *)));

    _buttonContainer = new FlatButtonGroup(this);
    _addButton = new FlatButton("plus", _buttonContainer);
    _addGroupButton = new FlatButton("folder-plus", _buttonContainer);
    _importButton = new FlatButton("file-circle-plus", _buttonContainer);
    _openFolderButton = new FlatButton("folder-open", _buttonContainer);
    _editButton = new FlatButton("pen-to-square", _buttonContainer);
    _removeButton = new FlatButton("trash-can", _buttonContainer);

    _buttonContainer->addButton(_addButton);
    _buttonContainer->addButton(_addGroupButton);
    _buttonContainer->addButton(_importButton);
    _buttonContainer->addSeparator();
    _buttonContainer->addButton(_openFolderButton);
    _buttonContainer->addButton(_editButton);
    _buttonContainer->addButton(_removeButton);

    _ui->instancesListView->setItemDelegate(new InstanceItemDelegate(_buttonContainer, _ui->instancesListView));

    _launchAnimationTimer = new QTimer(this);
    _launchAnimationTimer->setInterval(33);
    connect(_launchAnimationTimer, SIGNAL(timeout()), _ui->instancesListView->viewport(), SLOT(update()));

    _tooltipController->addLeftOfButton(_addButton, translate("tooltip.add"));
    _tooltipController->addLeftOfButton(_addGroupButton, translate("tooltip.add_group"));
    _tooltipController->addLeftOfButton(_importButton, translate("tooltip.import"));
    _tooltipController->addLeftOfButton(_openFolderButton, translate("tooltip.open_folder"));
    _tooltipController->addLeftOfButton(_editButton, translate("tooltip.edit"));
    _tooltipController->addLeftOfButton(_removeButton, translate("tooltip.remove"));

    connect(_ui->joinCancelButton, SIGNAL(clicked(bool)), this, SLOT(onJoinCancelClicked()));
    connect(_addButton, SIGNAL(clicked(bool)), this, SLOT(onAddButtonClicked()));
    connect(_addGroupButton, SIGNAL(clicked(bool)), this, SLOT(showAddGroupDialog()));
    connect(_importButton, SIGNAL(clicked(bool)), this, SLOT(showImportDialog()));
    connect(_ui->instancesListView, SIGNAL(signal_filesDropped(QStringList)), this, SLOT(importInstances(QStringList)), Qt::QueuedConnection);
    connect(_ui->instancesListView, SIGNAL(signal_itemsMoved()), this, SLOT(flushInstancesToDisk()), Qt::QueuedConnection);
    connect(_openFolderButton, SIGNAL(clicked(bool)), this, SLOT(onOpenFolderButtonClicked()));
    connect(_editButton, SIGNAL(clicked(bool)), this, SLOT(onEditButtonClicked()));
    connect(_removeButton, SIGNAL(clicked(bool)), this, SLOT(onRemoveButtonClicked()));

    connect(_ui->instancesListView, SIGNAL(itemSelectionChanged()), this, SLOT(onInstanceClicked()));
    connect(_ui->instancesListView, SIGNAL(itemClicked(QTreeWidgetItem *, int)), this, SLOT(onInstanceClicked()));
    connect(_ui->instancesListView, SIGNAL(itemClicked(QTreeWidgetItem *, int)), this, SLOT(onItemClickedClearCrashed(QTreeWidgetItem *)));

    connect(_ui->instancesListView->verticalScrollBar(), SIGNAL(rangeChanged(int, int)), this, SLOT(onScrollRangeChanged()));

    _buttonContainer->raise();
}

InstancesViewWidget::~InstancesViewWidget() {
    delete _ui;
}

void InstancesViewWidget::onListClicked() {
    QTreeWidgetItem *item = _ui->instancesListView->itemFromIndex(_ui->instancesListView->currentIndex());
    if (item->whatsThis(0) != "group") {
        return;
    }

    item->setExpanded(!item->isExpanded());
    flushInstancesToDisk();
}

void InstancesViewWidget::onItemExpanded(QTreeWidgetItem *item) {
    if (item->whatsThis(0) == "group") {
        item->setIcon(0, groupIcon(true));
    }
}

void InstancesViewWidget::onItemCollapsed(QTreeWidgetItem *item) {
    if (item->whatsThis(0) == "group") {
        item->setIcon(0, groupIcon(false));
    }
}

void InstancesViewWidget::onJoinCancelClicked() {
    if (_joinMode) {
        exitJoinMode();
        emit signal_joinModeCanceled();
    } else if (_pickMode) {
        exitPickMode();
        emit signal_pickModeCanceled();
    }
}

void InstancesViewWidget::onAddButtonClicked() {
    const auto createWidget = new CreateInstanceWidget();
    createWidget->_instanceNameTextbox->setText("");

    if (_joinMode && !_joinRequiredVersion.isEmpty()) {
        createWidget->_versionWidget->setSelectedVersionId(_joinRequiredVersion.toStdString());
        if (!_joinRequiredPVN.isEmpty()) {
            createWidget->_versionWidget->filterByPVN(_joinRequiredPVN.toStdString());
        }
    } else if (_pickMode && !_pickRequiredVersion.isEmpty()) {
        createWidget->_versionWidget->setSelectedVersionId(_pickRequiredVersion.toStdString());
        if (!_pickRequiredPVN.isEmpty()) {
            createWidget->_versionWidget->filterByPVN(_pickRequiredPVN.toStdString());
        }
    }

    createWidget->_versionWidget->populateVersionList();
    createWidget->show();

    connect(createWidget, SIGNAL(signal_instanceAdded()), this, SLOT(onInstanceAdded()));
}

void InstancesViewWidget::onOpenFolderButtonClicked() {
    const auto *item = _ui->instancesListView->currentItem();
    if (item == nullptr) {
        return;
    }

    if (item->whatsThis(0) == "group") {
        return;
    }
    openInstanceFolder(item);
}

void InstancesViewWidget::onEditButtonClicked() {
    auto *item = _ui->instancesListView->currentItem();
    if (item == nullptr) {
        return;
    }

    const auto whatsThis = item->whatsThis(0);
    if (whatsThis == "group") {
        showRenameGroupDialog(item);
    } else if (whatsThis == "instance") {
        const auto instanceData = item->data(0, Qt::UserRole).value<core::Instance>();
        openEditMenu(instanceData);
    }
}

void InstancesViewWidget::onRemoveButtonClicked() {
    auto *item = _ui->instancesListView->currentItem();
    if (item == nullptr) {
        return;
    }

    const auto whatsThis = item->whatsThis(0);
    if (whatsThis == "group") {
        showRemoveGroupDialog(item);
    } else if (whatsThis == "instance") {
        showRemoveInstanceDialog(item);
    }
}

void InstancesViewWidget::onItemClickedClearCrashed(QTreeWidgetItem *item) {
    const auto bottomWidget = MainWindow::getBottomWidget();
    if (bottomWidget != nullptr && item->whatsThis(0) != "group") {
        bottomWidget->clearCrashed(item->data(0, Qt::UserRole).value<core::Instance>().getPath());
    }
}

void InstancesViewWidget::onScrollRangeChanged() {
    QTimer::singleShot(0, this, SLOT(updateButtonContainerPosition()));
}

void InstancesViewWidget::onInstanceClicked() {
    const auto selectedItems = _ui->instancesListView->selectedItems();
    if (selectedItems.isEmpty()) {
        _openFolderButton->setEnabled(false);
        _removeButton->setEnabled(false);
        _editButton->setEnabled(false);
        return;
    }

    const auto itemWidget = selectedItems.at(0);

    if (itemWidget->whatsThis(0) == "group") {
        _openFolderButton->setEnabled(false);
        _removeButton->setEnabled(true);
        _editButton->setEnabled(true);

        _selectedInstance.clear();
        core::InstanceList::setSelected("");
        emit signal_groupSelected(itemWidget->data(0, Qt::UserRole).value<core::InstanceGroup>().getUid());
        return;
    }

    const auto instance = itemWidget->data(0, Qt::UserRole).value<core::Instance>();

    const auto path = instance.getPath();
    if (path.empty()) {
        return;
    }

    _openFolderButton->setEnabled(true);
    _removeButton->setEnabled(true);
    _editButton->setEnabled(true);

    if (path != _selectedInstance) {
        _selectedInstance = path;
        core::InstanceList::setSelected(path);
        emit signal_instanceSelected();
    }

    if (_joinMode) {
        const auto reqPVNStr = _joinRequiredPVN.toStdString();
        const auto compatibleByPVN = core::VersionList::_manifestCache->getVersionsByPVN(reqPVNStr);

        const QString version = QString::fromStdString(instance.getVersion());
        if (version == _joinRequiredVersion || compatibleByPVN.count(instance.getVersion()) || instance.getCustomPVN() == reqPVNStr) {
            exitJoinMode();
            emit signal_joinModeTriggered(_joinServerAddress.toStdString());
        }
    } else if (_pickMode) {
        const auto reqPVNStr = _pickRequiredPVN.toStdString();
        const auto compatibleByPVN = core::VersionList::_manifestCache->getVersionsByPVN(reqPVNStr);

        const QString version = QString::fromStdString(instance.getVersion());
        if (version == _pickRequiredVersion || compatibleByPVN.count(instance.getVersion()) || instance.getCustomPVN() == reqPVNStr) {
            const QString serverAddress = _pickServerAddress;
            const QString instancePath = QString::fromStdString(instance.getPath());
            exitPickMode();
            emit signal_instancePickedForServer(serverAddress, instancePath);
        }
    }
}

void InstancesViewWidget::enterJoinMode(const QString &serverAddress, const QString &requiredVersion, const QString &requiredPVN) {
    _joinMode = true;
    _joinServerAddress = serverAddress;
    _joinRequiredVersion = requiredVersion;
    _joinRequiredPVN = requiredPVN;
    _ui->joinBannerLabel->setText(translate("join_banner").arg(requiredVersion, serverAddress));
    _ui->joinBannerWidget->show();

    const auto reqPVNStr = requiredPVN.toStdString();
    const auto compatibleByPVN = core::VersionList::_manifestCache->getVersionsByPVN(reqPVNStr);

    // dim incompatible instances
    QTreeWidgetItemIterator it(_ui->instancesListView);
    while (*it) {
        if ((*it)->whatsThis(0) != "group") {
            const auto inst = (*it)->data(0, Qt::UserRole).value<core::Instance>();
            const auto ver = inst.getVersion();
            const bool compatibleVersion = QString::fromStdString(ver) == requiredVersion;
            const bool compatiblePVN = compatibleByPVN.count(ver) && compatibleByPVN.at(ver).pvn == reqPVNStr;
            const bool compatibleCustomPVN = inst.getCustomPVN() == reqPVNStr;

            (*it)->setForeground(0,
                compatibleVersion || compatiblePVN || compatibleCustomPVN ? QApplication::palette().text().color() : QColor(120, 120, 120));
        }
        ++it;
    }
}

void InstancesViewWidget::exitJoinMode() {
    _joinMode = false;
    _ui->joinBannerWidget->hide();

    // restore instance colors
    QTreeWidgetItemIterator it(_ui->instancesListView);
    while (*it) {
        (*it)->setForeground(0, QApplication::palette().text().color());
        ++it;
    }
}

void InstancesViewWidget::enterPickMode(const QString &serverAddress, const QString &requiredVersion, const QString &requiredPVN) {
    _pickMode = true;
    _pickServerAddress = serverAddress;
    _pickRequiredVersion = requiredVersion;
    _pickRequiredPVN = requiredPVN;
    _ui->joinBannerLabel->setText(
        QString(R"(Select an instance with version "%1" to always join "%2" with.)").arg(requiredVersion, serverAddress));
    _ui->joinBannerWidget->show();

    const auto reqPVNStr = requiredPVN.toStdString();
    const auto compatibleByPVN = core::VersionList::_manifestCache->getVersionsByPVN(reqPVNStr);

    QTreeWidgetItemIterator it(_ui->instancesListView);
    while (*it) {
        if ((*it)->whatsThis(0) != "group") {
            const auto inst = (*it)->data(0, Qt::UserRole).value<core::Instance>();
            const auto ver = inst.getVersion();
            const bool compatibleVersion = QString::fromStdString(ver) == requiredVersion;
            const bool compatiblePVN = compatibleByPVN.count(ver) && compatibleByPVN.at(ver).pvn == reqPVNStr;
            const bool compatibleCustomPVN = inst.getCustomPVN() == reqPVNStr;

            (*it)->setForeground(0,
                compatibleVersion || compatiblePVN || compatibleCustomPVN ? QApplication::palette().text().color() : QColor(120, 120, 120));
        }
        ++it;
    }
}

void InstancesViewWidget::exitPickMode() {
    _pickMode = false;
    _ui->joinBannerWidget->hide();

    QTreeWidgetItemIterator it(_ui->instancesListView);
    while (*it) {
        (*it)->setForeground(0, QApplication::palette().text().color());
        ++it;
    }
}

QString InstancesViewWidget::translate(const std::string &key) {
    return i18n::translate("instance.view." + key);
}

void InstancesViewWidget::onInstanceAdded() {
    if (const auto selected = core::InstanceList::getSelected()) {
        _selectedInstance = selected->getPath();
    }

    _ui->instancesListView->clear();
    this->populate();

    if (_selectedInstance.empty()) {
        return;
    }

    bool restored = false;
    QTreeWidgetItemIterator it(_ui->instancesListView);
    while (*it) {
        if ((*it)->whatsThis(0) != "group") {
            if (const auto instance = (*it)->data(0, Qt::UserRole).value<core::Instance>(); instance.getPath() == _selectedInstance) {
                _ui->instancesListView->setCurrentItem(*it);
                restored = true;
                break;
            }
        }
        ++it;
    }

    if (!restored) {
        _selectedInstance.clear();
        core::InstanceList::setSelected("");
    }

    emit signal_instanceSelected();

    // auto-trigger in join mode if the newly added instance matches the required version
    if (_joinMode && !_selectedInstance.empty()) {
        const auto inst = core::InstanceList::get(_selectedInstance);
        if (inst && QString::fromStdString(inst->getVersion()) == _joinRequiredVersion) {
            exitJoinMode();
            emit signal_joinModeTriggered(_joinServerAddress.toStdString());
        }
    } else if (_pickMode && !_selectedInstance.empty()) {
        const auto inst = core::InstanceList::get(_selectedInstance);
        if (inst && QString::fromStdString(inst->getVersion()) == _pickRequiredVersion) {
            const QString serverAddress = _pickServerAddress;
            const QString instancePath = QString::fromStdString(_selectedInstance);
            exitPickMode();
            emit signal_instancePickedForServer(serverAddress, instancePath);
        }
    }
}

void InstancesViewWidget::updateButtonContainerPosition() {
    const int scrollBarWidth = _ui->instancesListView->verticalScrollBar()->isVisible() ? style()->pixelMetric(QStyle::PM_ScrollBarExtent) : 0;
    _buttonContainer->move(width() - _buttonContainer->width() - 16 - scrollBarWidth, height() - _buttonContainer->height() - 16);
    _buttonContainer->raise();
}

void InstancesViewWidget::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    updateButtonContainerPosition();
}

void InstancesViewWidget::setActivated() {
    _activated = true;

    updateButtonContainerPosition();
}

QIcon InstancesViewWidget::groupIcon(const bool expanded) const {
    return Icons::getBranchIcon(_ui->instancesListView, _ui->instancesListView->iconSize(), expanded);
}

void InstancesViewWidget::changeEvent(QEvent *event) {
    TabWidget::changeEvent(event);

    if (event->type() != QEvent::StyleChange || _ui == nullptr) {
        return;
    }

    for (int i = 0; i < _ui->instancesListView->topLevelItemCount(); i++) {
        auto *item = _ui->instancesListView->topLevelItem(i);
        if (item->whatsThis(0) == "group") {
            item->setIcon(0, groupIcon(item->isExpanded()));
        }
    }
}

QTreeWidgetItem *makeInstanceItemForList(const core::Instance &instance) {
    const auto item1 = new QTreeWidgetItem();

    const QString instanceIcon = QString::fromStdString(instance.getIcon());
    QString icon = ":/assets/instance_default.png";

    if (!instanceIcon.isEmpty()) {
        icon = instanceIcon;
    }

    QVariant v;
    v.setValue(instance);

    item1->setData(0, Qt::UserRole, v);
    item1->setIcon(0, QPixmap(icon).scaled(28, 28, Qt::KeepAspectRatio, Qt::FastTransformation));
    item1->setText(0, QString::fromStdString(instance.getName()));
    item1->setTextAlignment(0, Qt::AlignVCenter | Qt::AlignLeft);
    item1->setSizeHint(0, QSize(32, 32));
    item1->setFlags(item1->flags() ^ Qt::ItemIsDropEnabled);
    item1->setWhatsThis(0, "instance");

    return item1;
}

void InstancesViewWidget::addToListView(const core::Instance &instance, const std::string &selected) {
    const auto item = makeInstanceItemForList(instance);

    _ui->instancesListView->addTopLevelItem(item);

    if (instance.getPath() == selected) {
        _ui->instancesListView->setCurrentItem(item);
    }
}

void InstancesViewWidget::addGroupToListView(const core::InstanceGroup &instanceGroup, const std::string &selected) {
    const auto groupItem = new QTreeWidgetItem();

    QVariant v;
    v.setValue(instanceGroup);

    groupItem->setData(0, Qt::UserRole, v);
    groupItem->setIcon(0, groupIcon(instanceGroup.isExpanded()));
    groupItem->setText(0, QString::fromStdString(instanceGroup.getName()));
    groupItem->setTextAlignment(0, Qt::AlignVCenter | Qt::AlignLeft);
    groupItem->setSizeHint(0, QSize(32, 32));
    groupItem->setWhatsThis(0, "group");

    for (const std::string &instancePath : instanceGroup.getInstancePaths()) {
        core::Instance instance(instancePath, instanceGroup.getName());
        const auto child = makeInstanceItemForList(instance);
        groupItem->addChild(child);

        if (instance.getPath() == selected) {
            child->setSelected(true);
        }
    }

    _ui->instancesListView->addTopLevelItem(groupItem);
    groupItem->setExpanded(instanceGroup.isExpanded());
}

void InstancesViewWidget::populate() {
    const auto selected = core::InstanceList::getSelectedPath();
    const auto instanceGroups = core::InstanceList::getGroups();
    for (const auto &instanceGroup : instanceGroups) {
        if (instanceGroup.isGroup()) {
            addGroupToListView(instanceGroup, selected);
        } else {
            auto instance = *instanceGroup.getInstanceAt(0);
            addToListView(instance, selected);
        }
    }

    updateRunningIndicators();
    emit signal_instanceSelected();
}

void InstancesViewWidget::updateRunningIndicators() {
    const auto bottomWidget = MainWindow::getBottomWidget();
    if (bottomWidget == nullptr) {
        return;
    }

    bool launching = false;
    for (QTreeWidgetItemIterator it(_ui->instancesListView); *it; ++it) {
        if ((*it)->whatsThis(0) == "group") {
            continue;
        }

        const auto path = (*it)->data(0, Qt::UserRole).value<core::Instance>().getPath();
        auto status = InstanceItemDelegate::Idle;
        switch (bottomWidget->getRunState(path)) {
            case BottomWidget::RunState::Idle:
                status = bottomWidget->hasCrashed(path) ? InstanceItemDelegate::Crashed : InstanceItemDelegate::Idle;
                break;
            case BottomWidget::RunState::Launching:
                status = InstanceItemDelegate::Launching;
                launching = true;
                break;
            case BottomWidget::RunState::Running:
                status = InstanceItemDelegate::Running;
                break;
        }
        const int progress = status == InstanceItemDelegate::Launching ? bottomWidget->getDownloadProgress(path) : -1;

        if ((*it)->data(0, InstanceItemDelegate::StatusRole).toInt() != status || (*it)->data(0, InstanceItemDelegate::ProgressRole).toInt() != progress) {
            (*it)->setData(0, InstanceItemDelegate::StatusRole, status);
            (*it)->setData(0, InstanceItemDelegate::ProgressRole, progress);
            if ((*it)->parent() != nullptr) {
                _ui->instancesListView->update(_ui->instancesListView->indexFromItem((*it)->parent()));
            }
        }
    }

    if (launching) {
        _launchAnimationTimer->start();
    } else {
        _launchAnimationTimer->stop();
    }
}

InstanceItemDelegate::InstanceItemDelegate(QWidget *overlay, QObject *parent) :
    QStyledItemDelegate(parent), _overlay(overlay) {}

InstanceItemDelegate::Status InstanceItemDelegate::status(const QModelIndex &index, const QWidget *view, int &progress) {
    progress = index.data(ProgressRole).isValid() ? index.data(ProgressRole).toInt() : -1;
    auto result = static_cast<Status>(index.data(StatusRole).toInt());

    const auto treeView = qobject_cast<const QTreeView *>(view);
    if (treeView == nullptr || treeView->isExpanded(index)) {
        return result;
    }

    const auto model = index.model();
    for (int row = 0; row < model->rowCount(index); row++) {
        const auto child = model->index(row, 0, index);
        const auto childStatus = static_cast<Status>(child.data(StatusRole).toInt());
        if (childStatus > result) {
            result = childStatus;
            progress = child.data(ProgressRole).isValid() ? child.data(ProgressRole).toInt() : -1;
        }
    }
    return result;
}

QColor InstanceItemDelegate::statusColor(const Status status) {
    const int lightness = (QGuiApplication::palette().color(QPalette::Text).lightness() + 128) / 2;
    switch (status) {
        case Launching:
            return QColor::fromHsl(38, 230, lightness);
        case Running:
            return QColor::fromHsl(110, 160, lightness);
        case Crashed:
            return BottomWidget::killColor();
        default:
            return {};
    }
}

int InstanceItemDelegate::trailingRight(const QStyleOptionViewItem &option, const int right) const {
    const auto view = qobject_cast<const QAbstractItemView *>(option.widget);
    if (_overlay == nullptr || !_overlay->isVisible() || view == nullptr) {
        return right;
    }

    const QRect overlayRect(view->viewport()->mapFromGlobal(_overlay->mapToGlobal(QPoint(0, 0))), _overlay->size());
    if (overlayRect.top() > option.rect.bottom() || overlayRect.bottom() < option.rect.top()) {
        return right;
    }
    return qMin(right, overlayRect.left() - option.fontMetrics.averageCharWidth() * 2);
}

QIcon InstanceItemDelegate::badgedIcon(const QStyleOptionViewItem &option, const qreal ratio, const Status status) {
    QIcon::Mode mode = option.state & QStyle::State_Enabled ? QIcon::Normal : QIcon::Disabled;
    if (option.state & QStyle::State_Selected) {
        mode = QIcon::Selected;
    }
    const QIcon::State state = option.state & QStyle::State_Open ? QIcon::On : QIcon::Off;

    QImage image = option.icon.pixmap(option.decorationSize, ratio, mode, state).toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
    const QSizeF iconSize = QSizeF(image.size()) / image.devicePixelRatio();
    const qreal size = qMax(8.0, iconSize.width() / 3);
    const QRectF badgeRect(iconSize.width() - size - 0.5, iconSize.height() - size - 0.5, size, size);

    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setCompositionMode(QPainter::CompositionMode_Clear);
    painter.setPen(Qt::NoPen);
    painter.setBrush(Qt::black);
    painter.drawEllipse(badgeRect.adjusted(-1.5, -1.5, 1.5, 1.5));
    painter.setCompositionMode(QPainter::CompositionMode_SourceOver);

    if (status == Launching) {
        const int angle = static_cast<int>(QDateTime::currentMSecsSinceEpoch() % 1000 * 360 / 1000);
        painter.setPen(QPen(statusColor(status), 2, Qt::SolidLine, Qt::RoundCap));
        painter.setBrush(Qt::NoBrush);
        painter.drawArc(badgeRect.adjusted(1, 1, -1, -1), -angle * 16, 270 * 16);
    } else {
        painter.setBrush(statusColor(status));
        painter.drawEllipse(badgeRect);
    }
    painter.end();

    const QPixmap pixmap = QPixmap::fromImage(image);
    QIcon icon;
    icon.addPixmap(pixmap, QIcon::Normal, state);
    icon.addPixmap(pixmap, mode, state);
    return icon;
}

void InstanceItemDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const {
    QStyleOptionViewItem opt = option;
    initStyleOption(&opt, index);
    const QStyle *style = opt.widget != nullptr ? opt.widget->style() : QApplication::style();

    int progress;
    const Status itemStatus = status(index, opt.widget, progress);

    QString trailing;
    if (itemStatus == Crashed) {
        trailing = i18n::translate("instance.view.crashed");
    } else if (itemStatus == Launching && progress >= 0) {
        trailing = QStringLiteral("%1%").arg(progress);
    }

    QRect trailingRect;
    if (!trailing.isEmpty()) {
        QRect textRect;
        if (const auto *launcherStyle = dynamic_cast<const LauncherStyle *>(style)) {
            textRect = launcherStyle->itemViewTextRect(opt, opt.widget);
        } else {
            const int margin = style->pixelMetric(QStyle::PM_FocusFrameHMargin, &opt, opt.widget) + 1;
            textRect = style->subElementRect(QStyle::SE_ItemViewItemText, &opt, opt.widget).adjusted(margin, 0, -margin, 0);
        }

        const int right = trailingRight(opt, textRect.right());
        const int width = opt.fontMetrics.horizontalAdvance(trailing);
        trailingRect = QRect(right - width + 1, textRect.top(), width, textRect.height());

        const int gap = opt.fontMetrics.averageCharWidth() * 2;
        opt.text = opt.fontMetrics.elidedText(opt.text, opt.textElideMode, qMax(0, trailingRect.left() - gap - textRect.left()));
    }

    if (itemStatus != Idle && !opt.icon.isNull()) {
        opt.icon = badgedIcon(opt, painter->device()->devicePixelRatioF(), itemStatus);
    }

    style->drawControl(QStyle::CE_ItemViewItem, &opt, painter, opt.widget);

    if (!trailing.isEmpty()) {
        QColor color = itemStatus == Crashed ? statusColor(Crashed) : LauncherStyle::itemViewDimmedTextColor(opt);
        if (itemStatus == Crashed && opt.state & QStyle::State_Selected) {
            color = LauncherStyle::itemViewSelectedTextColor(opt);
        }

        painter->save();
        painter->setFont(opt.font);
        painter->setPen(color);
        painter->drawText(trailingRect, Qt::AlignRight | Qt::AlignVCenter, trailing);
        painter->restore();
    }
}

void InstancesViewWidget::flushInstancesToDisk() {
    std::vector<core::InstanceGroup> instanceGroups;

    for (int i = 0; i < _ui->instancesListView->model()->rowCount(); i++) {
        QModelIndex index = _ui->instancesListView->model()->index(i, 0);
        const QTreeWidgetItem *item = _ui->instancesListView->itemFromIndex(index);

        if (item->whatsThis(0) == "group") {
            auto instanceGroup = item->data(0, Qt::UserRole).value<core::InstanceGroup>();

            std::vector<std::string> instancePaths;
            for (int j = 0; j < item->childCount(); j++) {
                const auto instance = item->child(j)->data(0, Qt::UserRole).value<core::Instance>();

                instancePaths.push_back(instance.getPath());
            }

            instanceGroup.replace(instancePaths);
            instanceGroup.setExpanded(item->isExpanded());
            instanceGroup.setName(item->text(0).toStdString());
            instanceGroups.emplace_back(instanceGroup);
        } else {
            const auto instance = item->data(0, Qt::UserRole).value<core::Instance>();
            core::InstanceGroup instanceGroup(instance.getPath());

            instanceGroups.emplace_back(instanceGroup);
        }
    }

    core::InstanceList::replace(instanceGroups);
    core::InstanceList::setSelected(_selectedInstance);
    core::InstanceList::update();
}

bool InstancesViewWidget::onMenuRequested(const QObject *source, QEvent *event) {
    if (event->type() != QEvent::MouseButtonRelease) {
        return false;
    }

    if (source != _ui->instancesListView->viewport()) {
        return false;
    }

    const auto *mouseEvent = dynamic_cast<QMouseEvent *>(event);

    if (mouseEvent->button() != Qt::RightButton) {
        return false;
    }

    const QTreeWidgetItem *item = _ui->instancesListView->itemAt(mouseEvent->position().toPoint());

    if (item == nullptr) {
        const auto newGroupAction = new QAction(translate("menu.new_group"), this);
        newGroupAction->setIcon(Icons::getIcon("folder-plus"));
        newGroupAction->setWhatsThis("new_group");
        newGroupAction->setIconVisibleInMenu(true);

        const auto importAction = new QAction(translate("menu.import"), this);
        importAction->setIcon(Icons::getIcon("file-circle-plus"));
        importAction->setWhatsThis("import");
        importAction->setIconVisibleInMenu(true);

        const auto newMenu = new QMenu();
        newMenu->addAction(newGroupAction);
        newMenu->addAction(importAction);

        connect(newMenu, SIGNAL(triggered(QAction*)), this, SLOT(menuTrigger(QAction*)));
        newMenu->exec(mouseEvent->globalPosition().toPoint());

        return true;
    }

    if (item->whatsThis(0) == "group") {
        const QModelIndex index = _ui->instancesListView->indexFromItem(item);

        const auto titleAction = new QAction(item->text(0));
        titleAction->setIcon(Icons::getIcon("layer-group", QColor(100, 100, 100)));
        titleAction->setIconVisibleInMenu(true);
        titleAction->setEnabled(false);

        const auto renameAction = new QAction(translate("menu.rename"), this);
        renameAction->setIcon(Icons::getIcon("pen-nib"));
        renameAction->setData(index);
        renameAction->setWhatsThis("rename_group");
        renameAction->setIconVisibleInMenu(true);

        const auto removeAction = new QAction(translate("menu.remove"), this);
        removeAction->setIcon(Icons::getIcon("trash-can", QColorConstants::Svg::indianred));
        removeAction->setData(index);
        removeAction->setWhatsThis("remove_group");
        removeAction->setIconVisibleInMenu(true);

        const auto newMenu = new QMenu();
        newMenu->addAction(titleAction);
        newMenu->addSeparator();
        newMenu->addAction(renameAction);
        newMenu->addSeparator();
        newMenu->addAction(removeAction);

        connect(newMenu, SIGNAL(triggered(QAction*)), this, SLOT(menuTrigger(QAction*)));
        newMenu->exec(mouseEvent->globalPosition().toPoint());

        return true;
    }

    const QModelIndex index = _ui->instancesListView->indexFromItem(item);

    const auto titleAction = new QAction(item->text(0));
    titleAction->setIcon(Icons::getIcon("cube", QColor(100, 100, 100)));
    titleAction->setIconVisibleInMenu(true);
    titleAction->setEnabled(false);

    // TODO
    auto playMenu = new QMenu();
    {
        const auto playAction = new QAction(translate("menu.play"), this);
        playAction->setIcon(Icons::getIcon("play"));
        playAction->setData(index);
        playAction->setWhatsThis("play");
        playAction->setIconVisibleInMenu(true);
        playAction->setEnabled(false);

        playMenu->addAction(playAction);

        const auto joinAction = new QAction(translate("menu.play_menu.join_server"), this);
        joinAction->setIcon(Icons::getIcon("user-plus"));
        joinAction->setData(index);
        joinAction->setWhatsThis("join_server");
        joinAction->setIconVisibleInMenu(true);
        joinAction->setEnabled(false);

        playMenu->addAction(joinAction);

        const auto demoAction = new QAction(translate("menu.play_menu.demo"), this);
        demoAction->setIcon(Icons::getIcon("puzzle-piece"));
        joinAction->setData(index);
        demoAction->setWhatsThis("demo");
        demoAction->setIconVisibleInMenu(true);
        demoAction->setEnabled(false);

        playMenu->addAction(demoAction);
    }

    const auto playAction = new QAction(translate("menu.play"), this);
    playAction->setIcon(Icons::getIcon("play"));
    playAction->setData(index);
    playAction->setWhatsThis("play");
    playAction->setIconVisibleInMenu(true);
    playAction->setMenu(playMenu);

    const auto openFolderAction = new QAction(translate("menu.open_folder"), this);
    openFolderAction->setIcon(Icons::getIcon("folder-open"));
    openFolderAction->setData(index);
    openFolderAction->setWhatsThis("open_folder");
    openFolderAction->setIconVisibleInMenu(true);

    const auto editAction = new QAction(translate("menu.edit"), this);
    editAction->setIcon(Icons::getIcon("pen-to-square"));
    editAction->setData(index);
    editAction->setWhatsThis("edit");
    editAction->setIconVisibleInMenu(true);

    const auto renameAction = new QAction(translate("menu.rename"), this);
    renameAction->setIcon(Icons::getIcon("pen-nib"));
    renameAction->setData(index);
    renameAction->setWhatsThis("rename");
    renameAction->setIconVisibleInMenu(true);

    const auto cloneAction = new QAction(translate("menu.clone"), this);
    cloneAction->setIcon(Icons::getIcon("clone"));
    cloneAction->setData(index);
    cloneAction->setWhatsThis("clone");
    cloneAction->setIconVisibleInMenu(true);
    cloneAction->setEnabled(false);

    const auto exportAction = new QAction(translate("menu.export"), this);
    exportAction->setIcon(Icons::getIcon("file-export"));
    exportAction->setData(index);
    exportAction->setWhatsThis("export");
    exportAction->setIconVisibleInMenu(true);
    exportAction->setEnabled(false);

    const auto removeAction = new QAction(translate("menu.remove"), this);
    removeAction->setIcon(Icons::getIcon("trash-can", QColorConstants::Svg::indianred));
    removeAction->setData(index);
    removeAction->setWhatsThis("remove");
    removeAction->setIconVisibleInMenu(true);

    const auto newMenu = new QMenu(this);
    // newMenu->setMaximumWidth(300); // TODO: figure out how to limit width without having invisible part to the right
    newMenu->addAction(titleAction);
    newMenu->addSeparator();
    newMenu->addActions({
        playAction,
        openFolderAction,
    });
    newMenu->addSeparator();
    newMenu->addActions({
        editAction,
        renameAction,
    });
    newMenu->addSeparator();
    newMenu->addActions({
        cloneAction,
        exportAction,
    });
    newMenu->addSeparator();
    newMenu->addActions({
        removeAction,
    });

    connect(newMenu, SIGNAL(triggered(QAction*)), this, SLOT(menuTrigger(QAction*)));
    newMenu->exec(mouseEvent->globalPosition().toPoint());

    return true;
}

bool InstancesViewWidget::onInstanceMoved(const QObject *source, QEvent *event) {
    if (event->type() != QEvent::Drop) {
        return false;
    }

    const auto *dropEvent = dynamic_cast<const QDropEvent *>(event);
    if (dynamic_cast<QTreeWidget *>(dropEvent->source()) == nullptr) {
        return false;
    }

    const auto selected = _ui->instancesListView->selectedItems();
    if (selected.isEmpty()) {
        return false;
    }

    if (selected.at(0)->whatsThis(0) != "group") {
        // instances can go anywhere
        return false;
    }

    // Groups must stay at the top level. Block drops that would place them inside another group.
    const QTreeWidgetItem *targetItem = _ui->instancesListView->itemAt(dropEvent->position().toPoint());

    if (targetItem == nullptr) {
        // below all items, stays top-level
        return false;
    }

    if (targetItem->parent() != nullptr) {
        // block dropping groups as children of other groups
        return true;
    }

    // block dropping groups ON other groups (would become its child)
    if (_ui->instancesListView->indicatorPosition() == 0 /* QAbstractItemView::OnItem - protected enum */) {
        return true;
    }

    return false;
}

bool InstancesViewWidget::eventFilter(QObject *source, QEvent *event) {
    return onMenuRequested(source, event) || onInstanceMoved(source, event);
}

bool InstancesViewWidget::onAddGroupClicked(const QAction *action) {
    if (action->whatsThis() != "new_group") {
        return false;
    }

    showAddGroupDialog();
    return true;
}

void InstancesViewWidget::showAddGroupDialog() {
    QInputDialog addGroupDialog;
    addGroupDialog.setWindowTitle(translate("actions.add_group.title"));
    addGroupDialog.setLabelText(translate("actions.add_group.text"));
    addGroupDialog.setOkButtonText(translate("actions.add_group.add"));
    addGroupDialog.setCancelButtonText(translate("actions.add_group.cancel"));
    addGroupDialog.resize(500, 100);

    if (addGroupDialog.exec() == QDialog::Accepted) {
        const auto name = addGroupDialog.textValue();

        if (name.isEmpty()) {
            return;
        }

        const auto groupInstance = std::make_shared<core::InstanceGroup>();
        groupInstance->setName(name.toStdString());
        groupInstance->setGroup(true);
        core::InstanceList::addGroup(groupInstance);
        core::InstanceList::update();

        onInstanceAdded();
    }
}

bool InstancesViewWidget::onImportClicked(const QAction *action) {
    if (action->whatsThis() != "import") {
        return false;
    }

    showImportDialog();
    return true;
}

void InstancesViewWidget::showImportDialog() {
    const auto file = QFileDialog::getOpenFileName(this, translate("import.title"), QString(), translate("import.filter"));
    if (!file.isEmpty()) {
        importInstances({file});
    }
}

void InstancesViewWidget::importInstances(QStringList files) {
    if (files.isEmpty()) {
        return;
    }

    const auto file = files.takeFirst();

    const auto progress = new QProgressDialog(translate("import.progress"), QString(), 0, 0, this);
    progress->setWindowTitle(translate("import.title"));
    progress->setWindowModality(Qt::WindowModal);
    progress->setMinimumDuration(0);
    progress->show();

    const auto watcher = new QFutureWatcher<core::ImportResult>(this);
    connect(watcher, &QFutureWatcher<core::ImportResult>::finished, this, [this, watcher, progress, files] {
        const auto result = watcher->result();
        watcher->deleteLater();
        progress->deleteLater();
        onImportFinished(result);
        importInstances(files);
    });

    const auto path = file.toStdString();
    watcher->setFuture(QtConcurrent::run([path] { return core::InstanceImport::importFiles(path); }));
}

void InstancesViewWidget::onImportFinished(const core::ImportResult &result) {
    if (result.error != core::ImportResult::NONE) {
        QString text;
        switch (result.error) {
            case core::ImportResult::UNSUPPORTED_FORMAT: text = translate("import.unsupported_format"); break;
            case core::ImportResult::UNKNOWN_VERSION:
                text = translate("import.unknown_version").arg(QString::fromStdString(result.minecraftVersion));
                break;
            default: text = translate("import.failed"); break;
        }
        MessageDialog::warning(this, translate("import.title"), text);
        return;
    }

    core::InstanceList::addGroup(std::make_shared<core::InstanceGroup>(result.instancePath));
    core::InstanceList::update();
    core::InstanceList::setSelected(result.instancePath);
    onInstanceAdded();

    QStringList notes;
    if (!result.missingLoaderVersion.empty()) {
        notes << translate("import.loader_version").arg(QString::fromStdString(result.missingLoaderVersion));
    }
    if (!result.unsupportedComponents.empty()) {
        QStringList names;
        for (const auto &name : result.unsupportedComponents) {
            names << QString::fromStdString(name);
        }
        notes << translate("import.unsupported_components").arg(names.join("\n"));
    }
    if (!notes.isEmpty()) {
        MessageDialog::information(this, translate("import.title"), notes.join("\n\n"));
    }
}

bool InstancesViewWidget::onRemoveGroupClicked(const QAction *action) const {
    if (action->whatsThis() != "remove_group") {
        return false;
    }

    const QModelIndex modelIndex = action->data().toModelIndex();
    const auto item = _ui->instancesListView->itemFromIndex(modelIndex);

    return showRemoveGroupDialog(item);
}

bool InstancesViewWidget::showRemoveGroupDialog(QTreeWidgetItem *item) const {
    if (item->whatsThis(0) != "group") {
        return false;
    }

    const QString groupName = item->text(0);
    const auto instanceGroup = item->data(0, Qt::UserRole).value<core::InstanceGroup>();

    QStringList options;
    const auto justGroup = translate("actions.remove_group.options.just_group");
    const auto groupInstances = translate("actions.remove_group.options.group_instances");
    const auto groupInstancesFiles = translate("actions.remove_group.options.group_instances_files");
    options << justGroup << groupInstances << groupInstancesFiles;

    QInputDialog removeGroupDialog;
    removeGroupDialog.setLabelText(translate("actions.remove_group.text"));
    removeGroupDialog.setOkButtonText(translate("actions.remove_group.confirm"));
    removeGroupDialog.setCancelButtonText(translate("actions.remove_group.cancel"));
    removeGroupDialog.setComboBoxItems(options);
    removeGroupDialog.setWindowTitle(translate("actions.remove_group.title").arg(groupName));
    if (removeGroupDialog.exec() == QDialog::Accepted) {
        const auto chosenOption = removeGroupDialog.textValue();
        const auto groupItemIndex = _ui->instancesListView->indexOfTopLevelItem(item);
        if (chosenOption == justGroup) {
            core::InstanceList::removeGroup(instanceGroup.getUid(), false, false);

            for (int i = item->childCount() - 1; i >= 0; i--) {
                const auto child = item->takeChild(i);

                _ui->instancesListView->insertTopLevelItem(groupItemIndex + 1, child);
            }
        } else if (chosenOption == groupInstances) {
            core::InstanceList::removeGroup(instanceGroup.getUid(), true, false);
        } else if (chosenOption == groupInstancesFiles) {
            core::InstanceList::removeGroup(instanceGroup.getUid(), true, true);
        }

        core::InstanceList::update();
        _ui->instancesListView->takeTopLevelItem(groupItemIndex);
    }

    return true;
}

bool InstancesViewWidget::onRenameGroupClicked(const QAction *action) const {
    if (action->whatsThis() != "rename_group") {
        return false;
    }

    const QModelIndex modelIndex = action->data().toModelIndex();
    const auto item = _ui->instancesListView->itemFromIndex(modelIndex);

    return showRenameGroupDialog(item);
}

bool InstancesViewWidget::showRenameGroupDialog(QTreeWidgetItem *item) const {
    if (item->whatsThis(0) != "group") {
        return false;
    }

    const QString groupName = item->text(0);
    auto instanceGroup = item->data(0, Qt::UserRole).value<core::InstanceGroup>();

    QInputDialog renameGroupDialog;
    renameGroupDialog.setWindowTitle(translate("actions.rename_group.title").arg(groupName));
    renameGroupDialog.setTextValue(QString::fromStdString(instanceGroup.getName()));
    renameGroupDialog.setLabelText(translate("actions.rename_group.text"));
    renameGroupDialog.setOkButtonText(translate("actions.rename_group.confirm"));
    renameGroupDialog.setCancelButtonText(translate("actions.rename_group.cancel"));
    renameGroupDialog.resize(500, 100);

    if (renameGroupDialog.exec() == QDialog::Accepted) {
        const auto newName = renameGroupDialog.textValue();

        // update inside ui logic
        instanceGroup.setName(newName.toStdString());
        QVariant v;
        v.setValue(instanceGroup);

        item->setData(0, Qt::UserRole, v);
        item->setText(0, newName);

        core::InstanceList::renameGroup(instanceGroup.getUid(), newName.toStdString());
        core::InstanceList::update();
    }

    return true;
}

bool InstancesViewWidget::onOpenFolderClicked(const QAction *action) const {
    if (action->whatsThis() != "open_folder") {
        return false;
    }

    const auto instanceIndex = action->data().toModelIndex();
    const auto item = _ui->instancesListView->itemFromIndex(instanceIndex);

    openInstanceFolder(item);

    return true;
}

void InstancesViewWidget::openInstanceFolder(const QTreeWidgetItem *item) const {
    const auto instance = item->data(0, Qt::UserRole).value<core::Instance>();
    const auto path = instance.getPath();
    auto absolutePath = QString::fromStdString(fs::absolute(path).parent_path().string());
#ifdef _WIN32
    absolutePath = "/" + absolutePath;
#endif
    absolutePath = QString::fromUtf8(QUrl::toPercentEncoding(absolutePath, "/"));
    qDebug() << absolutePath; // check if this is fine on windows and linux
    QDesktopServices::openUrl(QUrl("file://" + absolutePath, QUrl::TolerantMode));
}

bool InstancesViewWidget::onRenameInstanceClicked(const QAction *action) const {
    if (action->whatsThis() != "rename") {
        return false;
    }

    const auto instanceIndex = action->data().toModelIndex();
    auto *item = _ui->instancesListView->itemFromIndex(instanceIndex);
    const auto instanceData = item->data(0, Qt::UserRole).value<core::Instance>();

    const auto instance = core::InstanceList::get(instanceData.getPath());
    if (!instance) {
        return true;
    }

    const QString currentName = QString::fromStdString(instance->getName());

    QDialog dialog;
    dialog.setWindowTitle(translate("actions.rename_instance.title").arg(currentName));
    dialog.resize(500, 120);

    const auto layout = new QVBoxLayout(&dialog);
    const auto nameLabel = new QLabel(translate("actions.rename_instance.text"), &dialog);
    const auto nameEdit = new QLineEdit(currentName, &dialog);
    const auto renameDir = new QCheckBox(translate("actions.rename_instance.rename_dir"), &dialog);
    const auto buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Ok)->setText(translate("actions.rename_instance.confirm"));
    buttons->button(QDialogButtonBox::Cancel)->setText(translate("actions.rename_instance.cancel"));

    layout->addWidget(nameLabel);
    layout->addWidget(nameEdit);
    layout->addWidget(renameDir);
    layout->addWidget(buttons);

    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    if (dialog.exec() != QDialog::Accepted) {
        return true;
    }

    const std::string newName = nameEdit->text().toStdString();
    if (newName.empty()) {
        return true;
    }

    const std::string oldPath = instance->getPath();

    if (renameDir->isChecked()) {
        const std::string newPath =
            core::Instance::validateName(newName) ? core::Instance::getDefaultPath(newName) : core::Instance::generatePath();
        const std::string newDir = fs::path(newPath).parent_path().string();
        const std::string oldDir = instance->getDirectory();

        if (oldDir != newDir && fs::exists(newDir)) {
            MessageDialog::warning(
                window(),
                translate("actions.rename_instance.title").arg(currentName),
                translate("actions.rename_instance.dir_conflict")
            );
        } else if (oldDir != newDir) {
            std::error_code ec;
            fs::rename(oldDir, newDir, ec);
            if (!ec) {
                instance->setName(newName);
                instance->setPath(newPath);
                instance->update();
                core::InstanceList::renameInstancePath(oldPath, newPath);
                core::InstanceList::update();

                QVariant v;
                v.setValue(*instance);
                item->setData(0, Qt::UserRole, v);
                item->setText(0, QString::fromStdString(newName));
                return true;
            }
        }
    }

    instance->setName(newName);
    instance->update();
    item->setText(0, QString::fromStdString(newName));

    return true;
}

bool InstancesViewWidget::onRemoveInstanceClicked(const QAction *action) {
    if (action->whatsThis() != "remove") {
        return false;
    }

    const auto instanceIndex = action->data().toModelIndex();
    showRemoveInstanceDialog(_ui->instancesListView->itemFromIndex(instanceIndex));
    return true;
}

void InstancesViewWidget::showRemoveInstanceDialog(QTreeWidgetItem *item) {
    const auto instanceData = item->data(0, Qt::UserRole).value<core::Instance>();
    const std::string path = instanceData.getPath();
    const QString instanceName = QString::fromStdString(instanceData.getName());

    QDialog dialog(this);
    dialog.setWindowTitle(translate("actions.remove_instance.title").arg(instanceName));

    auto *layout = new QVBoxLayout(&dialog);
    auto *label = new QLabel(translate("actions.remove_instance.text"), &dialog);
    auto *deleteFilesCheckbox = new QCheckBox(translate("actions.remove_instance.delete_files"), &dialog);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Ok)->setText(translate("actions.remove_instance.confirm"));
    buttons->button(QDialogButtonBox::Cancel)->setText(translate("actions.remove_instance.cancel"));

    layout->addWidget(label);
    layout->addWidget(deleteFilesCheckbox);
    layout->addWidget(buttons);

    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    core::InstanceList::removeInstance(path, deleteFilesCheckbox->isChecked());
    core::InstanceList::update();

    if (path == _selectedInstance) {
        _selectedInstance.clear();
        emit signal_instanceSelected();
    }

    if (item->parent() != nullptr) {
        item->parent()->takeChild(item->parent()->indexOfChild(item));
    } else {
        _ui->instancesListView->takeTopLevelItem(_ui->instancesListView->indexOfTopLevelItem(item));
    }
}

bool InstancesViewWidget::onEditClicked(const QAction *action) {
    if (action->whatsThis() != "edit") {
        return false;
    }

    const auto instanceIndex = action->data().toModelIndex();
    const auto instanceData = _ui->instancesListView->itemFromIndex(instanceIndex)->data(0, Qt::UserRole).value<core::Instance>();

    openEditMenu(instanceData);

    return true;
}

void InstancesViewWidget::openEditMenu(const core::Instance &instanceData) const {
    if (const auto instance = core::InstanceList::get(instanceData.getPath())) {
        for (QWidget *widget : QApplication::topLevelWidgets()) {
            const auto existingEditWidget = qobject_cast<EditInstanceWidget *>(widget);
            if (existingEditWidget == nullptr || existingEditWidget->getInstancePath() != instance->getPath()) {
                continue;
            }

            existingEditWidget->raise();
            existingEditWidget->activateWindow();
            return;
        }

        const auto editWidget = new EditInstanceWidget(nullptr, instance);
        editWidget->setAttribute(Qt::WA_DeleteOnClose);
        connect(editWidget, SIGNAL(signal_instanceSettingsSaved()), this, SLOT(onInstanceAdded()));
        editWidget->show();
    }
}

void InstancesViewWidget::onGameStarted(const std::string &instancePath) {
    const auto instance = core::InstanceList::get(instancePath);
    if (instance == nullptr || !instance->showsGameLog()) {
        return;
    }

    openEditMenu(*instance);
}

void InstancesViewWidget::menuTrigger(QAction *action) {
    onRenameGroupClicked(action);
    onRemoveGroupClicked(action);
    onOpenFolderClicked(action);
    onEditClicked(action);
    onRenameInstanceClicked(action);
    onRemoveInstanceClicked(action);
    onAddGroupClicked(action);
    onImportClicked(action);
}

void InstancesViewWidget::onQuit() {
    flushInstancesToDisk();
}
#include <QApplication>
