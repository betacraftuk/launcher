#include "GameRunner.hpp"

#include <QApplication>
#include <QDir>
#include <QPointer>
#include <qfuture.h>
#include <qprocess.h>
#include <qtconcurrentrun.h>

#include <exception>

#include "../MainWindow.hpp"
#include "component/ComponentList.hpp"
#include "../i18n/i18n.hpp"
#include "../widget/MessageDialog.hpp"
#include "DiscordPresence.hpp"
#include "GameProcessTask.hpp"
#include "Logger.hpp"
#include "account/AccountList.hpp"
#include "java/JavaList.hpp"
#include "util/StringUtils.hpp"
#include "version/Version.hpp"

std::set<std::string> GameRunner::_runningInstances;
std::map<std::string, GameRunner *> GameRunner::_runners;
std::map<std::string, QString> GameRunner::_liveLogs;

GameRunner::GameRunner(const std::shared_ptr<core::Instance> &instance) {
    this->instance = instance;
    connect(&_accountRefreshWatcher, &QFutureWatcher<AccountRefreshResult>::finished, this, &GameRunner::onAccountRefreshFinished);
    connect(&_recommendedJavaWatcher, &QFutureWatcher<RecommendedJavaResult>::finished, this, &GameRunner::onRecommendedJavaCheckFinished);
    _recommendedJavaProgressTimer.setInterval(100);
    connect(&_recommendedJavaProgressTimer, &QTimer::timeout, this, &GameRunner::onRecommendedJavaDownloadProgressTick);
    connect(&_watcher, &QFutureWatcher<std::vector<std::string>>::finished, this, &GameRunner::instanceReadyToLaunch);
}

GameRunner::~GameRunner() {
    if (_accountRefreshDialog != nullptr) {
        _accountRefreshDialog->finish();
    }

    const auto runner = _runners.find(instance->getPath());
    if (runner != _runners.end() && runner->second == this) {
        _runners.erase(runner);
    }
}

bool GameRunner::isInstanceRunning(const std::string &instancePath) {
    return _runningInstances.count(instancePath) != 0;
}

void GameRunner::killInstance(const std::string &instancePath) {
    const auto runner = _runners.find(instancePath);
    if (runner == _runners.end()) {
        return;
    }

    runner->second->_killRequested = true;
    emit runner->second->signal_killRequested();
}

QString GameRunner::getInstanceLiveLog(const std::string &instancePath) {
    const auto log = _liveLogs.find(instancePath);
    return log == _liveLogs.end() ? QString() : log->second;
}

QString GameRunner::sanitizeSensitiveText(const QString& text) {
    auto sanitized = text.toStdString();
    for (const auto &token : core::AccountList::forbidden_access_tokens) {
        stringutils::replace(sanitized, token, "[access token]");
    }
    for (const auto &uuid : core::AccountList::forbidden_profile_ids) {
        stringutils::replace(sanitized, uuid, "[profile id]");
    }

    auto result = QString::fromStdString(sanitized);
    const auto homePath = QDir::homePath();
    if (!homePath.isEmpty() && homePath != "/") {
        result.replace(homePath, "[user dir]");
        result.replace(QDir::toNativeSeparators(homePath), "[user dir]");
    }
    return result;
}

QString GameRunner::formatLaunchLogHeader(const QString &javaPath, const QStringList &args) {
    QStringList lines;
    lines << "[Launcher] Java: " + sanitizeSensitiveText(javaPath);

    QStringList sanitizedArgs;
    sanitizedArgs.reserve(args.size());
    for (const QString &arg : args) {
        sanitizedArgs << sanitizeSensitiveText(arg);
    }
    lines << "[Launcher] Arguments: " + sanitizedArgs.join(' ');

    return lines.join('\n') + "\n\n";
}

bool GameRunner::refreshAccount() {
    const auto account = core::AccountList::getOrSelected(instance->getAccountId());
    if (account == nullptr) {
        return true;
    }

    if (account->getType() != core::Account::Type::MICROSOFT) {
        return true;
    }

    if (!account->shouldRefresh()) {
        return true;
    }

    const auto username = account->getUsername();
    const auto uuid = account->getUuid();
    const auto refreshToken = account->getRefreshToken();

    core::Logger::log("auth", "Refreshing account % before launch", {username});

    _accountRefreshDialog = new AccountRefreshDialog(QApplication::activeWindow());
    _accountRefreshDialog->setAttribute(Qt::WA_DeleteOnClose);
    _accountRefreshDialog->setAccount(uuid, username);
    _accountRefreshDialog->show();

    const QPointer<AccountRefreshDialog> dialog(_accountRefreshDialog);
    const core::MicrosoftAuth::StageCallback stageCallback = [dialog](core::MicrosoftAuth::Stage stage) {
        if (dialog == nullptr) {
            return;
        }

        QMetaObject::invokeMethod(
            dialog,
            [dialog, stage]() {
                if (dialog != nullptr) {
                    dialog->setStage(stage);
                }
            },
            Qt::QueuedConnection);
    };

    const auto future = QtConcurrent::run([uuid, username, refreshToken, stageCallback] {
        AccountRefreshResult result;
        result.uuid = uuid;
        result.username = username;

        try {
            const auto msAuth = core::MicrosoftAuth(refreshToken);
            const auto refreshResult = msAuth.authenticate(stageCallback);
            result.account = refreshResult->getAccount();
            result.error = refreshResult->getMSAResult();
        } catch (const std::exception &e) {
            core::Logger::log("auth", "Unhandled account refresh exception: %", {e.what()});
            result.error = "temporarily_unavailable";
        }

        return result;
    });
    _accountRefreshWatcher.setFuture(future);
    return false;
}

