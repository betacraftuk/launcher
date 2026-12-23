#pragma once
#include <QPalette>

class LauncherPalette {
public:
    static void applyFusionColors(QPalette &palette);
    static void applyWindows11Colors(QPalette &palette);

private:
    static bool prefersDark(const QPalette &palette);
    static void setColor(QPalette &palette, QPalette::ColorGroup group, QPalette::ColorRole role, const QColor &color);
    static void setColors(QPalette &palette, QPalette::ColorRole role, const QColor &color, const QColor &disabledColor);
};
