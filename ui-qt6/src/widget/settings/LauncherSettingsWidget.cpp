#include "LauncherSettingsWidget.hpp"

#include <QApplication>
#include <QStyleFactory>
#include <qprocess.h>

#include "../../i18n/i18n.hpp"
#include "../../theme/LauncherStyle.hpp"
#include "ui_LauncherSettingsWidget.h"
#include "Settings.hpp"

LauncherSettingsWidget::LauncherSettingsWidget(QWidget *parent) : BaseSettingsWidget{"launcher", parent}, _ui{new Ui::LauncherSettingsWidget} {
    auto *form = new QWidget(this);
    setupForm(_ui, form);
    _layout->addWidget(form);

    auto langs = i18n::getLangMap();
    for (auto &lang : langs.items()) {
        _ui->languageCombo->addItem(QString::fromStdString(lang.value()));
        if (lang.key() == i18n::getLang()) {
            _ui->languageCombo->setCurrentIndex(_ui->languageCombo->count() - 1);
        }
    }

    auto themes = QStyleFactory::keys();
    const auto settings = core::Settings::get();
    const QString themeName = savedThemeName(themes);

    for (auto &theme : themes) {
        _ui->themeCombo->addItem(theme);

        if (theme == themeName) {
            _ui->themeCombo->setCurrentIndex(_ui->themeCombo->count() - 1);
            applyLauncherStyle(themeName);
        }
    }

    _ui->autoUpdateCheckbox->setChecked(settings->autoUpdate);
    _ui->crashReportsCheckbox->setChecked(settings->crashReports);

    connect(_ui->themeCombo, SIGNAL(currentIndexChanged(int)), this, SLOT(onThemeChange(int)));
    connect(_ui->languageCombo, SIGNAL(currentIndexChanged(int)), this, SLOT(onLanguageChange(int)));
    connect(_ui->autoUpdateCheckbox, &QCheckBox::toggled, this, &LauncherSettingsWidget::onAutoUpdateChange);
    connect(_ui->crashReportsCheckbox, SIGNAL(toggled(bool)), this, SLOT(onCrashReportsChange(bool)));
}

LauncherSettingsWidget::~LauncherSettingsWidget() {
    delete _ui;
}

void LauncherSettingsWidget::onThemeChange(int index) const {
    const QString themeName = _ui->themeCombo->currentText();

    applyLauncherStyle(themeName);

    const auto settings = core::Settings::get();
    settings->theme = themeName.toStdString();
    settings->save();
}

void LauncherSettingsWidget::onLanguageChange(int index) const {
    auto langs = i18n::getLangMap();
    for (auto &lang : langs.items()) {
        if (lang.value() == _ui->languageCombo->currentText().toStdString()) {
            i18n::setLang(lang.key());

            // TODO: Have an Application class, make it restart itself, passing along the arguments. Also include a restart dialog.
            QProcess::startDetached(QApplication::applicationFilePath(), QStringList());
            QApplication::exit();
        }
    }
}

void LauncherSettingsWidget::onAutoUpdateChange(const bool checked) const {
    const auto settings = core::Settings::get();
    settings->autoUpdate = checked;
    settings->save();
}

void LauncherSettingsWidget::onCrashReportsChange(const bool checked) const {
    const auto settings = core::Settings::get();
    settings->crashReports = checked;
    settings->save();
}

bool LauncherSettingsWidget::shouldUseLauncherStyle(const QString &themeName) {
    static const QStringList supportedThemes{"Fusion", "Breeze", "windowsvista", "windows11"};
    return supportedThemes.contains(themeName, Qt::CaseInsensitive);
}

void LauncherSettingsWidget::applyLauncherStyle(const QString &themeName) {
    if (themeName.isEmpty()) {
        return;
    }

    if (shouldUseLauncherStyle(themeName)) {
        QApplication::setStyle(new LauncherStyle(themeName));
    } else {
        QApplication::setStyle(themeName);
    }
}

void LauncherSettingsWidget::applySavedTheme() {
    applyLauncherStyle(savedThemeName(QStyleFactory::keys()));
}

QString LauncherSettingsWidget::savedThemeName(const QStringList &themes) {
    const QString theme = QString::fromStdString(core::Settings::get()->theme);
    return matchingThemeName(themes, theme == "default" ? defaultBaseStyleName() : theme);
}

QString LauncherSettingsWidget::matchingThemeName(const QStringList &themes, const QString &themeName) {
    for (const auto &theme : themes) {
        if (theme.compare(themeName, Qt::CaseInsensitive) == 0) {
            return theme;
        }
    }

    return themes.isEmpty() ? QString() : themes.first();
}

QString LauncherSettingsWidget::defaultBaseStyleName() {
#ifdef __linux__
    return currentBaseStyleName();
#else
    return QStringLiteral("Fusion");
#endif
}

QString LauncherSettingsWidget::currentBaseStyleName() {
    if (const auto *launcherStyle = dynamic_cast<const LauncherStyle *>(QApplication::style())) {
        return launcherStyle->baseStyleName();
    }

    return QApplication::style()->name();
}