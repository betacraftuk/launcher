#pragma once
#include <QFutureWatcher>
#include <QPointer>
#include <QString>
#include <QTimer>
#include <map>
#include <set>
#include <string>

#include "../widget/settings/AccountRefreshDialog.hpp"
#include "GameTimeTracker.hpp"
#include "account/Account.hpp"
#include "account/MicrosoftAuth.hpp"
#include "instance/Instance.hpp"
#include "java/JavaList.hpp"

class GameRunner final : public QObject {
    Q_OBJECT
public:
    explicit GameRunner(const std::shared_ptr<core::Instance> &instance);
    ~GameRunner() override;

    void launch();
    static bool isInstanceRunning(const std::string &instancePath);
    static void killInstance(const std::string &instancePath);
    static QString getInstanceLiveLog(const std::string &instancePath);
    static QString sanitizeSensitiveText(const QString &text);
    void setIP(const std::string &newIP) { this->ip = newIP; }
    void setPort(const std::string &newPort) { this->port = newPort; }
signals:
    void signal_status(std::string status);
    void signal_recommendedJavaDownloadProgress(long long bytesDownloaded, long long bytesTotal);
    void signal_done();
    void signal_gameStarted(std::string instancePath);
    void signal_gameFinished(std::string instancePath, bool crashed);
    void signal_killRequested();
public slots:
    void onGameStarted();
    void onGameStartFailed(QString error);
    void onGameOutput(QString output);
    void onGameFinished(int exitCode);

private:
    struct AccountRefreshResult {
        std::string uuid;
        std::string username;
        std::string error;
        std::shared_ptr<core::Account> account;
    };

    struct RecommendedJavaResult {
        core::JavaDefault javaDefault = core::JAVA_8;
        std::string path;
        std::string fullVersion;
        std::string vendor;
    };

    static QString formatLaunchLogHeader(const QString &javaPath, const QStringList &args);

    std::string ip;
    std::string port;
    std::shared_ptr<core::Instance> instance;
    QFutureWatcher<std::vector<std::string>> _watcher;
    QFutureWatcher<AccountRefreshResult> _accountRefreshWatcher;
    QPointer<AccountRefreshDialog> _accountRefreshDialog;
    QFutureWatcher<RecommendedJavaResult> _recommendedJavaWatcher;
    QTimer _recommendedJavaProgressTimer;
    static std::set<std::string> _runningInstances;
    static std::map<std::string, GameRunner *> _runners;
    static std::map<std::string, QString> _liveLogs;
    bool _killRequested = false;
    QString _launchJavaPath;
    QStringList _launchArgs;

    GameTimeTracker *_gameTimeTracker = nullptr;

    bool refreshAccount();
    void continueLaunchAfterJavaCheck();
    void prepareRunCommand();
    void onAccountRefreshFinished();
    bool recommendedJavaCheck();
    void onRecommendedJavaCheckFinished();
    void onRecommendedJavaDownloadProgressTick();
    void instanceReadyToLaunch();
};
