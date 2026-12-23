#include "ServerListWidget.hpp"

#include <QPainter>
#include <QScrollBar>
#include <QSet>
#include <QTimer>
#include <algorithm>
#include <QtConcurrent/qtconcurrentrun.h>

#include "../../i18n/UiTranslator.hpp"
#include "../../i18n/i18n.hpp"
#include "../../theme/icons/Icons.hpp"
#include "../Tooltip.hpp"
#include "AddLocalServerWidget.hpp"
#include "ServerEntryWidget.hpp"
#include "server/ServerListLocal.hpp"
#include "ui_ServerListWidget.h"
#include "version/VersionList.hpp"

static const QStringList CATEGORY_KEYS = {"All", "Classic", "Indev", "Infdev", "Alpha", "Beta", "Release"};

ServerListWidget::ServerListWidget(QWidget *parent) :
    TabWidget(parent), _tooltipController(new Tooltip::Controller(this, [this] { return activated(); })) {
    _watcher = new QFutureWatcher<std::vector<core::ServerListBetacraft::Server>>(this);
    connect(_watcher, SIGNAL(finished()), this, SLOT(onServersFetched()));

    auto *ui = new Ui::ServerListWidget;
    UiTranslator::setup(ui, this, "server_list.");
    _ui = ui;

    buildFilterBar();
    buildScrollArea();

    _tooltipController->addAboveButton(_refreshButton, i18n::translate("server_list.tooltip.refresh"));
    _tooltipController->addAboveButton(_addServerButton, i18n::translate("server_list.tooltip.add_server"));
    _tooltipController->addAboveArea(this, [this](const QPoint &mouseGlobalPos, QString *text, QRect *targetRect) {
        auto children = findChildren<ServerEntryWidget *>();
        return std::any_of(children.begin(), children.end(), [mouseGlobalPos, text, targetRect](const ServerEntryWidget *entry) {
            return entry->isVisible() && entry->tooltipAt(mouseGlobalPos, text, targetRect);
        });
    });

    _refreshStyleTimer = new QTimer(this);
    _refreshStyleTimer->setInterval(60000);
    connect(_refreshStyleTimer, SIGNAL(timeout()), this, SLOT(updateRefreshButtonStyle()));
    _refreshStyleTimer->start();
}

ServerListWidget::~ServerListWidget() {
    delete _ui;
}

void ServerListWidget::buildFilterBar() {
    _ui->searchEdit->setClearButtonEnabled(true);
    _searchAction = _ui->searchEdit->addAction(Icons::getIcon("magnifying-glass"), QLineEdit::LeadingPosition);

    for (const auto &key : CATEGORY_KEYS) {
        _ui->categoryCombo->addItem(i18n::translate("server_list.filter.category." + key.toLower().toStdString()), key);
    }

    _ui->versionCombo->addItem(i18n::translate("server_list.filter.version_all"), QString("All"));

    _refreshButton = new FlatButton("arrow-rotate-right", this);
    _refreshButton->setEnabled(false);
    runRefreshEnableTimer();

    _addServerButton = new FlatButton("plus", this);

    _ui->filterLayout->addWidget(_refreshButton);
    _ui->filterLayout->addWidget(_addServerButton);

    connect(_ui->searchEdit, SIGNAL(textChanged(QString)), this, SLOT(onFilterChanged()));
    connect(_ui->categoryCombo, SIGNAL(currentIndexChanged(int)), this, SLOT(onCategoryChanged()));
    connect(_ui->versionCombo, SIGNAL(currentIndexChanged(int)), this, SLOT(onFilterChanged()));
    connect(_refreshButton, SIGNAL(clicked(bool)), this, SLOT(onRefreshClicked()));
    connect(_addServerButton, SIGNAL(clicked(bool)), this, SLOT(onAddServerClicked()));
}

void ServerListWidget::runRefreshEnableTimer() {
    QTimer::singleShot(120000, this, SLOT(onRefreshEnableTimeout()));
}

void ServerListWidget::onRefreshEnableTimeout() {
    _refreshButton->setEnabled(true);
    updateRefreshButtonStyle();
}

void ServerListWidget::onRefreshClicked() {
    _refreshButton->setEnabled(false);
    refreshServerList();
    runRefreshEnableTimer();
}

void ServerListWidget::onAddServerClicked() {
    auto *dlg = new AddLocalServerWidget(this);
    connect(dlg, SIGNAL(signal_serverAdded()), this, SLOT(onServerAdded()));
    dlg->show();
}

static void clearLayout(QLayout *layout) {
    while (QLayoutItem *item = layout->takeAt(0)) {
        if (QWidget *w = item->widget()) {
            if (!qobject_cast<ServerEntryWidget *>(w)) {
                w->deleteLater();
            }
        }
        delete item;
    }
}

