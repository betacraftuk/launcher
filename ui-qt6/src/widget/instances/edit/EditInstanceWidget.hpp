#pragma once

#include <QTimer>

#include "../BaseInstanceWidget.hpp"
#include "instance/Instance.hpp"
#include "tab/AppearanceTabWidget.hpp"
#include "tab/JavaTabWidget.hpp"
#include "tab/LogsTabWidget.hpp"
#include "tab/DiscordTabWidget.hpp"
#include "tab/MiscTabWidget.hpp"
#include "tab/GameTabWidget.hpp"
#include "tab/LegacyFixTabWidget.hpp"

class EditInstanceWidget final : public BaseInstanceWidget {
    Q_OBJECT
public:
    explicit EditInstanceWidget(QWidget *parent = nullptr, const std::shared_ptr<core::Instance> &instance = nullptr);
    [[nodiscard]] std::string getInstancePath() const { return _instance == nullptr ? std::string() : _instance->getPath(); }
private slots:
    void onInstanceSaveButtonClicked();
    void onPlayButtonClicked();
    void onRunStateChanged(const std::string &instancePath);
    void onInvalidData();
    void onCorrectData();
    void onMinecraftVersionChanged(const QString &version);
signals:
    void signal_instanceSettingsSaved();

private:
    void save();
    void watchForChanges(QWidget *tab);
    void updateButtons();
    [[nodiscard]] nlohmann::json snapshot() const;
    [[nodiscard]] bool hasChanges() const;

    std::shared_ptr<core::Instance> _instance;
    nlohmann::json _savedSnapshot;
    bool _validData = true;
    QTabWidget *_menu;

    AppearanceTabWidget *_appearanceTab;
    GameTabWidget *_gameTab;
    JavaTabWidget *_javaTab;
    LegacyFixTabWidget *_legacyFixTab;
    MiscTabWidget *_miscTab;
    DiscordTabWidget *_discordTab;
    LogsTabWidget *_logsTab;

    QPushButton *_playButton;
    QPushButton *_saveButton;
    QTimer *_changeCheckTimer;
    QPushButton *_cancelButton;
    QGridLayout *_actionsLayout;
    QWidget *_actionsWidget;
};
