#pragma once

#include <QFutureWatcher>
#include <QTimer>
#include <atomic>

#include "BaseSettingsWidget.hpp"
#include "account/AuthResult.hpp"
#include "account/MicrosoftAuth.hpp"

namespace Ui {
class MSAccountPrompt;
}

class MSAccountPrompt final : public BaseSettingsWidget {
    Q_OBJECT
public:
    explicit MSAccountPrompt(QWidget *parent = nullptr);
    ~MSAccountPrompt() override;
public slots:
    void authenticate();

protected:
    void showEvent(QShowEvent *event) override;
    void closeEvent(QCloseEvent *event) override;
signals:
    void signal_authFinished(bool success, const QString &message);
private slots:
    void onFinished();
    void finishWithError(const std::string &result);
    void onCopyClicked() const;
    void updateCountdown();

private:
    void setStage(core::MicrosoftAuth::Stage stage);
    QString formatRemainingTime() const;

    Ui::MSAccountPrompt *_ui;
    QTimer *_countdownTimer;
    QFutureWatcher<std::shared_ptr<core::AuthResult>> _watcher;
    int _secondsRemaining = 0;
    std::atomic_bool _cancel{false};
    bool _authenticationStarted = false;
};
