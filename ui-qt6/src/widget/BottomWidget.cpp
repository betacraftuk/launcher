#include "BottomWidget.hpp"

#include <QPainter>
#include <qdatetime.h>

#include "../game/GameRunner.hpp"
#include "../i18n/UiTranslator.hpp"
#include "../i18n/i18n.hpp"
#include "../theme/icons/Icons.hpp"
#include "MessageDialog.hpp"
#include "account/AccountList.hpp"
#include "ui_BottomWidget.h"
#include "instance/InstanceList.hpp"
#include "util/StringUtils.hpp"

BottomWidget::BottomWidget(QWidget *parent) : QWidget{parent}, _ui{new Ui::BottomWidget} {
    UiTranslator::setup(_ui, this, "bottom_bar.");

    updateIcons();

    auto accountPolicy = _ui->accountWidget->sizePolicy();
    accountPolicy.setRetainSizeWhenHidden(true);
    _ui->accountWidget->setSizePolicy(accountPolicy);

    _ui->playButton->installEventFilter(this);

    connect(_ui->playButton, SIGNAL(clicked(bool)), this, SLOT(onPlayClicked()));
}

BottomWidget::~BottomWidget() {
    delete _ui;
}

void BottomWidget::changeEvent(QEvent *event) {
    QWidget::changeEvent(event);

    if (event->type() == QEvent::PaletteChange) {
        updateIcons();
    }
}

void BottomWidget::updateIcons() {
    _ui->iPlayTimeIcon->setPixmap(Icons::getIcon("clock").pixmap(14, 14));
}

bool BottomWidget::eventFilter(QObject *watched, QEvent *event) {
    if (watched == _ui->playButton && (event->type() == QEvent::Enter || event->type() == QEvent::Leave)) {
        updatePlayButton();
    }

    return QWidget::eventFilter(watched, event);
}

void BottomWidget::onPlayClicked() {
    const auto selected = core::InstanceList::getSelected();
    if (selected != nullptr && getRunState(selected->getPath()) == RunState::Running) {
        requestKill(window(), selected->getPath());
        return;
    }

    onPlayClicked("");
}

void BottomWidget::onPlayClicked(const std::string &address) {
    const auto selected = core::InstanceList::getSelected();
    if (selected == nullptr) {
        return;
    }
    if (!_selectedInstanceCanLaunch) {
        return;
    }

    launch(selected, address);
}

BottomWidget::RunState BottomWidget::getRunState(const std::string &instancePath) const {
    const auto state = _instanceRunStates.find(instancePath);
    return state == _instanceRunStates.end() ? RunState::Idle : state->second.phase;
}

int BottomWidget::getDownloadProgress(const std::string &instancePath) const {
    const auto state = _instanceRunStates.find(instancePath);
    return state == _instanceRunStates.end() ? -1 : state->second.progress;
}

bool BottomWidget::hasCrashed(const std::string &instancePath) const {
    return _crashedInstances.count(instancePath) != 0;
}

void BottomWidget::clearCrashed(const std::string &instancePath) {
    if (_crashedInstances.erase(instancePath) != 0) {
        emit signal_runStateChanged(instancePath);
    }
}

void BottomWidget::setGameDownloadProgress(const int percentage) {
    for (const auto &state : _instanceRunStates) {
        if (state.second.phase == RunState::Launching && state.second.status == "launch_stages.downloading") {
            setDownloadProgress(state.first, percentage);
        }
    }
}

void BottomWidget::setDownloadProgress(const std::string &instancePath, const int percentage) {
    const auto state = _instanceRunStates.find(instancePath);
    if (state == _instanceRunStates.end() || state->second.phase != RunState::Launching || state->second.progress == percentage) {
        return;
    }

    state->second.progress = percentage;
    emit signal_runStateChanged(instancePath);
}

void BottomWidget::requestKill(QWidget *parent, const std::string &instancePath) {
    const auto instance = core::InstanceList::get(instancePath);
    const auto name = instance == nullptr ? QString() : QString::fromStdString(instance->getName());
    const auto title = i18n::translate("bottom_bar.kill_dialog.title");
    if (!MessageDialog::question(parent, title, i18n::translate("bottom_bar.kill_dialog.text").arg(name))) {
        return;
    }

    if (getRunState(instancePath) == RunState::Running) {
        _instanceRunStates[instancePath].killRequested = true;
        GameRunner::killInstance(instancePath);
    }
}

