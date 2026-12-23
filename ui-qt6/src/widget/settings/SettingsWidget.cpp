#include "SettingsWidget.hpp"

#include "../../i18n/i18n.hpp"
#include "../../theme/LauncherStyle.hpp"
#include "../../theme/icons/Icons.hpp"
#include "AccountSettingsWidget.hpp"
#include "DiscordSettingsWidget.hpp"
#include "JavaSettingsWidget.hpp"
#include "LauncherSettingsWidget.hpp"
#include "ui_SettingsWidget.h"

SettingsWidget::SettingsWidget(QWidget *parent) : TabWidget(parent), _ui{new Ui::SettingsWidget} {
    _ui->setupUi(this);
    _content = _ui->content;

    _launcherSettingsWidget = new LauncherSettingsWidget(this);
    _javaWidget = new JavaSettingsWidget(this);
    _accountsWidget = new AccountSettingsWidget(this);
    _discordWidget = new DiscordSettingsWidget(this);

    addSettingsTab("circle-play", "launcher", _launcherSettingsWidget);
    addSettingsTab("user", "accounts", _accountsWidget);
    addSettingsTab("mug-hot", "java", _javaWidget);
    addSettingsTab("discord", "discord", _discordWidget);

    connect(_ui->sidebar, SIGNAL(itemClicked(QListWidgetItem*)), this, SLOT(onSidebarItemClicked(QListWidgetItem*)));
}

SettingsWidget::~SettingsWidget() {
    delete _ui;
}

void SettingsWidget::addSettingsTab(const QString &iconName, const std::string &tabName, QWidget *widget) {
    const QIcon icon = Icons::getIcon(iconName);
    const auto item = new QListWidgetItem(icon, i18n::translate("settings." + tabName + ".title"));
    item->setSizeHint(sidebarItemSize());
    _tabs[item] = widget;
    _tabIcons[item] = iconName;
    _ui->sidebar->addItem(item);
    _content->addWidget(widget);
}

void SettingsWidget::changeEvent(QEvent *event) {
    TabWidget::changeEvent(event);

    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange) {
        for (auto it = _tabIcons.constBegin(); it != _tabIcons.constEnd(); ++it) {
            it.key()->setIcon(Icons::getIcon(it.value()));
            it.key()->setSizeHint(sidebarItemSize());
        }
    }
}

QSize SettingsWidget::sidebarItemSize() {
    return QSize(30, LauncherStyle::isWindows11Active() ? 34 : 30);
}

void SettingsWidget::onSidebarItemClicked(QListWidgetItem *item) {
    if (QWidget *widget = _tabs.value(item)) {
        _content->setCurrentWidget(widget);

        emit signal_tabSwitched(_ui->sidebar->currentIndex().row());
    }
}

void SettingsWidget::setActivated() {
    _activated = true;

    for (const auto tab : _tabs) {
        dynamic_cast<TabWidget *>(tab)->setActivated();
    }
}

void SettingsWidget::setDeactivated() {
    _activated = false;

    for (const auto tab : _tabs) {
        dynamic_cast<TabWidget *>(tab)->setDeactivated();
    }
}

bool SettingsWidget::eventFilter(QObject *source, QEvent *event) {
    return _content->currentWidget()->eventFilter(source, event);
}
