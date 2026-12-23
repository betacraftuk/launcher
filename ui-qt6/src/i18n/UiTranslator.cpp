#include "UiTranslator.hpp"

#include <QDebug>
#include <vector>

#include "i18n.hpp"

static std::vector<std::string> &prefixes() {
    static std::vector<std::string> stack;
    return stack;
}

UiTranslator::Scope::Scope(const std::string &prefix) {
    prefixes().push_back(prefix);
}

UiTranslator::Scope::~Scope() {
    prefixes().pop_back();
}

QString UiTranslator::translate(const char *key) {
    if (prefixes().empty()) {
        qWarning() << "uiTr called outside a UiTranslator::Scope for key" << key;
        return QString::fromUtf8(key);
    }

    return i18n::translate(prefixes().back() + key);
}

QString uiTr(const char *key, const char *) {
    return UiTranslator::translate(key);
}