static QWidget *makeSectionSeparator(QWidget *parent) {
    auto *sep = new QWidget(parent);
    sep->setFixedHeight(2);
    sep->setStyleSheet("background: rgba(128,128,128,50);");
    sep->setProperty("sectionSeparator", true);
    return sep;
}

void ServerListWidget::updateAppearance() const {
    _searchAction->setIcon(Icons::getIcon("magnifying-glass"));

    const QPalette &pal = QApplication::palette();
    const QColor color = pal.color(QPalette::Base);
    _ui->scrollArea->setStyleSheet(
        QString("QScrollArea { background: rgba(%1,%2,%3,%4); }").arg(color.red()).arg(color.green()).arg(color.blue()).arg(color.alpha()));
    _ui->scrollContent->setStyleSheet(QString("ServerListScrollArea { background: rgba(%1,%2,%3,%4); }")
            .arg(color.red())
            .arg(color.green())
            .arg(color.blue())
            .arg(color.alpha()));

    updateFavoritesHeaderIcon();
}

void ServerListWidget::buildScrollArea() {
    _ui->favoritesHeader->setIconSize(QSize(favoritesArrowSize + favoritesArrowTextGap, favoritesArrowSize));
    updateAppearance();

    connect(_ui->favoritesHeader, SIGNAL(clicked(bool)), this, SLOT(onFavoritesHeaderClicked()));
}

void ServerListWidget::onFavoritesHeaderClicked() {
    _favoritesExpanded = !_favoritesExpanded;
    _ui->favoritesContainer->setVisible(_favoritesExpanded);
    _ui->favoritesSeparator->setVisible(_favoritesExpanded);
    updateFavoritesHeaderIcon();
    core::ServerListLocal::setGroupCollapsed("Favorites", !_favoritesExpanded);
}

void ServerListWidget::onFavoriteToggled(const QString &address, bool favorited) {
    core::ServerListLocal::setFavorited(address.toStdString(), favorited);
    rebuildList();
}

void ServerListWidget::onEditRequested(const QString &address) {
    const auto servers = core::ServerListLocal::getAll();
    const auto it = std::find_if(
        servers.begin(), servers.end(), [&](const core::ServerLocal &s) { return QString::fromStdString(s.address) == address; });
    if (it == servers.end()) {
        return;
    }

    auto *dlg = new AddLocalServerWidget(this);
    dlg->prefill(*it);
    connect(dlg, SIGNAL(signal_serverAdded()), this, SLOT(onServerAdded()));
    dlg->show();
}

void ServerListWidget::onRemoveRequested(const QString &address) {
    core::ServerListLocal::remove(address.toStdString());
    if (auto *entry = _entryCache.take(address)) {
        entry->deleteLater();
    }
    rebuildList();
}

void ServerListWidget::onUnsetInstanceRequested(const QString &address) {
    core::ServerListLocal::unsetInstanceForServer(address.toStdString());
    rebuildList();
}

void ServerListWidget::updateFavoritesHeaderIcon() const {
    const QSize arrowSize(favoritesArrowSize, favoritesArrowSize);
    const QIcon arrow = Icons::getBranchIcon(_ui->favoritesHeader, arrowSize, _favoritesExpanded);

    const qreal dpr = devicePixelRatioF();
    QPixmap pixmap(_ui->favoritesHeader->iconSize() * dpr);
    pixmap.setDevicePixelRatio(dpr);
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    arrow.paint(&painter, QRect(QPoint(0, 0), arrowSize));
    painter.end();

    _ui->favoritesHeader->setIcon(pixmap);
}

void ServerListWidget::changeEvent(QEvent *event) {
    TabWidget::changeEvent(event);

    if ((event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange) && _searchAction != nullptr) {
        updateAppearance();
    }
}

QString ServerListWidget::phaseForVersion(const std::string &versionId) {
    if (!core::VersionList::_manifestCache) {
        return {};
    }
    const auto *snippet = core::VersionList::_manifestCache->get(versionId);
    if (!snippet) {
        return {};
    }
    return QString::fromStdString(snippet->phase);
}

QString ServerListWidget::categoryForPhase(const QString &phase) {
    if (phase == "pre-classic" || phase == "classic")
        return "Classic";
    if (phase == "indev")
        return "Indev";
    if (phase == "infdev")
        return "Infdev";
    if (phase == "alpha")
        return "Alpha";
    if (phase == "beta")
        return "Beta";
    if (phase == "post-1.0")
        return "Release";
    return {};
}

