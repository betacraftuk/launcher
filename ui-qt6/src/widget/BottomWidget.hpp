#pragma once
#include <QWidget>
#include <map>
#include <set>
#include <string>

#include "account/Account.hpp"
#include "account/MicrosoftAuth.hpp"
#include "instance/Instance.hpp"

namespace Ui {
class BottomWidget;
}

class BottomWidget final : public QWidget {
    Q_OBJECT

public:
    enum class RunState { Idle, Launching, Running };

    explicit BottomWidget(QWidget *parent = nullptr);
    ~BottomWidget() override;

    [[nodiscard]] RunState getRunState(const std::string &instancePath) const;
    [[nodiscard]] int getDownloadProgress(const std::string &instancePath) const;
    [[nodiscard]] bool hasCrashed(const std::string &instancePath) const;
    void clearCrashed(const std::string &instancePath);
    void setGameDownloadProgress(int percentage);
    void launch(const std::shared_ptr<core::Instance> &instance, const std::string &address = "");
    void requestKill(QWidget *parent, const std::string &instancePath);
    bool eventFilter(QObject *watched, QEvent *event) override;

    static std::shared_ptr<core::Account> getAccount(const std::shared_ptr<core::Instance> &instance);
    static QString secondsToHuman(uint64_t duration);
    static QColor killColor();
    static constexpr int InstanceIconSize = 64;
    static constexpr int AccountIconSize = 16;
    static QPalette killPalette();

protected:
    void changeEvent(QEvent *event) override;

signals:
    void signal_runStateChanged(std::string instancePath);
    void signal_launchDone();
    void signal_recommendedJavaDownloadProgress(long long bytesDownloaded, long long bytesTotal);
    void signal_gameStarted(std::string instancePath);
    void signal_gameClosed(std::string instancePath);
public slots:
    void onInstanceSelected();
    void onGroupSelected(const std::string &uid);
    void onAccountSelected(const std::shared_ptr<core::Account> &account);
    void onPlayClicked(const std::string &address);
    void onPlayClicked();
    void onLaunchDone();
    void onGameFinished(const std::string &instancePath, bool crashed);

private:
    struct InstanceRunState {
        RunState phase;
        std::string status;
        int progress = -1;
        bool killRequested = false;
    };

    void onGameStarted(const std::string &instancePath);
    void onLaunchStatus(const std::string &instancePath, const std::string &status);
    void setDownloadProgress(const std::string &instancePath, int percentage);
    void updatePlayButton();
    void updateIcons();
    void setInstanceCentered(bool centered);

    Ui::BottomWidget *_ui;

    std::map<std::string, InstanceRunState> _instanceRunStates;
    std::set<std::string> _crashedInstances;
    bool _selectedInstanceCanLaunch = false;
};