bool GameRunner::recommendedJavaCheck() {
    const auto version = core::Version(instance->getVersion());
    const auto recommendedMajorJava =
        core::ComponentList::getRecommendedJava(instance, "", instance->getLoaderUid(), version.getRecommendedMajorJava());
    auto recommendedJavaVersion = core::JavaList::getDefault(recommendedMajorJava);
    auto selectedJava = instance->getJava();

    if ((selectedJava == nullptr || instance->usesDefaultJava()) && recommendedJavaVersion == nullptr) {
        const auto matchingOS = core::JavaRepo::getJavaRepoMatchingOS();
        for (const core::JavaRepo &repo : matchingOS) {
            if (repo.getMajorVersion() == recommendedMajorJava) {
                core::JavaRepo::bytesDownloaded.store(-1);
                core::JavaRepo::bytesTotal.store(-1);
                core::JavaRepo::downloadCanceled.store(false);

                const auto future = QtConcurrent::run([repo, recommendedMajorJava] {
                    RecommendedJavaResult result;
                    result.javaDefault = recommendedMajorJava;
                    result.fullVersion = repo.getFullVersion();
                    result.vendor = repo.getVendor();
                    result.path = repo.download();
                    return result;
                });
                _recommendedJavaWatcher.setFuture(future);
                _recommendedJavaProgressTimer.start();
                onRecommendedJavaDownloadProgressTick();
                return false;
            }
        }
    }

    return true;
}

void GameRunner::launch() {
    emit signal_status(std::string("launch_stages.preparing"));
    if (!recommendedJavaCheck()) {
        return;
    }

    continueLaunchAfterJavaCheck();
}

void GameRunner::continueLaunchAfterJavaCheck() {
    if (refreshAccount()) {
        prepareRunCommand();
    }
}

void GameRunner::prepareRunCommand() {
    const auto future = QtConcurrent::run([instance = this->instance, ip = this->ip, port = this->port] {
        try {
            return core::Game::prepareRunCommand(instance, ip, port);
        } catch (const std::exception &e) {
            core::Logger::log("game", "Unhandled launch exception: %", {e.what()});
            return std::vector<std::string>{"unhandled launch exception: " + std::string(e.what())};
        } catch (...) {
            core::Logger::log("game", "Unhandled unknown launch exception");
            return std::vector<std::string>{"unhandled unknown launch exception"};
        }
    });
    _watcher.setFuture(future);

    emit signal_status(std::string("launch_stages.downloading"));

    qDebug() << "Launched.";

    // _progressBar->setVisible(1);
    // _progressBar->setFormat(bc_translate("running_game_reading_version_file"));
    //
    // _gameProgressTimer->start(100);
}

void GameRunner::onAccountRefreshFinished() {
    if (_accountRefreshDialog != nullptr) {
        _accountRefreshDialog->finish();
    }

    const auto result = _accountRefreshWatcher.future().result();
    if (result.error.empty()) {
        if (result.account != nullptr) {
            core::AccountList::update(*result.account);
            core::AccountList::update();
        }
        prepareRunCommand();
        return;
    }

    if (result.error == "offline") {
        prepareRunCommand();
        return;
    }

    if (result.error == "temporarily_unavailable") {
        MainWindow::processAccountRefreshFailForUsername("unavailable", result.username);
        prepareRunCommand();
        return;
    }

    emit signal_status(std::string("launch_stages.failed"));
    core::Logger::log("auth", "Removing account % (failed refresh): %", {result.username, result.error});
    core::AccountList::remove(result.uuid);
    core::AccountList::update();

    if (result.error == "invalid_grant") {
        MainWindow::processAccountRefreshFailForUsername("refresh", result.username);
    } else {
        MainWindow::processAccountRefreshFailForUsername("unknown", result.error);
    }

    emit signal_gameFinished(instance->getPath(), false);
    emit signal_done();
}

