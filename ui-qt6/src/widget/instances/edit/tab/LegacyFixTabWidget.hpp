#pragma once

#include <QCheckBox>
#include <QGroupBox>
#include <QLabel>
#include <QPushButton>
#include <QTextEdit>

#include "../../BaseInstanceWidget.hpp"
#include "instance/Instance.hpp"

namespace Ui {
class LegacyFixTabWidget;
}

class LegacyFixTabWidget final : public BaseInstanceWidget {
    Q_OBJECT
public:
    explicit LegacyFixTabWidget(QWidget *parent = nullptr, const std::shared_ptr<core::Instance> &instance = nullptr);
    ~LegacyFixTabWidget() override;
signals:
    void signal_componentToggled(const QString &id, bool enabled);
public slots:
    void setComponentEnabled(const QString &id, bool enabled);

private slots:
    void onDisableToggled(bool disabled);

protected:
    Ui::LegacyFixTabWidget *_ui;

    // planned LegacyFix options, not wired up yet
    QGroupBox *_legacyFixOptionsGroup;
    QGridLayout *_legacyFixOptionsLayout;
    QPushButton *_legacyFixResetButton;

    // Performance
    QCheckBox *_vsyncCheck;
    QCheckBox *_classicPerformanceCheck;

    // Options
    QCheckBox *_levelServerCheck;
    QLabel *_levelServerLabel;
    QTextEdit *_levelServerTextEdit;
    QCheckBox *_visualizerCheck;
    QCheckBox *_show1_6NoticeCheck;
    QCheckBox *_classicIndevResizeCheck;

    QCheckBox *_customSkinServersCheck;
    // TODO: Add an orderable table with skin URLs (example: 'http://localhost/%username%.png', 'http://localhost/%uuid%.png'),
    // TODO: with a toggle for each to convert to appropriate format or not.
    // TODO: Default to our own skin endpoint.
    // |————————————————————————————————————————————————————————|
    // |   +   |   -   |   ^   |   v   |                        |
    // |————————————————————————————————————————————————————————|
    // | URL schema                            | Type | Convert |
    // |---------------------------------------|------|---------|
    // | http://betacraft.uk/skins/%uuid%.png  | Skin |   [x]   |
    // | http://betacraft.uk/capes/%uuid%.png  | Cape |   [ ]   |
    // |————————————————————————————————————————————————————————|

    // Fixes
    QCheckBox *_skinFixCheck;
    QCheckBox *_profileFetchingCheck; // add hover explanation that this should be disabled for mods that fetch the player profile for skins
    QCheckBox *_multimcCheck;
    QCheckBox *_mouseCheck;
    QCheckBox *_mouseInvertCheck; // sub option
    QCheckBox *_modloaderJava9Check;
    QCheckBox *_betaForgeJava9Check;
    QCheckBox *_disableControllersCheck;
    QCheckBox *_texturePackButtonCheck;
    QCheckBox *_disableGammaCheck;
    QCheckBox *_lwjglFrameCheck;
    QCheckBox *_indevSoundCheck;
    QCheckBox *_bitDepthCheck;
    QCheckBox *_gameDirCheck;
    QCheckBox *_screenshotCheck;
    QCheckBox *_deAWTCheck;

    // Debug
    QCheckBox *_debugCheck;
};