void ServerListWidget::populateCategoryVersions() {
    _ui->versionCombo->blockSignals(true);
    _ui->versionCombo->clear();
    _ui->versionCombo->addItem(i18n::translate("server_list.filter.version_all"), QString("All"));

    const QString cat = _ui->categoryCombo->currentData().toString();
    if (cat == "All" || !core::VersionList::_manifestCache) {
        _ui->versionCombo->blockSignals(false);
        return;
    }

    QStringList matchingPhases;
    if (cat == "Classic") {
        matchingPhases << "classic" << "pre-classic";
    } else if (cat == "Indev") {
        matchingPhases << "indev";
    } else if (cat == "Infdev") {
        matchingPhases << "infdev";
    } else if (cat == "Alpha") {
        matchingPhases << "alpha";
    } else if (cat == "Beta") {
        matchingPhases << "beta";
    } else if (cat == "Release") {
        matchingPhases << "post-1.0";
    }

    for (const auto &v : core::VersionList::_manifestCache->versions) {
        if (matchingPhases.contains(QString::fromStdString(v.phase))) {
            _ui->versionCombo->addItem(QString::fromStdString(v.id), QString::fromStdString(v.id));
        }
    }

    _ui->versionCombo->blockSignals(false);
}

bool ServerListWidget::passesFilter(const QString &name, const QString &version) const {
    const QString search = _ui->searchEdit->text().trimmed();
    if (!search.isEmpty() && !name.contains(search, Qt::CaseInsensitive)) {
        return false;
    }

    const QString cat = _ui->categoryCombo->currentData().toString();
    const QString specificVersion = _ui->versionCombo->currentData().toString();

    if (cat == "All") {
        return true;
    }

    if (specificVersion != "All") {
        return version.toLower() == specificVersion.toLower();
    }

    const QString phase = phaseForVersion(version.toLower().toStdString());
    const QString serverCat = categoryForPhase(phase);
    return serverCat == cat;
}

void ServerListWidget::rebuildList() {
    const int savedScroll = _ui->scrollArea->verticalScrollBar()->value();
    _tooltipController->hideAll();

    // hide and detach entry widgets (keep them alive in cache),
    // delete separators and other non-entry widgets
    const auto drainLayout = [](QVBoxLayout *layout) {
        while (QLayoutItem *item = layout->takeAt(0)) {
            if (QWidget *w = item->widget()) {
                if (qobject_cast<ServerEntryWidget *>(w)) {
                    w->hide();
                } else {
                    w->deleteLater();
                }
            }
            delete item;
        }
    };
    drainLayout(_ui->favoritesLayout);
    drainLayout(_ui->serversLayout);

    const bool fromCache = core::ServerListBetacraft::serverListFromCache;
    const std::vector<std::string> favorited = core::ServerListLocal::getFavorited();
    const auto isFav = [&](const std::string &addr) { return std::find(favorited.begin(), favorited.end(), addr) != favorited.end(); };

    bool hasFavorites = false;
    int favIndex = 0;
    int serverIndex = 0;
    QSet<QString> usedAddresses;

    // Helper to add an entry to a layout, reusing cached widget when available
    auto addEntry = [&](QVBoxLayout *layout, const ServerEntry &data) {
        ServerEntryWidget *entry = _entryCache.value(data.address, nullptr);
        if (entry) {
            entry->setFavorited(data.favorited);
        } else {
            entry = new ServerEntryWidget(data, _ui->scrollContent);
            _entryCache[data.address] = entry;
            connect(entry, SIGNAL(signal_favoriteToggled(QString, bool)), this, SLOT(onFavoriteToggled(QString, bool)));
            connect(entry, SIGNAL(signal_joinRequested(QString, QString, QString)), this, SIGNAL(signal_joinServer(QString, QString, QString)));
            connect(entry, SIGNAL(signal_editRequested(QString)), this, SLOT(onEditRequested(QString)));
            connect(entry, SIGNAL(signal_removeRequested(QString)), this, SLOT(onRemoveRequested(QString)));
            connect(entry,
                SIGNAL(signal_setInstanceRequested(QString, QString, QString)),
                this,
                SIGNAL(signal_setInstanceForServer(QString, QString, QString)));
            connect(entry, SIGNAL(signal_unsetInstanceRequested(QString)), this, SLOT(onUnsetInstanceRequested(QString)));
        }
        usedAddresses.insert(data.address);
        entry->setRowIndex(layout == _ui->favoritesLayout ? favIndex++ : serverIndex++);
        layout->addWidget(entry);
        entry->show();
    };

    // local servers
    int localNonFavCount = 0;
    for (const auto &[address, name, description, version, icon] : core::ServerListLocal::getAll()) {
        ServerEntry e;
        e.address = QString::fromStdString(address);
        e.name = QString::fromStdString(name);
        e.description = QString::fromStdString(description);
        e.gameVersion = QString::fromStdString(version);
        e.iconBase64 = QString::fromStdString(icon);
        e.isLocal = true;
        e.favorited = isFav(address);

        if (!passesFilter(e.name, e.gameVersion)) {
            continue;
        }

        if (e.favorited) {
            hasFavorites = true;
            addEntry(_ui->favoritesLayout, e);
        } else {
            addEntry(_ui->serversLayout, e);
            localNonFavCount++;
        }
    }

    // Betacraft servers
    bool sectionSepAdded = false;
    for (const auto &s : _betacraftServers) {
        ServerEntry e;
        e.address = QString::fromStdString(s.socket);
        e.name = QString::fromStdString(s.name);
        e.description = QString::fromStdString(s.description);
        e.gameVersion = QString::fromStdString(s.game_version);
        e.iconBase64 = QString::fromStdString(s.icon);
        e.pvn = QString::fromStdString(s.protocol);
        e.onlinePlayers = s.online_players;
        e.maxPlayers = s.max_players;
        e.fromCache = fromCache;
        e.favorited = isFav(s.socket);
        e.onlineMode = s.online_mode;
        e.isModded = s.isModded;
        e.showOnlineModeIndicator = true;
        for (const auto &[username] : s.players) {
            if (username.empty()) {
                continue;
            }
            e.players.push_back(QString::fromStdString(username));
        }

        if (!passesFilter(e.name, e.gameVersion)) {
            continue;
        }

        if (e.favorited) {
            hasFavorites = true;
            addEntry(_ui->favoritesLayout, e);
        } else {
            if (localNonFavCount > 0 && !sectionSepAdded) {
                _ui->serversLayout->addWidget(makeSectionSeparator(_ui->scrollContent));
                sectionSepAdded = true;
            }
            addEntry(_ui->serversLayout, e);
        }
    }

    _favoritesExpanded = !core::ServerListLocal::isGroupCollapsed("Favorites");
    updateFavoritesHeaderIcon();

    _ui->favoritesHeader->setVisible(hasFavorites);
    _ui->favoritesContainer->setVisible(hasFavorites && _favoritesExpanded);
    _ui->favoritesSeparator->setVisible(hasFavorites && _favoritesExpanded);

    // remove entries that are no longer in the list (e.g. removed local servers)
    for (auto it = _entryCache.begin(); it != _entryCache.end();) {
        if (!usedAddresses.contains(it.key())) {
            it.value()->deleteLater();
            it = _entryCache.erase(it);
        } else {
            ++it;
        }
    }

    _ui->scrollArea->verticalScrollBar()->setValue(savedScroll);
}