void GameRunner::onRecommendedJavaCheckFinished() {
    _recommendedJavaProgressTimer.stop();
    core::JavaRepo::downloadCanceled.store(false);

    const auto result = _recommendedJavaWatcher.future().result();
    const auto java = result.path.empty() ? nullptr : core::JavaList::add(result.path);
    if (java == nullptr) {
        emit signal_status(std::string("launch_stages.failed"));

        MessageDialog::warning(i18n::translate("launching.java_download_fail")
            .arg(QString::fromStdString(result.fullVersion), QString::fromStdString(result.vendor), QString::fromStdString(instance->getVersion())));

        emit signal_gameFinished(instance->getPath(), false);
        emit signal_done();
        return;
    }

    core::JavaList::setDefault(result.javaDefault, *java);
    core::JavaList::update();
    MainWindow::repopulateJavaManager();

    continueLaunchAfterJavaCheck();
}

void GameRunner::onRecommendedJavaDownloadProgressTick() {
    emit signal_recommendedJavaDownloadProgress(core::JavaRepo::bytesDownloaded.load(), core::JavaRepo::bytesTotal.load());
}

void GameRunner::instanceReadyToLaunch() {
    qDebug() << "Received signal.";
    emit signal_status(std::string("launch_stages.launching"));
    if (!_watcher.isCanceled()) {
        const auto cmdArgs = _watcher.future().result();

        if (cmdArgs.size() == 1) {
            const auto &error = cmdArgs.at(0);
            core::Logger::log("game", "Failed to launch: " + error);
            emit signal_status(std::string("launch_stages.failed"));

            MessageDialog::warning(i18n::translate("launching.fail").arg(QString::fromStdString(error)));
            emit signal_gameFinished(instance->getPath(), false);
            emit signal_done();
            return;
        }

        emit signal_done();

        const QString javaPath = QString::fromStdString(cmdArgs.at(0));
        QStringList args;

        for (int i = 1; i < cmdArgs.size(); ++i) {
            args << QString::fromStdString(cmdArgs[i]);
        }

        _launchJavaPath = javaPath;
        _launchArgs = args;

        qDebug() << "Launching process...";

        const auto gameProcessTask = new GameProcessTask(QString::fromStdString(this->instance->getDirectory()),
            QString::fromStdString(this->instance->getGameDirectory()), javaPath, args);
        connect(gameProcessTask, SIGNAL(signal_gameStarted()), this, SLOT(onGameStarted()));
        connect(gameProcessTask, SIGNAL(signal_gameStartFailed(QString)), this, SLOT(onGameStartFailed(QString)));
        connect(gameProcessTask, SIGNAL(signal_gameOutput(QString)), this, SLOT(onGameOutput(QString)));
        connect(gameProcessTask, SIGNAL(signal_gameFinished(int)), this, SLOT(onGameFinished(int)));
        connect(gameProcessTask, SIGNAL(signal_taskFinished()), gameProcessTask, SLOT(deleteLater()));
        this->_gameTimeTracker = new GameTimeTracker(this->instance);
        connect(this, &GameRunner::signal_killRequested, gameProcessTask, &GameProcessTask::kill);
        _runners[instance->getPath()] = this;

        QThreadPool::globalInstance()->start(gameProcessTask);

        qDebug() << "Process launched.";
    } else {
        core::Logger::log("game", "Launch cancelled");
        emit signal_status(std::string("launch_stages.failed"));
        emit signal_gameFinished(instance->getPath(), false);
        emit signal_done();
    }
}

void GameRunner::onGameStarted() {
    _runningInstances.insert(instance->getPath());
    _liveLogs[instance->getPath()] = formatLaunchLogHeader(_launchJavaPath, _launchArgs);
    this->_gameTimeTracker->start();

    const auto server = ip.empty() || port.empty() || port == "25565" ? ip : ip + ":" + port;
    DiscordPresence::gameStarted(instance, server, core::AccountList::getOrSelected(instance->getAccountId()));

    emit signal_gameStarted(instance->getPath());
}

void GameRunner::onGameStartFailed(QString error) {
    emit signal_status(std::string("launch_stages.failed"));

    MessageDialog::warning(i18n::translate("launching.fail").arg(error));

    emit signal_gameFinished(instance->getPath(), false);
}

void GameRunner::onGameOutput(QString output) {
    _liveLogs[instance->getPath()].append(output);
}

void GameRunner::onGameFinished(const int exitCode) {
    _runningInstances.erase(instance->getPath());
    _liveLogs[instance->getPath()].append(QString("\n[Launcher] Process exited with code %1\n").arg(exitCode));
    this->_gameTimeTracker->finish();
    DiscordPresence::gameFinished(instance->getPath());
    emit signal_gameFinished(instance->getPath(), exitCode != 0 && !_killRequested);
}
