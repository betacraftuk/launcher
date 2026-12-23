#include "VersionSelectionWidget.hpp"

#include <QApplication>
#include <QHash>
#include <QHeaderView>
#include <QKeyEvent>
#include <QPainter>

#include "../../theme/LauncherStyle.hpp"
#include "../../theme/icons/Icons.hpp"
#include "Logger.hpp"
#include "ui_VersionSelectionWidget.h"
#include "version/VersionList.hpp"

QString VersionSelectionWidget::VersionDelegate::suffixText(const QModelIndex &index) {
    const QString suffix = index.data(VersionSuffixRole).toString();
    return suffix.isEmpty() ? suffix : QStringLiteral(" (%1)").arg(suffix);
}

int VersionSelectionWidget::VersionDelegate::buildIndent(const QStyleOptionViewItem &option, const QModelIndex &index) {
    const auto tree = qobject_cast<const QTreeView *>(option.widget);
    return tree != nullptr && index.parent().isValid() ? tree->indentation() : 0;
}

void VersionSelectionWidget::VersionDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const {
    const QStyle *style = option.widget != nullptr ? option.widget->style() : QApplication::style();
    const int indent = buildIndent(option, index);

    QStyleOptionViewItem shifted = option;
    if (indent > 0) {
        QStyleOptionViewItem background = option;
        initStyleOption(&background, index);
        background.text.clear();
        style->drawControl(QStyle::CE_ItemViewItem, &background, painter, option.widget);
        shifted.rect.adjust(indent, 0, 0, 0);
    }
    QStyledItemDelegate::paint(painter, shifted, index);

    const QString suffix = suffixText(index);
    if (suffix.isEmpty()) {
        return;
    }

    QStyleOptionViewItem opt = shifted;
    initStyleOption(&opt, index);
    const QRect textRect = style->subElementRect(QStyle::SE_ItemViewItemText, &opt, opt.widget);
    const int margin = style->pixelMetric(QStyle::PM_FocusFrameHMargin, nullptr, opt.widget) + 1;
    const int x = textRect.left() + margin + opt.fontMetrics.horizontalAdvance(opt.text);

    painter->save();
    painter->setFont(opt.font);
    painter->setPen(LauncherStyle::itemViewDimmedTextColor(opt));
    painter->drawText(QRect(x, textRect.top(), textRect.right() - x, textRect.height()), Qt::AlignLeft | Qt::AlignVCenter, suffix);
    painter->restore();
}

QSize VersionSelectionWidget::VersionDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const {
    QSize size = QStyledItemDelegate::sizeHint(option, index);
    size.rwidth() += option.fontMetrics.horizontalAdvance(suffixText(index)) + buildIndent(option, index);
    return size;
}

VersionSelectionWidget::VersionSelectionWidget(QWidget *parent) :
    BaseInstanceWidget("version", parent), _versionItemModel{new QStandardItemModel(this)}, _ui(new Ui::VersionSelectionWidget) {
    auto *form = new QWidget(this);
    setupForm(_ui, form);
    _layout->addWidget(form);

    _versionTreeView = _ui->versionTreeView;

    _ui->searchTextbox->setClearButtonEnabled(true);
    _ui->searchTextbox->addAction(Icons::getIcon("magnifying-glass"), QLineEdit::LeadingPosition);

    _versionTreeView->setItemDelegateForColumn(VersionColumn, new VersionDelegate(_versionTreeView));
    _versionTreeView->setHeader(new QHeaderView(Qt::Horizontal));
    _versionTreeView->header()->setSectionsClickable(true);
    _versionTreeView->header()->setDefaultAlignment(Qt::AlignLeft);
    _versionTreeView->header()->setStretchLastSection(true);

    _versionTreeView->setModel(_versionItemModel);

    connect(_ui->searchTextbox, SIGNAL(textChanged(QString)), this, SLOT(onFilterChanged()));
    connect(_versionTreeView->selectionModel(),
        SIGNAL(currentRowChanged(QModelIndex,QModelIndex)),
        this,
        SLOT(onCurrentRowChanged(QModelIndex,QModelIndex)));
    connect(_ui->filterGroup, SIGNAL(buttonToggled(QAbstractButton*,bool)), this, SLOT(onFilterChanged()));
    connect(_ui->reReleases, SIGNAL(toggled(bool)), this, SLOT(onReReleasesToggled(bool)));

    setWindowModality(Qt::ApplicationModal);
}

