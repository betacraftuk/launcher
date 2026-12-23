#pragma once
#include <QMargins>
#include <QPointer>
#include <QProgressBar>
#include <QWidget>

#include "widget/AboutWidget.hpp"
#include "widget/BottomWidget.hpp"
#include "widget/ChangelogWidget.hpp"
#include "widget/OfflinePopupWidget.hpp"
#include "widget/SupportPopupWidget.hpp"
#include "widget/instances/InstancesViewWidget.hpp"
#include "widget/serverlist/ServerListWidget.hpp"
#include "widget/settings/SettingsWidget.hpp"

class MainWindow final : public QWidget {
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    void onStartup();
    void runOnUiThread(const std::function<void()> &func);
    static void raiseJavaManager();
    static void repopulateJavaManager();
    static void processAccountRefreshFailForUsername(const std::string &key, const std::string &username);
    static BottomWidget *getBottomWidget() { return _bottomWidget; }

    bool eventFilter(QObject *obj, QEvent *event) override;

private:
    QGridLayout *_mainLayout;
    static BottomWidget *_bottomWidget;
    static QTabWidget *_menu;
    InstancesViewWidget *_instanceViewWidget;
    static SettingsWidget *_settingsWidget;
    ChangelogWidget *_changelogWidget;
    AboutWidget *_aboutWidget;
    ServerListWidget *_serverListWidget;
    OfflinePopupWidget *_offlinePopup;
    SupportPopupWidget *_supportPopup;
    QPointer<QWidget> _reservedPopupTab;
    QMargins _reservedPopupMargins;
    QProgressBar *_progressBar;

    void initMenu();
    void initMainLayout();
    void initWindow();
    void checkOnlineStatus(bool online) const;
    void changeEvent(QEvent *) override;
    void resizeEvent(QResizeEvent *event) override;
    void updatePopupPosition();
    void onJoinServer(const QString &address, const QString &version, const QString &pvn);
    static QString bytesToHuman(uint64_t bytes);
private slots:
    void onTabChanged(int index);
    void onRecommendedJavaDownloadProgress(long long bytesDownloaded, long long bytesTotal);
    void onProgressUpdate();
    void onGameClosed(const std::string &instancePath);
};
