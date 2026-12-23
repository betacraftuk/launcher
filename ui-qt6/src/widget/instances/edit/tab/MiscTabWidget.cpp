#include "MiscTabWidget.hpp"

#include <QDesktopServices>
#include <QUrl>

#include "../../../../theme/icons/Icons.hpp"
#include "account/AccountList.hpp"
#include "ui_MiscTabWidget.h"
#include "util/StringUtils.hpp"

MiscTabWidget::MiscTabWidget(QWidget *parent, const std::shared_ptr<core::Instance> &instance) :
    BaseInstanceWidget("edit.tab.options", parent), _instance(instance), _ui(new Ui::MiscTabWidget) {
    auto *form = new QWidget(this);
    setupForm(_ui, form);
    _layout->addWidget(form);

    _ui->editJson->setIcon(Icons::getIcon("file-signature"));

    const auto instanceAccUUID = _instance->getAccountId();

    for (const auto &account : core::AccountList::list()) {
        QVariant vUUID;
        vUUID.setValue(account.getUuid());

        _ui->accountComboBox->addItem(Icons::getUserHead(account.getUuid()), QString::fromStdString(account.getUsername()), vUUID);

        if (instanceAccUUID == account.getUuid()) {
            _ui->accountComboBox->setCurrentIndex(_ui->accountComboBox->count() - 1);
        }
    }

    const auto instanceCustomPVN = _instance->getCustomPVN();
    _ui->pvnLineEdit->setText(QString::fromStdString(instanceCustomPVN));

    if (!_instance->getServerIp().empty() && !_instance->getServerPort().empty()) {
        _ui->serverJoinLineEdit->setText(QString::fromStdString(_instance->getServerIp() + ":" + _instance->getServerPort()));
    }

    _ui->accountOverride->setChecked(!instanceAccUUID.empty());
    _ui->pvnOverride->setChecked(!instanceCustomPVN.empty());
    _ui->serverJoin->setChecked(_instance->joinsServer());

    updateJsonButtons();

    connect(_ui->customizeJson, SIGNAL(clicked()), this, SLOT(onCustomizeJsonClicked()));
    connect(_ui->editJson, SIGNAL(clicked()), this, SLOT(onEditJsonClicked()));
}

MiscTabWidget::~MiscTabWidget() {
    delete _ui;
}

void MiscTabWidget::writeTo(core::Instance &target) const {
    if (_ui->accountOverride->isChecked()) {
        target.setAccountId(_ui->accountComboBox->currentData().value<std::string>());
    } else {
        target.setAccountId("");
    }

    if (_ui->pvnOverride->isChecked()) {
        target.setCustomPVN(_ui->pvnLineEdit->text().toStdString());
    } else {
        target.setCustomPVN("");
    }

    const auto address = _ui->serverJoinLineEdit->text().trimmed();

    target.setJoinServer(_ui->serverJoin->isChecked() && !address.isEmpty());
    if (!address.isEmpty()) {
        std::string ip;
        std::string port;

        if (address.contains(':')) {
            const auto split = address.split(':');

            ip = split.at(0).toStdString();
            port = split.at(1).toStdString();
        } else {
            ip = address.toStdString();
            port = "25565";
        }

        target.setServerIp(ip);
        target.setServerPort(port);
    }
}

void MiscTabWidget::applyChanges() const {
    writeTo(*_instance);
}

void MiscTabWidget::updateJsonButtons() {
    const bool custom = _instance->hasCustomJson();
    _ui->customizeJson->setText(translate(custom ? "advanced.restore_json" : "advanced.customize_json"));
    _ui->customizeJson->setIcon(Icons::getIcon(custom ? "file-circle-xmark" : "file-pen"));
    _ui->editJson->setEnabled(custom);
}

void MiscTabWidget::onCustomizeJsonClicked() {
    if (_instance->hasCustomJson()) {
        _instance->resetVersionJson();
    } else {
        _instance->setCustomVersionJson();
    }
    updateJsonButtons();
}

void MiscTabWidget::onEditJsonClicked() {
    const auto path = core::FileSystem::getAbsolutePath(_instance->getDirectory() + "client.json");
    QDesktopServices::openUrl(QUrl::fromLocalFile(QString::fromStdString(path)));
}
