#pragma once
#include <QString>
#include <string>

class UiTranslator {
public:
    class Scope {
    public:
        explicit Scope(const std::string &prefix);
        ~Scope();
        Scope(const Scope &) = delete;
        Scope &operator=(const Scope &) = delete;
    };

    template <class Ui, class Form>
    static void setup(Ui *ui, Form *form, const std::string &prefix) {
        const Scope scope(prefix);
        ui->setupUi(form);
    }

    template <class Ui, class Form>
    static void retranslate(Ui *ui, Form *form, const std::string &prefix) {
        const Scope scope(prefix);
        ui->retranslateUi(form);
    }

    static QString translate(const char *key);
};

QString uiTr(const char *key, const char *disambiguation = nullptr);
