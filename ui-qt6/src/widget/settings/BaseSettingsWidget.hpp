#pragma once
#include <QGridLayout>

#include "../../i18n/UiTranslator.hpp"
#include "../TabWidget.hpp"

class BaseSettingsWidget : public TabWidget {
    Q_OBJECT
public:
    explicit BaseSettingsWidget(std::string languageBaseKey, QWidget *parent = nullptr);

protected:
    QGridLayout *_layout;
    std::string _languageBaseKey;
    [[nodiscard]] QString translate(const std::string &key) const;
    [[nodiscard]] std::string formPrefix() const { return "settings." + _languageBaseKey + "."; }
    template <class Ui, class Form> void setupForm(Ui *ui, Form *form) const {
        UiTranslator::setup(ui, form, formPrefix());
    }
    template <class Ui, class Form> void retranslateForm(Ui *ui, Form *form) const {
        UiTranslator::retranslate(ui, form, formPrefix());
    }
};
