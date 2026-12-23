#include "DiscordSettingsWidget.hpp"

#include "../../game/DiscordPresence.hpp"
#include "Settings.hpp"
#include "ui_DiscordSettingsWidget.h"

DiscordSettingsWidget::DiscordSettingsWidget(QWidget *parent) :
    BaseSettingsWidget{"discord", parent}, _ui{new Ui::DiscordSettingsWidget}, _saveTimer{new QTimer(this)} {
    auto *form = new QWidget(this);
    setupForm(_ui, form);
    _layout->addWidget(form);

    _saveTimer->setSingleShot(true);
    _saveTimer->setInterval(500);

    connect(_ui->discordRpc, SIGNAL(signal_changed()), this, SLOT(onChanged()));
    connect(_saveTimer, SIGNAL(timeout()), this, SLOT(save()));
}

DiscordSettingsWidget::~DiscordSettingsWidget() {
    delete _ui;
}

void DiscordSettingsWidget::onChanged() const {
    _saveTimer->start();
}

void DiscordSettingsWidget::save() const {
    const auto settings = core::Settings::get();
    settings->discordRpc = _ui->discordRpc->values();
    settings->save();

    DiscordPresence::refresh();
}
