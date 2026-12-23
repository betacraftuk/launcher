#pragma once
#include <QFutureWatcher>
#include <QPointer>
#include <QStandardItemModel>

#include "account/Account.hpp"
#include "account/MicrosoftAuth.hpp"
#include "../FlatButton.hpp"
#include "../Tooltip.hpp"
#include "AccountRefreshDialog.hpp"
#include "BaseSettingsWidget.hpp"
#include "MSAccountPrompt.hpp"

namespace Ui {
class AccountSettingsWidget;
}

class AccountSettingsWidget : public BaseSettingsWidget {
    Q_OBJECT
public:
    explicit AccountSettingsWidget(QWidget *parent = nullptr);
    ~AccountSettingsWidget() override;

    void showRefreshFailDialog(const std::string &key, const std::string &username) const;

    bool eventFilter(QObject *watched, QEvent *event) override;
signals:
    void signal_accountSelected(const std::string &uuid);
public slots:
    void populateAccTreeView();
private slots:
    void onCurrentRowChanged(const QModelIndex &from, const QModelIndex &to) const;
    void onSetAsDefault(const QModelIndex &index);
    void onManageSkinsClicked();
    void onAddButtonClicked() const;
    void onAuthFinished(bool success, const QString &message);
    void onRemoveButtonClicked();
    void onRefreshButtonClicked();
    void onRefreshFinished();

    void menuTrigger(QAction *action) const;
    void onContextMenuRequested(const QPoint &point);

private:
    struct RefreshResult {
        std::string uuid;
        std::string username;
        std::string error;
        std::shared_ptr<core::Account> account;
    };

    Ui::AccountSettingsWidget *_ui;

    Tooltip::Controller *_tooltipController;

    FlatButtonGroup *_buttonContainer;

    QPushButton *_addAccountButton;
    QPushButton *_manageSkinsButton;
    QPushButton *_refreshAccountButton;
    QPushButton *_removeAccountButton;

    QStandardItemModel *_accTreeItemModel;

    QFutureWatcher<RefreshResult> _refreshWatcher;
    QPointer<AccountRefreshDialog> _refreshDialog;

};