VersionSelectionWidget::~VersionSelectionWidget() {
    delete _ui;
}

void VersionSelectionWidget::onFilterChanged() {
    this->applyFilters();
}

void VersionSelectionWidget::onReReleasesToggled(const bool checked) {
    _versionTreeView->setRootIsDecorated(checked);
    _versionTreeView->setItemsExpandable(checked);
    this->applyFilters();
}

void VersionSelectionWidget::onCurrentRowChanged(const QModelIndex &to, const QModelIndex &from) {
    if (_populatingVersionList)
        return;
    if (!to.isValid())
        return;
    if (_versionTreeView->isRowHidden(to.row(), to.parent()))
        return;

    const QString versionId = to.siblingAtColumn(VersionColumn).data(VersionIdRole).toString();
    if (versionId.isEmpty())
        return;

    emit signal_versionSelected(versionId);
}

bool VersionSelectionWidget::filterPhase(const QString &phase) const {
    const bool anyChecked = _ui->preClassicPhase->isChecked() || _ui->classicPhase->isChecked() || _ui->indevPhase->isChecked() ||
                            _ui->infdevPhase->isChecked() || _ui->alphaPhase->isChecked() || _ui->betaPhase->isChecked() || _ui->stablePhase->isChecked() ||
                            _ui->oddballsPhase->isChecked();

    return !anyChecked || (phase == "pre-classic" && _ui->preClassicPhase->isChecked()) || (phase == "classic" && _ui->classicPhase->isChecked()) ||
           (phase == "indev" && _ui->indevPhase->isChecked()) || (phase == "infdev" && _ui->infdevPhase->isChecked()) ||
           (phase == "alpha" && _ui->alphaPhase->isChecked()) || (phase == "beta" && _ui->betaPhase->isChecked()) ||
           (phase == "post-1.0" && _ui->stablePhase->isChecked()) || (phase == "oddballs" && _ui->oddballsPhase->isChecked());
}

bool VersionSelectionWidget::filterType(const QString &type) const {
    const bool anyChecked = _ui->releases->isChecked() || _ui->snapshots->isChecked() || _ui->specials->isChecked() || _ui->aprilFools->isChecked();

    return !anyChecked || (type == "release" && _ui->releases->isChecked()) || (type == "snapshot" && _ui->snapshots->isChecked()) ||
           (type == "special" && _ui->specials->isChecked()) || (type == "april-fools" && _ui->aprilFools->isChecked());
}

bool VersionSelectionWidget::filterSearch(const QStringList &names) const {
    const QString search = _ui->searchTextbox->text().trimmed();
    if (search.isEmpty()) {
        return true;
    }
    for (const auto &name : names) {
        if (name.contains(search, Qt::CaseInsensitive)) {
            return true;
        }
    }
    return false;
}

bool VersionSelectionWidget::isIndexVisible(const QModelIndex &index) const {
    if (!index.isValid() || _versionTreeView->isRowHidden(index.row(), index.parent())) {
        return false;
    }
    const QModelIndex parent = index.parent();
    return !parent.isValid() || (_versionTreeView->isExpanded(parent.siblingAtColumn(LatestColumn)) && isIndexVisible(parent));
}

QString VersionSelectionWidget::currentVersionId() const {
    const auto selectedIndex = _versionTreeView->currentIndex();
    if (!selectedIndex.isValid()) {
        return {};
    }

    return selectedIndex.siblingAtColumn(VersionColumn).data(VersionIdRole).toString();
}

