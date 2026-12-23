#include "DiscordTabWidget.hpp"

#include "Settings.hpp"
#include "ui_DiscordTabWidget.h"

DiscordTabWidget::DiscordTabWidget(QWidget *parent, const std::shared_ptr<core::Instance> &instance) :
    BaseInstanceWidget("edit.tab.discord", parent), _instance(instance), _ui(new Ui::DiscordTabWidget) {
    auto *form = new QWidget(this);
    setupForm(_ui, form);
    _layout->addWidget(form);

    const auto global = core::Settings::get()->discordRpc;
    const auto override = _instance->getDiscordRpc();

    auto values = global;
    values.details.clear();
    values.state.clear();
    values.serverDetails.clear();
    values.serverState.clear();
    values.read(override);

    _ui->overrideGroup->setChecked(override.is_object());
    _ui->discordRpc->setBase(global);
    _ui->discordRpc->setValues(values);
    _ui->discordRpc->setPreviewInstance(_instance);
}

DiscordTabWidget::~DiscordTabWidget() {
    delete _ui;
}

void DiscordTabWidget::writeTo(core::Instance &target) const {
    if (!_ui->overrideGroup->isChecked()) {
        target.setDiscordRpc(nullptr);
        return;
    }

    target.setDiscordRpc(_ui->discordRpc->values().diff(core::Settings::get()->discordRpc));
}

void DiscordTabWidget::applyChanges() const {
    writeTo(*_instance);
}
