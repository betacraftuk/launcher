#pragma once

#include <QListWidget>
#include <QMap>
#include <QStackedWidget>

#include "../TabWidget.hpp"
#include "AccountSettingsWidget.hpp"
#include "DiscordSettingsWidget.hpp"
#include "JavaSettingsWidget.hpp"
#include "LauncherSettingsWidget.hpp"

namespace Ui {
class SettingsWidget;
}

class SettingsWidget final : public TabWidget {
    Q_OBJECT
public:
    explicit SettingsWidget(QWidget *parent = nullptr);
    ~SettingsWidget() override;
    void addSettingsTab(const QString &iconName, const std::string &tabName, QWidget *widget);
    void setActivated() override;
    void setDeactivated() override;

    bool eventFilter(QObject *source, QEvent *event) override;

protected:
    void changeEvent(QEvent *event) override;

signals:
    void signal_tabSwitched(int index);

private slots:
    void onSidebarItemClicked(QListWidgetItem *item);

private:
    static QSize sidebarItemSize();

    Ui::SettingsWidget *_ui;
    QMap<QListWidgetItem *, QWidget *> _tabs;
    QMap<QListWidgetItem *, QString> _tabIcons;

public:
    QStackedWidget *_content;
    JavaSettingsWidget *_javaWidget;
    DiscordSettingsWidget *_discordWidget;
    AccountSettingsWidget *_accountsWidget;
    LauncherSettingsWidget *_launcherSettingsWidget;
};