void VersionSelectionWidget::applyFilters(const bool preferSelectedVersion) {
    const QSignalBlocker blocker(_versionTreeView->selectionModel());
    const QModelIndex previousIndex = _versionTreeView->currentIndex().siblingAtColumn(LatestColumn);
    const QString previousVersionId = currentVersionId();
    const QString selectedVersionId = QString::fromStdString(_selectedVersionId);
    const QString pvnFilter = QString::fromStdString(_pvnFilter);
    const bool searching = !_ui->searchTextbox->text().trimmed().isEmpty();

    QModelIndex selectedVersionIndex;
    QModelIndex recommendedVersionIndex;
    QModelIndex firstVisibleIndex;

    _populatingVersionList = true;

    for (int row = 0; row < _versionItemModel->rowCount(); ++row) {
        const auto latestItem = _versionItemModel->item(row, LatestColumn);
        const auto versionItem = _versionItemModel->item(row, VersionColumn);
        const auto typeItem = _versionItemModel->item(row, TypeColumn);
        if (latestItem == nullptr || versionItem == nullptr || typeItem == nullptr) {
            continue;
        }

        const QString versionId = versionItem->data(VersionIdRole).toString();
        const bool pvnMatches =
            pvnFilter.isEmpty() || versionItem->data(VersionPvnRole).toString() == pvnFilter || versionId == selectedVersionId;
        const bool groupVisible =
            pvnMatches && filterPhase(versionItem->data(VersionPhaseRole).toString()) && filterType(typeItem->text());
        const bool groupMatches = filterSearch(versionItem->data(VersionNamesRole).toStringList());

        bool anyBuildMatches = false;
        QModelIndex selectedBuildIndex;
        for (int child = 0; child < latestItem->rowCount(); ++child) {
            const QString buildId = latestItem->child(child, VersionColumn)->data(VersionIdRole).toString();
            const bool buildMatches = filterSearch({buildId});
            const bool buildVisible = groupVisible && (groupMatches || buildMatches);
            _versionTreeView->setRowHidden(child, latestItem->index(), !buildVisible);

            anyBuildMatches = anyBuildMatches || buildMatches;
            if (buildVisible && buildId == selectedVersionId && buildId != versionId) {
                selectedBuildIndex = latestItem->child(child, LatestColumn)->index();
            }
        }

        const bool visible = groupVisible && (groupMatches || anyBuildMatches);
        _versionTreeView->setRowHidden(row, QModelIndex(), !visible);

        if (latestItem->hasChildren()) {
            const bool forceExpand = visible && (selectedBuildIndex.isValid() || (searching && anyBuildMatches && !groupMatches));
            if (forceExpand) {
                _versionTreeView->setExpanded(latestItem->index(), true);
            } else if (!_ui->reReleases->isChecked()) {
                _versionTreeView->setExpanded(latestItem->index(), false);
            }
        }

        if (!visible) {
            continue;
        }

        if (!firstVisibleIndex.isValid()) {
            firstVisibleIndex = latestItem->index();
        }
        if (selectedBuildIndex.isValid()) {
            selectedVersionIndex = selectedBuildIndex;
        } else if (!selectedVersionId.isEmpty() && versionId == selectedVersionId) {
            selectedVersionIndex = latestItem->index();
        }
        if (selectedVersionId.isEmpty() && pvnFilter.isEmpty() && versionId == RecommendedVersionId) {
            recommendedVersionIndex = latestItem->index();
        }
    }

    QModelIndex indexToSelect = isIndexVisible(previousIndex) ? previousIndex : QModelIndex();
    if (preferSelectedVersion) {
        if (selectedVersionIndex.isValid()) {
            indexToSelect = selectedVersionIndex;
        }
        if (!indexToSelect.isValid()) {
            indexToSelect = recommendedVersionIndex;
        }
        if (!indexToSelect.isValid()) {
            indexToSelect = firstVisibleIndex;
        }
    }

    QString currentVersionId;
    if (!indexToSelect.isValid()) {
        _versionTreeView->clearSelection();
        _versionTreeView->setCurrentIndex(QModelIndex());
    } else {
        _versionTreeView->setCurrentIndex(indexToSelect);
        currentVersionId = indexToSelect.siblingAtColumn(VersionColumn).data(VersionIdRole).toString();
    }

    _populatingVersionList = false;

    if (!currentVersionId.isEmpty() && currentVersionId != previousVersionId) {
        emit signal_versionSelected(currentVersionId);
    }
}

void VersionSelectionWidget::setSelectedVersionId(const std::string &versionId) {
    this->_selectedVersionId = versionId;
    applyFilters(true);
}

