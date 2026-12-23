#include "SupportPopupWidget.hpp"

#include <QApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QUrl>

#include "../i18n/UiTranslator.hpp"
#include "../theme/icons/Icons.hpp"
#include "Betacraft.hpp"
#include "Settings.hpp"
#include "ui_SupportPopupWidget.h"

SupportPopupWidget::SupportPopupWidget(QWidget *parent) :
    PopupWidget(AccentColor, parent), _ui{new Ui::SupportPopupWidget}, _previouslyShown{core::Settings::get()->supportLastShown} {
    UiTranslator::setup(_ui, this, "support.");

    QFont titleFont = _ui->titleLabel->font();
    titleFont.setBold(true);
    _ui->titleLabel->setFont(titleFont);
    _ui->titleLabel->setForegroundRole(QPalette::ButtonText);
    _ui->textLabel->setForegroundRole(QPalette::ButtonText);
    _ui->closeButton->setFlatIcon("xmark");

    updateAppearance();

    connect(_ui->openButton, SIGNAL(clicked()), this, SLOT(onOpenClicked()));
    connect(_ui->neverButton, SIGNAL(clicked()), this, SLOT(onNeverClicked()));
    connect(_ui->closeButton, SIGNAL(clicked()), this, SLOT(hide()));

    hide();
}

SupportPopupWidget::~SupportPopupWidget() {
    delete _ui;
}

void SupportPopupWidget::present() {
    const auto settings = core::Settings::get();
    _previouslyShown = settings->supportLastShown;
    settings->supportLastShown = QDateTime::currentSecsSinceEpoch();
    settings->save();

    show();
    raise();
}

void SupportPopupWidget::postpone() {
    if (isHidden()) {
        return;
    }

    const auto settings = core::Settings::get();
    settings->supportLastShown = _previouslyShown;
    settings->save();

    hide();
}

void SupportPopupWidget::recordFirstSeen() {
    const auto settings = core::Settings::get();
    if (settings->supportFirstSeen != 0) {
        return;
    }

    settings->supportFirstSeen = QDateTime::currentSecsSinceEpoch();
    settings->save();
}

bool SupportPopupWidget::isDue(const uint64_t sessionSeconds) {
    const auto settings = core::Settings::get();
    const int64_t now = QDateTime::currentSecsSinceEpoch();

    return !settings->supportOptOut
        && sessionSeconds >= MinimumSession
        && settings->supportFirstSeen != 0
        && now - settings->supportFirstSeen >= FirstDelay
        && now - settings->supportLastShown >= RepeatDelay
        && core::Betacraft::online
        && QApplication::activeModalWidget() == nullptr;
}

void SupportPopupWidget::updateAppearance() {
    PopupWidget::updateAppearance();

    const QColor textColor = palette().color(QPalette::ButtonText);

    _ui->iconLabel->setPixmap(Icons::getIcon("heart", AccentColor).pixmap(16, 16));
    _ui->openButton->setIcon(Icons::getIcon("patreon", textColor));
    _ui->neverButton->setIcon(Icons::getIcon("bell-slash", textColor));
}

void SupportPopupWidget::onOpenClicked() {
    QDesktopServices::openUrl(QUrl(PatreonUrl));
    optOut();
    hide();
}

void SupportPopupWidget::onNeverClicked() {
    optOut();
    hide();
}

void SupportPopupWidget::optOut() {
    const auto settings = core::Settings::get();
    settings->supportOptOut = true;
    settings->save();
}
