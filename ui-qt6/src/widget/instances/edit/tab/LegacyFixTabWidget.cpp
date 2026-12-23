#include "LegacyFixTabWidget.hpp"

#include "ui_LegacyFixTabWidget.h"

LegacyFixTabWidget::LegacyFixTabWidget(QWidget *parent, const std::shared_ptr<core::Instance> &instance) :
    BaseInstanceWidget("edit.tab.legacyfix", parent), _ui(new Ui::LegacyFixTabWidget) {
    auto *form = new QWidget(this);
    setupForm(_ui, form);
    _layout->addWidget(form);

    _ui->disableCheckBox->setChecked(!instance->isComponentEnabled("legacyfix"));

    connect(_ui->disableCheckBox, SIGNAL(toggled(bool)), this, SLOT(onDisableToggled(bool)));
}

LegacyFixTabWidget::~LegacyFixTabWidget() {
    delete _ui;
}

void LegacyFixTabWidget::onDisableToggled(const bool disabled) {
    emit signal_componentToggled("legacyfix", !disabled);
}

void LegacyFixTabWidget::setComponentEnabled(const QString &id, const bool enabled) {
    if (id == "legacyfix" && _ui->disableCheckBox->isChecked() == enabled) {
        _ui->disableCheckBox->setChecked(!enabled);
    }
}