void VersionSelectionWidget::filterByPVN(const std::string &pvn) {
    this->_pvnFilter = pvn;
    applyFilters(true);
}

void VersionSelectionWidget::populateVersionList() {
    _populatingVersionList = true;

    if (_versionItemModel->rowCount() > 0) {
        _populatingVersionList = false;
        applyFilters(true);
        return;
    }

    _versionItemModel->setHorizontalHeaderLabels(
        {QStringLiteral(" "), translate("list.column.version"), translate("list.column.type"), translate("list.column.release_date")});

    auto toVariant = [](const std::string &value) {
        QVariant variant;
        variant.setValue(value);
        return variant;
    };

    auto makeRow = [&](const core::VersionList::VersionSnippet &versionSnippet, const QString &text) {
        const auto isLatest = new QStandardItem();
        const auto versionId = new QStandardItem(text);
        const auto type = new QStandardItem(QString::fromStdString(versionSnippet.type));
        const auto released = new QStandardItem(QString::fromStdString(versionSnippet.releaseTime).sliced(0, 19).replace("T", " "));

        isLatest->setData(toVariant(versionSnippet.url));
        versionId->setData(toVariant(versionSnippet.sha1));
        versionId->setData(QString::fromStdString(versionSnippet.id), VersionIdRole);
        versionId->setData(QString::fromStdString(versionSnippet.phase), VersionPhaseRole);
        versionId->setData(QString::fromStdString(versionSnippet.pvn), VersionPvnRole);

        return QList<QStandardItem *>{isLatest, versionId, type, released};
    };

    if (core::VersionList::_manifestCache == nullptr) {
        core::VersionList::fetch();
    }

    const auto manifest = core::VersionList::_manifestCache;
    _ui->loadErrorLabel->setVisible(manifest == nullptr);
    _versionTreeView->setVisible(manifest != nullptr);
    if (manifest == nullptr) {
        core::Logger::log("version", "Version list unavailable! Can't populate versions");
        _populatingVersionList = false;
        return;
    }

    QHash<QString, QStringList> aliases;
    for (const auto &alias : manifest->aliases) {
        aliases[QString::fromStdString(alias.second)] << QString::fromStdString(alias.first);
    }

    const auto &versions = manifest->versions;
    for (size_t start = 0, end = 0; start < versions.size(); start = end) {
        size_t defaultBuild = start;
        for (end = start; end < versions.size() && versions[end].group == versions[start].group; ++end) {
            if (versions[end].isDefault) {
                defaultBuild = end;
            }
        }

        const QString group = QString::fromStdString(versions[start].group);
        const QString id = QString::fromStdString(versions[defaultBuild].id);
        const auto row = makeRow(versions[defaultBuild], group);
        if (id != group) {
            row[VersionColumn]->setData(id.startsWith(group + "-") ? id.mid(group.size() + 1) : id, VersionSuffixRole);
        }
        row[VersionColumn]->setData(QStringList{group, id} + aliases.value(group), VersionNamesRole);

        if (end - start > 1) {
            for (size_t build = start; build < end; ++build) {
                row[LatestColumn]->appendRow(makeRow(versions[build], QString::fromStdString(versions[build].id)));
            }
        }

        _versionItemModel->appendRow(row);
    }

    if (_versionItemModel->rowCount() > 0) {
        _versionTreeView->setRootIsDecorated(true);
        _versionTreeView->resizeColumnToContents(LatestColumn);
        _versionTreeView->setRootIsDecorated(_ui->reReleases->isChecked());
        _versionTreeView->resizeColumnToContents(VersionColumn);
        _versionTreeView->resizeColumnToContents(TypeColumn);
        _versionTreeView->resizeColumnToContents(ReleaseDateColumn);
    }

    _populatingVersionList = false;
    applyFilters(true);
}

void VersionSelectionWidget::keyPressEvent(QKeyEvent *e) {
    // if (e->key() == Qt::Key_Return) {
    //     onCreateButtonClicked();
    // }
}

void VersionSelectionWidget::applyChanges(const std::shared_ptr<core::Instance> &instance) {
    const QString versionId = currentVersionId();
    if (versionId.isEmpty()) {
        return;
    }

    instance->setVersion(versionId.toStdString());
}
