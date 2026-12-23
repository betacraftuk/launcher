#include "MSAccountPrompt.hpp"

#include <QClipboard>
#include <QCloseEvent>
#include <QPointer>
#include <QTimer>
#include <qtconcurrentrun.h>

#include "../../i18n/i18n.hpp"
#include "../../theme/icons/Icons.hpp"
#include "Logger.hpp"
#include "account/AccountList.hpp"
#include "account/MicrosoftAuth.hpp"
#include "ui_MSAccountPrompt.h"

MSAccountPrompt::MSAccountPrompt(QWidget *parent) :
    BaseSettingsWidget{"accounts.prompt.microsoft", parent}, _ui{new Ui::MSAccountPrompt}, _countdownTimer{new QTimer(this)} {
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(translate("title"));
    resize(460, 270);
    setMinimumSize(460, 270);

    setWindowModality(Qt::ApplicationModal);

    _layout->setSpacing(4);
    _layout->setContentsMargins(0, 0, 0, 0);

    auto *form = new QWidget(this);
    setupForm(_ui, form);
    _layout->addWidget(form);

    _ui->microsoftLink->setText("<a "
                                "href=\"https://www.microsoft.com/link\">https://"
                                "www.microsoft.com/link</a>");
    _ui->statusText->setText(translate("status.requesting_code"));

    _countdownTimer->setInterval(1000);

    connect(&_watcher, SIGNAL(finished()), this, SLOT(onFinished()));
    connect(_ui->copyButton, SIGNAL(clicked(bool)), this, SLOT(onCopyClicked()));
    connect(_countdownTimer, SIGNAL(timeout()), this, SLOT(updateCountdown()));
}

MSAccountPrompt::~MSAccountPrompt() {
    delete _ui;
}

void MSAccountPrompt::showEvent(QShowEvent *event) {
    QWidget::showEvent(event);

    if (!_authenticationStarted) {
        QTimer::singleShot(0, this, SLOT(authenticate()));
    }
}

void MSAccountPrompt::closeEvent(QCloseEvent *event) {
    if (_watcher.isRunning()) {
        _cancel.store(true);
        _countdownTimer->stop();
        _ui->statusText->setText(translate("status.canceling"));
        setEnabled(false);
        event->ignore();
        return;
    }

    QWidget::closeEvent(event);
}

void MSAccountPrompt::authenticate() {
    if (_authenticationStarted) {
        return;
    }

    _authenticationStarted = true;
    _cancel.store(false);
    _ui->statusText->setText(translate("status.requesting_code"));

    auto response = core::MicrosoftAuth::device();
    if (!response.error.empty()) {
        finishWithError(response.error);
        return;
    }

    _ui->code->setText(QString::fromStdString(response.user_code));
    _secondsRemaining = response.expires_in;

    if (_secondsRemaining > 0) {
        _ui->loginProgress->setRange(0, response.expires_in);
        _ui->loginProgress->setValue(_secondsRemaining);
        _ui->timeRemainingText->setText(translate("time_remaining").arg(formatRemainingTime()));
        _countdownTimer->start();
    } else {
        _ui->loginProgress->setRange(0, 0);
        _ui->timeRemainingText->clear();
    }

    setStage(core::MicrosoftAuth::Stage::WaitingForUser);

    const QPointer prompt(this);
    const core::MicrosoftAuth::StageCallback stageCallback = [prompt](core::MicrosoftAuth::Stage stage) {
        if (prompt == nullptr) {
            return;
        }

        QMetaObject::invokeMethod(
            prompt,
            [prompt, stage]() {
                if (prompt != nullptr) {
                    prompt->setStage(stage);
                }
            },
            Qt::QueuedConnection);
    };

    const QFuture<std::shared_ptr<core::AuthResult>> future = QtConcurrent::run([response, this, stageCallback]() {
        try {
            return core::MicrosoftAuth::handleDeviceFlow(response, &_cancel, stageCallback);
        } catch (const std::exception &e) {
            core::Logger::log("auth", "Unhandled login exception: %", {e.what()});
            return std::make_shared<core::AuthResult>(nullptr, std::string(e.what()));
        }
    });
    _watcher.setFuture(future);
}

void MSAccountPrompt::onFinished() {
    _countdownTimer->stop();

    if (_cancel.load()) {
        emit signal_authFinished(false, "canceled");
        this->close();
        return;
    }

    const auto authResult = _watcher.future().result();
    if (const auto result = authResult->getMSAResult(); !result.empty()) {
        finishWithError(result);
        return;
    }

    core::AccountList::update(*authResult->getAccount());
    core::AccountList::update();

    emit signal_authFinished(true, {});
    this->close();
}

void MSAccountPrompt::finishWithError(const std::string &result) {
    _countdownTimer->stop();
    emit signal_authFinished(false, QString::fromStdString(result));
    this->close();
}

void MSAccountPrompt::onCopyClicked() const {
    QClipboard *clipboard = QApplication::clipboard();
    clipboard->setText(_ui->code->text());
}

void MSAccountPrompt::updateCountdown() {
    if (_secondsRemaining > 0) {
        --_secondsRemaining;
    }

    _ui->loginProgress->setValue(_secondsRemaining);
    _ui->timeRemainingText->setText(translate("time_remaining").arg(formatRemainingTime()));

    if (_secondsRemaining <= 0) {
        _countdownTimer->stop();
        _ui->statusText->setText(translate("status.expired"));
    }
}

void MSAccountPrompt::setStage(core::MicrosoftAuth::Stage stage) {
    switch (stage) {
        case core::MicrosoftAuth::Stage::WaitingForUser:
            _ui->statusText->setText(translate("status.waiting_for_user"));
            if (_secondsRemaining > 0 && !_countdownTimer->isActive()) {
                _countdownTimer->start();
            }
            break;
        case core::MicrosoftAuth::Stage::AuthenticatingMicrosoft:
            _ui->statusText->setText(translate("status.authenticating_microsoft"));
            _countdownTimer->stop();
            _ui->loginProgress->setRange(0, 0);
            _ui->timeRemainingText->clear();
            break;
        case core::MicrosoftAuth::Stage::AuthenticatingXboxLive: _ui->statusText->setText(translate("status.authenticating_xbox_live")); break;
        case core::MicrosoftAuth::Stage::AuthenticatingMinecraft: _ui->statusText->setText(translate("status.authenticating_minecraft")); break;
        case core::MicrosoftAuth::Stage::FetchingXboxProfile: _ui->statusText->setText(translate("status.fetching_xbox_profile")); break;
        case core::MicrosoftAuth::Stage::FetchingMinecraftProfile:
            _ui->statusText->setText(translate("status.fetching_minecraft_profile"));
            break;
        case core::MicrosoftAuth::Stage::Complete:
            _ui->statusText->setText(translate("status.complete"));
            _ui->loginProgress->setRange(0, 1);
            _ui->loginProgress->setValue(1);
            break;
    }
}

QString MSAccountPrompt::formatRemainingTime() const {
    const int minutes = _secondsRemaining / 60;
    const int seconds = _secondsRemaining % 60;
    return QString("%1:%2").arg(minutes).arg(seconds, 2, 10, QLatin1Char('0'));
}
