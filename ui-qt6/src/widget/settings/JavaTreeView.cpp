#include "JavaTreeView.hpp"

#include <QClipboard>
#include <algorithm>
#include <QHeaderView>
#include <QMenu>

#include "../../i18n/i18n.hpp"
#include "../../theme/icons/Icons.hpp"
#include "../../util/Path.hpp"
#include "../SortableHeaderView.hpp"
#include "DefaultStarDelegate.hpp"
#include "java/JavaList.hpp"

JavaTreeView::JavaTreeView(QWidget *parent) : QTreeView{parent}, _model{new QStandardItemModel(this)} {
    this->setSortingEnabled(true);

    this->setIndentation(0);
    this->setAlternatingRowColors(true);
    const auto header = new SortableHeaderView(this);
    this->setHeader(header);
    this->header()->setSectionsClickable(true);
    this->header()->setDefaultAlignment(Qt::AlignLeft);
    this->header()->setStretchLastSection(true);
    this->setEditTriggers(NoEditTriggers);
    this->setContextMenuPolicy(Qt::CustomContextMenu);

    this->QTreeView::setModel(_model);
    header->setSectionSortable(0, false);
    this->populate();

    connect(this, SIGNAL(customContextMenuRequested(QPoint)), this, SLOT(onContextMenuRequested(QPoint)));
}

void JavaTreeView::selectJava(const QString &path) {
    const auto count = this->_model->rowCount();
    for (int i = 0; i < count; ++i) {
        const auto pathItem = this->_model->item(i, 5);
        if (pathItem->data(Qt::UserRole).toString() != path) {
            continue;
        }

        const auto item = this->_model->item(i, 0);
        const auto selectedIndex = this->_model->indexFromItem(item);
        this->setCurrentIndex(selectedIndex);
    }
}

void JavaTreeView::populate() {
    _model->clear();

    QStringList headers;

    headers << " ";
    headers << i18n::translate("settings.java.installations.column.major");
    headers << i18n::translate("settings.java.installations.column.version");
    headers << i18n::translate("settings.java.installations.column.arch");
    headers << i18n::translate("settings.java.installations.column.vendor");
    headers << i18n::translate("settings.java.installations.column.path");

    _model->setHorizontalHeaderLabels(headers);
    _model->setHorizontalHeaderItem(0, new QStandardItem(DefaultStarDelegate::headerIcon(), ""));

    const auto installs = core::JavaList::getRegistered();
    const auto selected = core::JavaList::getDefaults();

    for (int i = 0; i < installs.size(); i++) {
        const auto &install = installs.at(i);

        auto *isDefault = new QStandardItem();
        isDefault->setData(
            std::find(core::defaults.begin(), core::defaults.end(), install.getMajorVersion()) != core::defaults.end(),
            DefaultStarDelegate::CanBeDefaultRole);

        auto *major = new QStandardItem();
        // Needed for proper sorting
        major->setData(install.getMajorVersion(), Qt::DisplayRole);

        auto *fullversion = new QStandardItem(QString::fromStdString(install.getFullVersion()));
        auto *arch = new QStandardItem(QString::fromStdString(install.getArch()));
        auto *vendor = new QStandardItem(QString::fromStdString(install.getVendor()));
        auto *path = new QStandardItem(formatPath(QString::fromStdString(install.getPath())));
        path->setData(QString::fromStdString(install.getPath()), Qt::UserRole);

        _model->setItem(i, 0, isDefault);
        _model->setItem(i, 1, major);
        _model->setItem(i, 2, fullversion);
        _model->setItem(i, 3, arch);
        _model->setItem(i, 4, vendor);
        _model->setItem(i, 5, path);

        auto def = static_cast<core::JavaDefault>(install.getMajorVersion());
        if (!selected.count(def))
            continue;

        const auto &defJava = selected.at(def);

        if (defJava != nullptr && defJava->getPath() == install.getPath()) {
            isDefault->setIcon(DefaultStarDelegate::defaultIcon());
        }
    }

    this->resizeColumnToContents(0);
    this->resizeColumnToContents(1);
    this->resizeColumnToContents(2);
    this->resizeColumnToContents(3);
    this->resizeColumnToContents(4);
    this->resizeColumnToContents(5);

    this->sortByColumn(2, Qt::SortOrder::AscendingOrder);
}

void JavaTreeView::onContextMenuRequested(const QPoint &point) {
    QModelIndex index = this->indexAt(point);
    if (index.isValid()) {
        const auto menu = new QMenu(this);

        const auto copyPathAction =
            new QAction(Icons::getIcon("copy"), i18n::translate("settings.java.installations.actions.copy_path"), this);
        copyPathAction->setData(index.row());
        copyPathAction->setWhatsThis("copy_path");
        copyPathAction->setIconVisibleInMenu(true);

        const auto copyAllAction =
            new QAction(Icons::getIcon("clipboard"), i18n::translate("settings.java.installations.actions.copy_all_info"), this);
        copyAllAction->setData(index.row());
        copyAllAction->setWhatsThis("copy_all");
        copyAllAction->setIconVisibleInMenu(true);

        menu->addAction(copyPathAction);
        menu->addSeparator();
        menu->addAction(copyAllAction);

        connect(menu, SIGNAL(triggered(QAction*)), this, SLOT(menuTrigger(QAction*)));

        menu->exec(this->viewport()->mapToGlobal(point));
    }
}

void JavaTreeView::menuTrigger(QAction *action) const {
    const QString atype = action->whatsThis();
    const int index = action->data().toInt();

    QClipboard *clipboard = QApplication::clipboard();
    if (atype == "copy_path") {
        clipboard->setText(_model->item(index, 5)->data(Qt::UserRole).toString());
    } else if (atype == "copy_all") {
        QString all;

        const auto javaVersion = _model->item(index, 2)->text();
        const auto javaArch = _model->item(index, 3)->text();
        const auto javaVendor = _model->item(index, 4)->text();
        const auto javaPath = _model->item(index, 5)->data(Qt::UserRole).toString();

        all += javaVersion + '\n';
        all += javaArch + '\n';
        all += javaVendor + '\n';
        all += javaPath;

        clipboard->setText(all);
    }
}
