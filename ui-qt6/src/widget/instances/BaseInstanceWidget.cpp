#include "BaseInstanceWidget.hpp"

#include "../../i18n/i18n.hpp"

BaseInstanceWidget::BaseInstanceWidget(std::string languageBaseKey, QWidget *parent) :
    QWidget(parent), _layout(new QGridLayout(this)), _languageBaseKey(std::move(languageBaseKey)) {
    _layout->setSpacing(12);
    _layout->setContentsMargins(8, 8, 8, 8);
    _layout->setAlignment(Qt::AlignTop);
    setLayout(_layout);
}

QString BaseInstanceWidget::translate(const std::string &key) const {
    return i18n::translate("instance." + _languageBaseKey + "." + key);
}