void ServerListWidget::clearEntryCache() {
    for (auto it = _entryCache.begin(); it != _entryCache.end(); ++it) {
        auto *entry = it.value();
        entry->hide();
        entry->deleteLater();
    }
    _entryCache.clear();
}

void ServerListWidget::refreshServerList() {
    clearEntryCache();
    _tooltipController->hideAll();
    _ui->statusLabel->show();
    _ui->statusLabel->setText(i18n::translate("server_list.status.loading"));
    _ui->favoritesHeader->hide();
    _ui->favoritesContainer->hide();
    _ui->favoritesSeparator->hide();
    clearLayout(_ui->favoritesLayout);
    clearLayout(_ui->serversLayout);

    auto future = QtConcurrent::run([]() { return core::ServerListBetacraft::getServerList(); });
    _watcher->setFuture(future);
}

void ServerListWidget::onServersFetched() {
    _betacraftServers = _watcher->result();
    _lastRefreshed = QDateTime::currentDateTime();
    _ui->statusLabel->hide();
    populateCategoryVersions();
    rebuildList();
    updateRefreshButtonStyle();
}

void ServerListWidget::updateRefreshButtonStyle() {
    const bool stale = _lastRefreshed.isValid() && _lastRefreshed.secsTo(QDateTime::currentDateTime()) > 30 * 60;
    _refreshButton->setHighlighted(stale);
}

void ServerListWidget::setActivated() {
    TabWidget::setActivated();
    updateRefreshButtonStyle();
    if (_betacraftServers.empty()) {
        refreshServerList();
    }
}

void ServerListWidget::setDeactivated() {
    TabWidget::setDeactivated();
    _tooltipController->hideAll();
}

void ServerListWidget::onCategoryChanged() {
    populateCategoryVersions();
    onFilterChanged();
}

void ServerListWidget::onFilterChanged() {
    if (!_ui->statusLabel->isHidden()) {
        return;
    }
    rebuildList();
}

void ServerListWidget::onServerAdded() {
    rebuildList();
}
