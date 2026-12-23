#pragma once

#include <QAction>
#include <QDateTime>
#include <QFutureWatcher>
#include <QMap>
#include <QTimer>
#include <QWidget>

#include "../FlatButton.hpp"
#include "../TabWidget.hpp"
#include "../Tooltip.hpp"
#include "ServerEntryWidget.hpp"
#include "server/ServerListBetacraft.hpp"

namespace Ui {
class ServerListWidget;
}

class ServerListWidget final : public TabWidget {
    Q_OBJECT
public:
    explicit ServerListWidget(QWidget *parent = nullptr);
    ~ServerListWidget() override;

    void setActivated() override;
    void setDeactivated() override;

signals:
    void signal_joinServer(QString address, QString version, QString pvn);
    void signal_setInstanceForServer(QString address, QString version, QString pvn);

protected:
    void changeEvent(QEvent *event) override;

private:
    static constexpr int favoritesArrowSize = 16;
    static constexpr int favoritesArrowTextGap = 3;

    void updateFavoritesHeaderIcon() const;
    void updateAppearance() const;

    Ui::ServerListWidget *_ui = nullptr;

    Tooltip::Controller *_tooltipController;

    QAction *_searchAction = nullptr;
    FlatButton *_refreshButton;
    FlatButton *_addServerButton;

    QDateTime _lastRefreshed;
    QTimer *_refreshStyleTimer;

    bool _favoritesExpanded = true;

    std::vector<core::ServerListBetacraft::Server> _betacraftServers;
    QMap<QString, ServerEntryWidget *> _entryCache;

    QFutureWatcher<std::vector<core::ServerListBetacraft::Server>> *_watcher;

    void buildFilterBar();
    void buildScrollArea();
    void populateCategoryVersions();
    void refreshServerList();
    void rebuildList();
    void clearEntryCache();
    void runRefreshEnableTimer();

    static QString phaseForVersion(const std::string &versionId);
    static QString categoryForPhase(const QString &phase);
    [[nodiscard]] bool passesFilter(const QString &name, const QString &version) const;

private slots:
    void onServersFetched();
    void updateRefreshButtonStyle();
    void onRefreshEnableTimeout();
    void onRefreshClicked();
    void onAddServerClicked();
    void onFavoritesHeaderClicked();
    void onFavoriteToggled(const QString &address, bool favorited);
    void onEditRequested(const QString &address);
    void onRemoveRequested(const QString &address);
    void onUnsetInstanceRequested(const QString &address);
    void onCategoryChanged();
    void onFilterChanged();
    void onServerAdded();
};
