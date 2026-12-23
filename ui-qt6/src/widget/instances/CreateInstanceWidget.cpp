#include "CreateInstanceWidget.hpp"

#include <QKeyEvent>

#include "../../theme/icons/Icons.hpp"
#include "../MessageDialog.hpp"
#include "VersionSelectionWidget.hpp"
#include "edit/EditInstanceWidget.hpp"
#include "instance/Instance.hpp"
#include "instance/InstanceGroup.hpp"
#include "instance/InstanceList.hpp"
#include "ui_CreateInstanceWidget.h"

CreateInstanceWidget::CreateInstanceWidget(QWidget *parent) : BaseInstanceWidget("create", parent), _ui(new Ui::CreateInstanceWidget) {
    auto *form = new QWidget(this);
    setupForm(_ui, form);
    _layout->addWidget(form);

    _instanceNameTextbox = _ui->instanceNameTextbox;
    _versionWidget = _ui->versionWidget;

    _ui->newGroupButton->setIcon(Icons::getIcon("folder-plus"));

    _ui->groupComboBox->addItem(translate("group.no_group"));
    const auto &groups = core::InstanceList::getGroups();
    for (auto &group : groups) {
        if (!group.isGroup())
            continue;

        QVariant v;
        v.setValue(group.getUid());
        _ui->groupComboBox->addItem(QString::fromStdString(group.getName()), v);
    }

    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(translate("title"));
    resize(650, 600);
    setMinimumSize(650, 600);

    connect(_ui->createButton, SIGNAL(clicked(bool)), this, SLOT(onCreateButtonClicked()));
    connect(_ui->createEditButton, SIGNAL(clicked(bool)), this, SLOT(onCreateEditButtonClicked()));
    connect(_ui->newGroupButton, SIGNAL(clicked(bool)), this, SLOT(onNewGroupButtonClicked()));
    connect(_versionWidget, SIGNAL(signal_versionSelected(QString)), this, SLOT(updateNamePlaceholder(QString)));

    setWindowModality(Qt::ApplicationModal);
}

CreateInstanceWidget::~CreateInstanceWidget() {
    delete _ui;
}

void CreateInstanceWidget::updateNamePlaceholder(const QString &version) {
    _instanceNameTextbox->setPlaceholderText(version);
}

void CreateInstanceWidget::onCreateEditButtonClicked() {
    const auto instancePath = this->onCreateButtonClicked();
    if (instancePath.empty()) {
        return;
    }

    const auto instance = core::InstanceList::get(instancePath);
    const auto editWidget = new EditInstanceWidget(nullptr, instance);
    editWidget->setAttribute(Qt::WA_DeleteOnClose);
    connect(editWidget, SIGNAL(signal_instanceSettingsSaved()), this, SIGNAL(signal_instanceAdded()));
    editWidget->show();
}

std::string CreateInstanceWidget::onCreateButtonClicked() {
    auto instanceName = _instanceNameTextbox->text();
    if (instanceName == "") {
        instanceName = _instanceNameTextbox->placeholderText();
    }

    auto versionId = _versionWidget->currentVersionId();
    if (versionId.isEmpty()) {
        return "";
    }

    std::string groupString;
    std::string groupUid;
    if (!_ui->groupComboBox->isHidden()) {
        groupString = _ui->groupComboBox->currentText().toStdString();
        groupUid = _ui->groupComboBox->currentData().value<std::string>();

        if (groupString == translate("group.no_group").toStdString()) {
            groupString = "";
        }
    } else {
        groupString = _ui->newGroupNameTextbox->text().toStdString();
    }

    core::Instance newInstance(instanceName.toStdString(), groupString, versionId.toStdString());

    try {
        newInstance.create();
    } catch (std::invalid_argument &iaex) {
        MessageDialog::warning(translate("failed").arg(iaex.what()));

        return "";
    }

    const auto targetIconPath = QString::fromStdString((fs::path(newInstance.getDirectory()) / "instance_icon.png").string());
    const auto defaultIcon = QPixmap(":/assets/instance_default.png");
    defaultIcon.save(targetIconPath, "PNG");

    if (!groupUid.empty()) {
        auto group = core::InstanceList::getGroup(groupUid);
        group->add(newInstance.getPath());
        core::InstanceList::replace(*group);
    } else {
        auto groupInstance = std::make_shared<core::InstanceGroup>(newInstance.getPath());
        if (!groupString.empty()) {
            groupInstance->setName(groupString);
            groupInstance->setGroup(true);
        }
        core::InstanceList::addGroup(groupInstance);
    }

    core::InstanceList::update();

    core::InstanceList::setSelected(newInstance.getPath());
    emit signal_instanceAdded();
    this->close();

    return newInstance.getPath();
}

void CreateInstanceWidget::onNewGroupButtonClicked() {
    if (!_ui->groupComboBox->isHidden()) {
        _ui->newGroupButton->setText(translate("group.actions.cancel"));
        _ui->groupComboBox->hide();
        _ui->newGroupNameTextbox->show();
    } else {
        _ui->newGroupButton->setText(translate("group.actions.add"));
        _ui->newGroupNameTextbox->hide();
        _ui->groupComboBox->show();
    }
}

void CreateInstanceWidget::keyPressEvent(QKeyEvent *e) {
    if (e->key() == Qt::Key_Return) {
        onCreateButtonClicked();
    }
}
