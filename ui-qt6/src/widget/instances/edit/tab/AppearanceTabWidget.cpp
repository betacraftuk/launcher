#include "AppearanceTabWidget.hpp"

#include <QFileDialog>

#include "../../../../theme/icons/Icons.hpp"
#include "ghc/filesystem.hpp"
#include "ui_AppearanceTabWidget.h"

AppearanceTabWidget::AppearanceTabWidget(QWidget *parent, const std::shared_ptr<core::Instance> &instance) :
    BaseInstanceWidget("edit.tab.appearance", parent), _instance(instance), _ui(new Ui::AppearanceTabWidget) {
    auto *form = new QWidget(this);
    setupForm(_ui, form);
    _layout->addWidget(form);

    _ui->iconBrowseButton->setIcon(Icons::getIcon("image"));
    _ui->iconDefaultButton->setIcon(Icons::getIcon("clock-rotate-left"));

    _ui->nameTextbox->setText(QString::fromStdString(instance->getName()));
    _ui->gameWidthSpinBox->setValue(instance->getWidth());
    _ui->gameHeightSpinBox->setValue(instance->getHeight());
    _ui->gameMaximizedCheckbox->setChecked(instance->isMaximized());
    _ui->gameFullscreenCheckbox->setChecked(instance->isFullscreen());

    _ui->gameLogCheckbox->setChecked(instance->showsGameLog());
    _ui->keepOpenCheckbox->setChecked(true);

    _targetIconPath = QString::fromStdString((fs::path(instance->getDirectory()) / "instance_icon.png").string());
    QString displayIcon = ":/assets/instance_default.png";
    if (QFile::exists(_targetIconPath)) {
        displayIcon = _targetIconPath;
    }

    _ui->iconLabel->setPixmap(QPixmap(displayIcon).scaled(_ui->iconLabel->width(), _ui->iconLabel->height(), Qt::KeepAspectRatio, Qt::FastTransformation));

    connect(_ui->iconBrowseButton, SIGNAL(clicked(bool)), this, SLOT(onBrowseButtonClicked()));
    connect(_ui->iconDefaultButton, SIGNAL(clicked(bool)), this, SLOT(onRevertDefaultButtonClicked()));
}

AppearanceTabWidget::~AppearanceTabWidget() {
    delete _ui;
}

void AppearanceTabWidget::onRevertDefaultButtonClicked() {
    _pendingIcon = QPixmap(":/assets/instance_default.png");
    _ui->iconLabel->setPixmap(_pendingIcon.scaled(_ui->iconLabel->width(), _ui->iconLabel->height(), Qt::KeepAspectRatio, Qt::FastTransformation));
}

void AppearanceTabWidget::onBrowseButtonClicked() {
    const QString path = QFileDialog::getOpenFileName(
        this, translate("icon.browse.prompt.title"), "", translate("icon.browse.prompt.format").arg("(*.png *.jpg *.ico)"));

    if (!path.isNull()) {
        const QImage img(path);
        _pendingIcon = QPixmap::fromImage(img.scaled(256, 256, Qt::KeepAspectRatio));
        _ui->iconLabel->setPixmap(_pendingIcon.scaled(_ui->iconLabel->width(), _ui->iconLabel->height(), Qt::KeepAspectRatio, Qt::FastTransformation));
    }
}

void AppearanceTabWidget::writeTo(core::Instance &target) const {
    target.setName(_ui->nameTextbox->text().toStdString());

    target.setWidth(_ui->gameWidthSpinBox->value());
    target.setHeight(_ui->gameHeightSpinBox->value());

    target.setMaximized(_ui->gameMaximizedCheckbox->isChecked());
    target.setFullscreen(_ui->gameFullscreenCheckbox->isChecked());
    target.setShowsGameLog(_ui->gameLogCheckbox->isChecked());
}

void AppearanceTabWidget::applyChanges() {
    writeTo(*_instance);

    if (!_pendingIcon.isNull()) {
        _pendingIcon.save(_targetIconPath, "PNG");
        _pendingIcon = QPixmap();
    }
}
