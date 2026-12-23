#pragma once
#include <QStringList>

#include "BaseSettingsWidget.hpp"

namespace Ui {
class LauncherSettingsWidget;
}

class LauncherSettingsWidget final : public BaseSettingsWidget {
    Q_OBJECT
public:
    explicit LauncherSettingsWidget(QWidget *parent = nullptr);
    ~LauncherSettingsWidget() override;

    static void applySavedTheme();

private slots:
    void onThemeChange(int index) const;
    void onLanguageChange(int index) const;
    void onAutoUpdateChange(bool checked) const;
    void onCrashReportsChange(bool checked) const;

private:
    static bool shouldUseLauncherStyle(const QString &themeName);
    static void applyLauncherStyle(const QString &themeName);
    static QString savedThemeName(const QStringList &themes);
    static QString matchingThemeName(const QStringList &themes, const QString &themeName);
    static QString defaultBaseStyleName();
    static QString currentBaseStyleName();

    Ui::LauncherSettingsWidget *_ui;
};
