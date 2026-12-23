#pragma once
#include <QGridLayout>
#include <QWidget>

#include "../../i18n/UiTranslator.hpp"

class BaseInstanceWidget : public QWidget {
    Q_OBJECT
public:
    explicit BaseInstanceWidget(std::string languageBaseKey, QWidget *parent = nullptr);

protected:
    QGridLayout *_layout;
    std::string _languageBaseKey;
    [[nodiscard]] QString translate(const std::string &key) const;
    [[nodiscard]] std::string formPrefix() const { return "instance." + _languageBaseKey + "."; }
    template <class Ui, class Form> void setupForm(Ui *ui, Form *form) const {
        UiTranslator::setup(ui, form, formPrefix());
    }
    template <class Ui, class Form> void retranslateForm(Ui *ui, Form *form) const {
        UiTranslator::retranslate(ui, form, formPrefix());
    }
};