void BottomWidget::launch(const std::shared_ptr<core::Instance> &instance, const std::string &address) {
    const auto instancePath = instance->getPath();
    if (_instanceRunStates.count(instancePath) != 0) {
        return;
    }

    _crashedInstances.erase(instancePath);
    _instanceRunStates[instancePath] = {RunState::Launching, "launch_stages.preparing"};
    updatePlayButton();
    emit signal_runStateChanged(instancePath);

    const auto gameRunner = new GameRunner(instance);
    if (!address.empty()) {
        std::string ip;
        std::string port;

        if (address.find(':') != std::string::npos) {
            std::vector<std::string> split;
            stringutils::split(address, ':', split);

            ip = split.at(0);
            port = split.at(1);
        } else {
            ip = address;
            port = "25565";
        }

        gameRunner->setIP(ip);
        gameRunner->setPort(port);
    }

    connect(gameRunner, &GameRunner::signal_status, this, [this, instancePath](const std::string &status) {
        onLaunchStatus(instancePath, status);
    });
    connect(gameRunner, &GameRunner::signal_recommendedJavaDownloadProgress, this, &BottomWidget::signal_recommendedJavaDownloadProgress);
    connect(gameRunner,
        &GameRunner::signal_recommendedJavaDownloadProgress,
        this,
        [this, instancePath](const long long bytesDownloaded, const long long bytesTotal) {
            setDownloadProgress(instancePath, bytesDownloaded >= 0 && bytesTotal > 0 ? static_cast<int>(bytesDownloaded * 100 / bytesTotal) : -1);
        });
    connect(gameRunner, SIGNAL(signal_done()), this, SLOT(onLaunchDone()));
    connect(gameRunner, &GameRunner::signal_gameStarted, this, &BottomWidget::onGameStarted);
    connect(gameRunner, &GameRunner::signal_gameFinished, this, &BottomWidget::onGameFinished);
    connect(gameRunner, &GameRunner::signal_gameFinished, gameRunner, &QObject::deleteLater);

    gameRunner->launch();
}

void BottomWidget::onLaunchStatus(const std::string &instancePath, const std::string &status) {
    auto state = _instanceRunStates.find(instancePath);
    if (state == _instanceRunStates.end() || state->second.phase != RunState::Launching) {
        return;
    }

    state->second.status = status;
    updatePlayButton();
    setDownloadProgress(instancePath, -1);
}

void BottomWidget::onLaunchDone() {
    updatePlayButton();
    emit signal_launchDone();
}

void BottomWidget::onGameStarted(const std::string &instancePath) {
    _instanceRunStates[instancePath] = {RunState::Running, {}};
    updatePlayButton();
    emit signal_runStateChanged(instancePath);
    emit signal_gameStarted(instancePath);
}

void BottomWidget::onGameFinished(const std::string &instancePath, const bool crashed) {
    const auto state = _instanceRunStates.find(instancePath);
    const bool closedNormally = !crashed
        && state != _instanceRunStates.end()
        && state->second.phase == RunState::Running
        && !state->second.killRequested;

    _instanceRunStates.erase(instancePath);
    if (crashed) {
        _crashedInstances.insert(instancePath);
    }
    updatePlayButton();
    emit signal_runStateChanged(instancePath);

    if (closedNormally && _instanceRunStates.empty()) {
        emit signal_gameClosed(instancePath);
    }
}

void BottomWidget::onInstanceSelected() {
    const auto selected = core::InstanceList::getSelected();
    _selectedInstanceCanLaunch = false;

    if (selected == nullptr) {
        updatePlayButton();

        _ui->iName->setText("");
        _ui->iIcon->setPixmap(QPixmap());
        _ui->iVersion->setText("");
        _ui->iPlayTime->setText("");
        _ui->iPlayTimeIcon->hide();

        _ui->accountWidget->hide();
        return;
    }

    const QString instanceIcon = QString::fromStdString(selected->getIcon());
    QString icon = ":/assets/instance_default.png";

    if (!instanceIcon.isEmpty()) {
        icon = instanceIcon;
    }

    setInstanceCentered(false);
    _ui->iIcon->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    _ui->iIcon->setPixmap(QPixmap(icon).scaled(InstanceIconSize, InstanceIconSize, Qt::KeepAspectRatio, Qt::FastTransformation));

    _ui->iName->setFont(QFont(_ui->iName->font().family(), 16, QFont::Bold));
    _ui->iName->setText(QString::fromStdString(selected->getName()));
    _ui->iVersion->setText("Minecraft " + QString::fromStdString(selected->getVersion()));
    const auto humanDuration = secondsToHuman(selected->getTotalPlayTime());
    _ui->iPlayTime->setText(i18n::translate("bottom_bar.status.played_for").arg(humanDuration));
    _ui->iPlayTimeIcon->show();

    const auto account = getAccount(selected);
    if (account == nullptr) {
        _ui->accountWidget->hide();
        updatePlayButton();
        return;
    }

    _ui->accountWidget->show();
    onAccountSelected(account);
    _selectedInstanceCanLaunch = true;
    updatePlayButton();
}

