#pragma once
#include <QTimer>

#include "BaseSettingsWidget.hpp"

namespace Ui {
class DiscordSettingsWidget;
}

class DiscordSettingsWidget final : public BaseSettingsWidget {
    Q_OBJECT
public:
    explicit DiscordSettingsWidget(QWidget *parent = nullptr);
    ~DiscordSettingsWidget() override;

private slots:
    void onChanged() const;
    void save() const;

private:
    Ui::DiscordSettingsWidget *_ui;
    QTimer *_saveTimer;
};
