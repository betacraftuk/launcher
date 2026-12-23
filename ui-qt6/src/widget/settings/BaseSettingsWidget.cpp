#include "BaseSettingsWidget.hpp"

#include "../../i18n/i18n.hpp"

BaseSettingsWidget::BaseSettingsWidget(std::string languageBaseKey, QWidget *parent) :
    TabWidget(parent), _layout(new QGridLayout(this)), _languageBaseKey(std::move(languageBaseKey)) {
    _layout->setSpacing(12);
    _layout->setContentsMargins(4, 4, 4, 4);
    _layout->setAlignment(Qt::AlignTop);
    setLayout(_layout);
}

QString BaseSettingsWidget::translate(const std::string &key) const {
    return i18n::translate("settings." + _languageBaseKey + "." + key);
}