void BottomWidget::onGroupSelected(const std::string &uid) {
    const auto group = core::InstanceList::getGroup(uid);
    if (group == nullptr) {
        onInstanceSelected();
        return;
    }

    _selectedInstanceCanLaunch = false;
    updatePlayButton();
    _ui->accountWidget->hide();
    setInstanceCentered(true);

    uint64_t playTime = 0;
    const auto paths = group->getInstancePaths();
    for (const auto &path : paths) {
        const auto instance = core::InstanceList::get(path);
        if (instance != nullptr) {
            playTime += instance->getTotalPlayTime();
        }
    }

    _ui->iIcon->setAlignment(Qt::AlignLeft | Qt::AlignTop);

    const qreal ratio = devicePixelRatioF();
    QPixmap icon(QSize(InstanceIconSize, InstanceIconSize) * ratio);
    icon.setDevicePixelRatio(ratio);
    icon.fill(Qt::transparent);
    QPainter painter(&icon);
    Icons::getIcon("folder-open", palette().color(QPalette::WindowText)).paint(&painter, QRect(8, 8, 48, 48));
    painter.end();
    _ui->iIcon->setPixmap(icon);

    _ui->iName->setFont(QFont(_ui->iName->font().family(), 16, QFont::Bold));
    _ui->iName->setText(QString::fromStdString(group->getName()));
    _ui->iVersion->setText(i18n::translate("bottom_bar.status.group_instances").arg(paths.size()));
    _ui->iPlayTime->setText(i18n::translate("bottom_bar.status.played_for").arg(secondsToHuman(playTime)));
    _ui->iPlayTimeIcon->show();
}

void BottomWidget::setInstanceCentered(const bool centered) {
    _ui->rootLayout->removeWidget(_ui->instanceRow);
    if (centered) {
        _ui->rootLayout->addWidget(_ui->instanceRow, 0, 0, 2, 1, Qt::AlignLeft | Qt::AlignVCenter);
    } else {
        _ui->rootLayout->addWidget(_ui->instanceRow, 0, 0, Qt::AlignLeft | Qt::AlignTop);
    }
}

std::shared_ptr<core::Account> BottomWidget::getAccount(const std::shared_ptr<core::Instance> &instance) {
    return core::AccountList::getOrSelected(instance->getAccountId());
}

void BottomWidget::updatePlayButton() {
    const auto selected = core::InstanceList::getSelected();
    if (selected == nullptr) {
        _ui->playButton->setText(i18n::translate("bottom_bar.actions.play"));
        _ui->playButton->setEnabled(false);
        _ui->playButton->setPalette(QGuiApplication::palette());
        return;
    }

    const auto state = _instanceRunStates.find(selected->getPath());
    if (state == _instanceRunStates.end()) {
        _ui->playButton->setText(i18n::translate("bottom_bar.actions.play"));
        _ui->playButton->setEnabled(_selectedInstanceCanLaunch);
        _ui->playButton->setPalette(QGuiApplication::palette());
        return;
    }

    if (state->second.phase == RunState::Launching) {
        _ui->playButton->setText(i18n::translate("bottom_bar.status." + state->second.status));
        _ui->playButton->setEnabled(false);
        _ui->playButton->setPalette(QGuiApplication::palette());
        return;
    }

    _ui->playButton->setText(i18n::translate(_ui->playButton->underMouse() ? "bottom_bar.actions.kill" : "bottom_bar.status.running"));
    _ui->playButton->setEnabled(true);

    _ui->playButton->setPalette(_ui->playButton->underMouse() ? killPalette() : QGuiApplication::palette());
}

QColor BottomWidget::killColor() {
    const auto text = QGuiApplication::palette().color(QPalette::ButtonText);
    return QColor::fromHsl(0, 255, (text.lightness() + 128) / 2);
}

QPalette BottomWidget::killPalette() {
    QPalette palette = QGuiApplication::palette();
    palette.setColor(QPalette::Active, QPalette::ButtonText, killColor());
    palette.setColor(QPalette::Inactive, QPalette::ButtonText, killColor());
    return palette;
}

// TODO: move to some util class
QString BottomWidget::secondsToHuman(uint64_t duration) {
    const uint64_t seconds = duration % 60;
    duration /= 60;
    const uint64_t minutes = duration % 60;
    duration /= 60;
    const uint64_t hours = duration % 24;
    quint64 days = duration / 24;
    const uint64_t years = days / 365;
    days %= 365;
    if (minutes == 0 && hours == 0 && days == 0) {
        return QString("%1s").arg(seconds);
    }
    if (hours == 0 && days == 0) {
        return QString("%1m %2s").arg(minutes).arg(seconds);
    }
    if (days == 0 && years == 0) {
        return QString("%1h %2m %3s").arg(hours).arg(minutes).arg(seconds);
    }
    if (years == 0) {
        return QString("%1d %2h %3m %4s").arg(days).arg(hours).arg(minutes).arg(seconds);
    }
    return QString("%1y %2d %3h %4m %5s").arg(years).arg(days).arg(hours).arg(minutes).arg(seconds);
}

void BottomWidget::onAccountSelected(const std::shared_ptr<core::Account> &account) {
    _ui->accountName->setText(QString::fromStdString(account->getUsername()));
    _ui->accountIcon->setPixmap(Icons::getUserHead(account->getUuid()).pixmap(AccountIconSize, AccountIconSize));
}
