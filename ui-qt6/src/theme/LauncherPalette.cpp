#include "LauncherPalette.hpp"

#include <QGuiApplication>
#include <QStyleHints>

void LauncherPalette::applyFusionColors(QPalette &palette) {
    if (!prefersDark(palette)) {
        return;
    }

    const QColor window(0x1E, 0x1E, 0x1E);
    const QColor base(0x17, 0x17, 0x17);
    const QColor light(0x21, 0x21, 0x21);
    const QColor midlight(0x1F, 0x1F, 0x1F);
    const QColor mid(0x15, 0x15, 0x15);
    const QColor inactiveHighlight(0x36, 0x36, 0x36);
    const QColor text(255, 255, 255, 0xD8);
    const QColor disabledText(255, 255, 255, 0x3F);
    const QColor placeholderText(255, 255, 255, 0x8C);
    const QColor link(0x58, 0xA6, 0xFF);
    const QColor linkVisited(0xBC, 0x8C, 0xFF);

    setColors(palette, QPalette::Window, window, window);
    setColors(palette, QPalette::Button, window, window);
    setColors(palette, QPalette::Base, base, window);
    setColors(palette, QPalette::Light, light, light);
    setColors(palette, QPalette::Midlight, midlight, midlight);
    setColors(palette, QPalette::Mid, mid, mid);
    setColors(palette, QPalette::Shadow, Qt::black, Qt::black);
    setColors(palette, QPalette::WindowText, text, disabledText);
    setColors(palette, QPalette::Text, text, disabledText);
    setColors(palette, QPalette::ButtonText, text, disabledText);
    setColors(palette, QPalette::PlaceholderText, placeholderText, placeholderText);
    setColors(palette, QPalette::Link, link, disabledText);
    setColors(palette, QPalette::LinkVisited, linkVisited, disabledText);

    setColor(palette, QPalette::Inactive, QPalette::Highlight, inactiveHighlight);
    setColor(palette, QPalette::Inactive, QPalette::HighlightedText, text);
    setColor(palette, QPalette::Disabled, QPalette::Highlight, inactiveHighlight);
    setColor(palette, QPalette::Disabled, QPalette::HighlightedText, disabledText);

#ifndef __APPLE__
    const QColor alternateBase(0x22, 0x22, 0x22);
    const QColor dark(0x0F, 0x0F, 0x0F);
    setColors(palette, QPalette::AlternateBase, alternateBase, alternateBase);
    setColors(palette, QPalette::Dark, dark, dark);
#endif
}

void LauncherPalette::applyWindows11Colors(QPalette &palette) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
    if (!prefersDark(palette)) {
        return;
    }

    for (const auto group : {QPalette::Active, QPalette::Inactive}) {
        palette.setColor(group, QPalette::Highlight, palette.color(group, QPalette::Accent));
        palette.setColor(group, QPalette::HighlightedText, Qt::black);
    }
#else
    Q_UNUSED(palette)
#endif
}

bool LauncherPalette::prefersDark(const QPalette &palette) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    Q_UNUSED(palette)
    return QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark;
#else
    return palette.color(QPalette::Window).lightness() < 128;
#endif
}

void LauncherPalette::setColor(QPalette &palette, const QPalette::ColorGroup group, const QPalette::ColorRole role, const QColor &color) {
#ifdef __APPLE__
    if (palette.isBrushSet(group, role)) {
        return;
    }
#endif
    palette.setColor(group, role, color);
}

void LauncherPalette::setColors(QPalette &palette, const QPalette::ColorRole role, const QColor &color, const QColor &disabledColor) {
    setColor(palette, QPalette::Active, role, color);
    setColor(palette, QPalette::Inactive, role, color);
    setColor(palette, QPalette::Disabled, role, disabledColor);
}
