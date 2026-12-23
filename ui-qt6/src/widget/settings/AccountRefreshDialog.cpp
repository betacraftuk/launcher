#include "AccountRefreshDialog.hpp"

#include <QCloseEvent>

#include "../../i18n/UiTranslator.hpp"
#include "../../i18n/i18n.hpp"
#include "../../theme/icons/Icons.hpp"
#include "ui_AccountRefreshDialog.h"

AccountRefreshDialog::AccountRefreshDialog(QWidget *parent) : QDialog(parent), _ui(new Ui::AccountRefreshDialog) {
    UiTranslator::setup(_ui, this, "settings.accounts.prompt.refresh.");
    setWindowFlag(Qt::WindowCloseButtonHint, false);

    setStage(core::MicrosoftAuth::Stage::AuthenticatingMicrosoft);
    _ui->progressBar->setValue(0);
}

AccountRefreshDialog::~AccountRefreshDialog() {
    delete _ui;
}

void AccountRefreshDialog::setAccount(const std::string &uuid, const std::string &username, const int index, const int count) {
    auto head = Icons::getUserHead(uuid);
    if (head.isNull()) {
        head = Icons::getIcon("user");
    }
    _ui->headLabel->setPixmap(head.pixmap(24, 24));

    const auto name = QString::fromStdString(username);
    _ui->headingLabel->setText(count > 1
            ? i18n::translate("settings.accounts.prompt.refresh.heading_count").arg(name).arg(index).arg(count)
            : i18n::translate("settings.accounts.prompt.refresh.heading").arg(name));
    _ui->progressBar->setValue(0);
}

void AccountRefreshDialog::setStage(const core::MicrosoftAuth::Stage stage) {
    std::string key;
    int value = 0;

    switch (stage) {
        case core::MicrosoftAuth::Stage::WaitingForUser:
            key = "waiting_for_user";
            value = 0;
            break;
        case core::MicrosoftAuth::Stage::AuthenticatingMicrosoft:
            key = "authenticating_microsoft";
            value = 1;
            break;
        case core::MicrosoftAuth::Stage::AuthenticatingXboxLive:
            key = "authenticating_xbox_live";
            value = 2;
            break;
        case core::MicrosoftAuth::Stage::AuthenticatingMinecraft:
            key = "authenticating_minecraft";
            value = 3;
            break;
        case core::MicrosoftAuth::Stage::FetchingXboxProfile:
            key = "fetching_xbox_profile";
            value = 4;
            break;
        case core::MicrosoftAuth::Stage::FetchingMinecraftProfile:
            key = "fetching_minecraft_profile";
            value = 5;
            break;
        case core::MicrosoftAuth::Stage::Complete:
            key = "complete";
            value = 6;
            break;
    }

    _ui->statusLabel->setText(i18n::translate("settings.accounts.prompt.microsoft.status." + key));
    _ui->progressBar->setValue(value);
}

void AccountRefreshDialog::finish() {
    _finished = true;
    close();
}

void AccountRefreshDialog::reject() {
    if (!_finished) {
        return;
    }

    QDialog::reject();
}

void AccountRefreshDialog::closeEvent(QCloseEvent *event) {
    if (!_finished) {
        event->ignore();
        return;
    }

    QDialog::closeEvent(event);
}
