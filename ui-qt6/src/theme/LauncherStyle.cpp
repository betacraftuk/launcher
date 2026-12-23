#include "LauncherStyle.hpp"

#include "LauncherPalette.hpp"

#include <QAbstractItemView>
#include <QApplication>
#include <QHeaderView>
#include <QStyleFactory>

LauncherStyle::LauncherStyle(const QString &baseStyleName) : LauncherStyle(createBaseStyle(baseStyleName)) {}

LauncherStyle::LauncherStyle(const BaseStyle &baseStyle) : QProxyStyle(baseStyle.style), _baseStyleName(baseStyle.name) {}

LauncherStyle::BaseStyle LauncherStyle::createBaseStyle(const QString &baseStyleName) {
    QString selectedStyleName = QStringLiteral("Fusion");
    for (const auto &styleName : QStyleFactory::keys()) {
        if (styleName.compare(baseStyleName, Qt::CaseInsensitive) == 0) {
            selectedStyleName = styleName;
            break;
        }
    }

    return {selectedStyleName, QStyleFactory::create(selectedStyleName)};
}

QString LauncherStyle::baseStyleName() const {
    return _baseStyleName;
}

const LauncherStyle *LauncherStyle::active() {
    return dynamic_cast<const LauncherStyle *>(QApplication::style());
}

bool LauncherStyle::isWindows11Active() {
    const auto *style = active();
    return style != nullptr && style->isWindows11();
}

bool LauncherStyle::isBaseStyle(const QString &name) const {
    return _baseStyleName.compare(name, Qt::CaseInsensitive) == 0;
}

bool LauncherStyle::isWindowsVista() const {
    return isBaseStyle(QStringLiteral("windowsvista"));
}

bool LauncherStyle::isWindows11() const {
    return isBaseStyle(QStringLiteral("windows11"));
}

bool LauncherStyle::usesFusionTweaks() const {
    return isBaseStyle(QStringLiteral("Fusion"));
}

bool LauncherStyle::usesWindowsTweaks() const {
    return isWindowsVista() || isWindows11();
}

bool LauncherStyle::usesLayoutTweaks() const {
    return usesFusionTweaks() || usesWindowsTweaks();
}

void LauncherStyle::polish(QPalette &palette) {
    QProxyStyle::polish(palette);

    if (isWindows11()) {
        LauncherPalette::applyWindows11Colors(palette);
    } else if (usesFusionTweaks()) {
        LauncherPalette::applyFusionColors(palette);
    }
}

void LauncherStyle::polish(QWidget *widget) {
    QProxyStyle::polish(widget);

    if (usesLayoutTweaks() && qobject_cast<QHeaderView *>(widget) && widget->parentWidget() != nullptr) {
        QFont font = widget->parentWidget()->font();
        font.setResolveMask(QFont::AllPropertiesResolved);
        widget->setFont(font);
    }
}

QColor LauncherStyle::itemViewSelectedTextColor(const QStyleOptionViewItem &item) {
    const auto *style = active();
    const bool subtleSelection = style != nullptr && style->hasSubtleItemViewSelection(item.widget);
    return item.palette.color(subtleSelection ? QPalette::Text : QPalette::HighlightedText);
}

QColor LauncherStyle::itemViewDimmedTextColor(const QStyleOptionViewItem &item) {
    if (item.state & State_Selected) {
        QColor color = itemViewSelectedTextColor(item);
        color.setAlphaF(0.6);
        return color;
    }

    return item.palette.color(QPalette::PlaceholderText);
}

const QAbstractItemView *LauncherStyle::itemViewOf(const QWidget *widget) {
    if (widget == nullptr) {
        return nullptr;
    }

    const auto *view = qobject_cast<const QAbstractItemView *>(widget);
    return view != nullptr ? view : qobject_cast<const QAbstractItemView *>(widget->parentWidget());
}

bool LauncherStyle::isItemView(const QWidget *widget) {
    return itemViewOf(widget) != nullptr;
}

bool LauncherStyle::hasLeadingIcon(const QStyleOptionViewItem &item) {
    return !item.icon.isNull() && !item.text.isEmpty() && item.decorationPosition == QStyleOptionViewItem::Left;
}

bool LauncherStyle::hasCompactIconPadding(const QWidget *widget) {
    if (widget == nullptr) {
        return false;
    }

    if (widget->property("compactIconPadding").toBool()) {
        return true;
    }

    return widget->parentWidget() != nullptr && widget->parentWidget()->property("compactIconPadding").toBool();
}

bool LauncherStyle::hasSubtleItemViewSelection(const QWidget *widget) const {
    if (isWindows11()) {
        const auto *view = qobject_cast<const QAbstractItemView *>(widget);
        return view == nullptr || !view->alternatingRowColors();
    }

    return isWindowsVista();
}
