#include "OfflinePopupWidget.hpp"

#include "../i18n/UiTranslator.hpp"
#include "../theme/icons/Icons.hpp"
#include "ui_OfflinePopupWidget.h"

OfflinePopupWidget::OfflinePopupWidget(QWidget *parent) :
    PopupWidget(AccentColor, parent), _ui{new Ui::OfflinePopupWidget}, _dismissed{false} {
    UiTranslator::setup(_ui, this, "offline.");

    QFont titleFont = _ui->titleLabel->font();
    titleFont.setBold(true);
    _ui->titleLabel->setFont(titleFont);
    _ui->titleLabel->setForegroundRole(QPalette::ButtonText);
    _ui->textLabel->setForegroundRole(QPalette::ButtonText);
    _ui->closeButton->setFlatIcon("xmark");

    updateAppearance();

    connect(_ui->closeButton, SIGNAL(clicked()), this, SLOT(onCloseClicked()));

    hide();
}

OfflinePopupWidget::~OfflinePopupWidget() {
    delete _ui;
}

bool OfflinePopupWidget::isDismissed() const {
    return _dismissed;
}

void OfflinePopupWidget::updateAppearance() {
    PopupWidget::updateAppearance();
    _ui->iconLabel->setPixmap(Icons::getIcon("link-slash", AccentColor).pixmap(16, 16));
}

void OfflinePopupWidget::onCloseClicked() {
    _dismissed = true;
    hide();
}
