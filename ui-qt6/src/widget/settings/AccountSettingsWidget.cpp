#include "AccountSettingsWidget.hpp"

#include <QClipboard>
#include <QDesktopServices>
#include <QHeaderView>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <qtconcurrentrun.h>

#include "../../i18n/i18n.hpp"
#include "../../theme/icons/Icons.hpp"
#include "../MessageDialog.hpp"
#include "../SortableHeaderView.hpp"
#include "DefaultStarDelegate.hpp"
#include "Logger.hpp"
#include "account/AccountList.hpp"
#include "ui_AccountSettingsWidget.h"

AccountSettingsWidget::AccountSettingsWidget(QWidget *parent) :
    BaseSettingsWidget{"accounts", parent}, _ui{new Ui::AccountSettingsWidget}, _refreshAccountButton{new FlatButton("rotate-right")},
    _addAccountButton{new FlatButton("plus")}, _manageSkinsButton{new FlatButton("palette")},
    _removeAccountButton{new FlatButton("trash-can", QColorConstants::Svg::indianred)},
    _tooltipController{new Tooltip::Controller(this, [this] { return activated(); })}, _accTreeItemModel{new QStandardItemModel(this)} {
    auto *form = new QWidget(this);
    setupForm(_ui, form);
    _layout->addWidget(form);

    _ui->emptyAddButton->setIcon(Icons::getIcon("user-plus"));
    _ui->emptyIcon->setPixmap(Icons::getIcon("user-plus").pixmap(40, 40));
    _ui->emptyPage->setBackgroundRole(QPalette::Base);

    const auto header = new SortableHeaderView(_ui->accTreeView);
    _ui->accTreeView->setHeader(header);
    _ui->accTreeView->header()->setSectionsClickable(true);
    _ui->accTreeView->header()->setDefaultAlignment(Qt::AlignLeft);
    _ui->accTreeView->header()->setStretchLastSection(true);

    _ui->accTreeView->setModel(_accTreeItemModel);

    header->setSectionSortable(0, false);
    header->setSectionSortable(1, false);

    const auto starDelegate = new DefaultStarDelegate(_ui->accTreeView);
    _ui->accTreeView->setItemDelegateForColumn(0, starDelegate);

    _ui->accTreeView->installEventFilter(this);

    _buttonContainer = new FlatButtonGroup(_ui->accTreeView);
    _refreshAccountButton->setDisabled(true);
    _removeAccountButton->setDisabled(true);

    _buttonContainer->addButton(_addAccountButton);
    _buttonContainer->addButton(_manageSkinsButton);
    _buttonContainer->addSeparator();
    _buttonContainer->addButton(_refreshAccountButton);
    _buttonContainer->addButton(_removeAccountButton);

    _tooltipController->addLeftOfButton(_addAccountButton, translate("tooltip.add"));
    _tooltipController->addLeftOfButton(_manageSkinsButton, translate("tooltip.manage_skins"));
    _tooltipController->addLeftOfButton(_refreshAccountButton, translate("tooltip.refresh"));
    _tooltipController->addLeftOfButton(_removeAccountButton, translate("tooltip.remove"));

    this->populateAccTreeView();

    connect(starDelegate, SIGNAL(defaultRequested(QModelIndex)), this, SLOT(onSetAsDefault(QModelIndex)));
    connect(_manageSkinsButton, SIGNAL(clicked(bool)), this, SLOT(onManageSkinsClicked()));
    connect(_removeAccountButton, SIGNAL(clicked(bool)), this, SLOT(onRemoveButtonClicked()));
    connect(_refreshAccountButton, SIGNAL(clicked(bool)), this, SLOT(onRefreshButtonClicked()));
    connect(_addAccountButton, SIGNAL(clicked(bool)), this, SLOT(onAddButtonClicked()));
    connect(_ui->emptyAddButton, SIGNAL(clicked(bool)), this, SLOT(onAddButtonClicked()));
    connect(_ui->accTreeView->selectionModel(), &QItemSelectionModel::currentRowChanged, this, &AccountSettingsWidget::onCurrentRowChanged);
    connect(_ui->accTreeView, SIGNAL(customContextMenuRequested(QPoint)), this, SLOT(onContextMenuRequested(QPoint)));
    connect(&_refreshWatcher, &QFutureWatcher<RefreshResult>::finished, this, &AccountSettingsWidget::onRefreshFinished);

    connect(_ui->accTreeView, SIGNAL(doubleClicked(QModelIndex)), this, SLOT(onSetAsDefault(QModelIndex)));
}

AccountSettingsWidget::~AccountSettingsWidget() {
    delete _ui;
}

void AccountSettingsWidget::showRefreshFailDialog(const std::string &key, const std::string &username) const {
    MessageDialog::warning(translate("prompt.fail." + key).arg(QString::fromStdString(username)));
}

void AccountSettingsWidget::populateAccTreeView() {
    _accTreeItemModel->clear();

    QStringList headers;

    headers << " ";
    headers << " ";
    headers << translate("list.column.mc_username");
    headers << translate("list.column.xbox_tag");
    headers << translate("list.column.uuid");

    _accTreeItemModel->setHorizontalHeaderLabels(headers);
    _accTreeItemModel->setHorizontalHeaderItem(0, new QStandardItem(DefaultStarDelegate::headerIcon(), ""));

    const auto accounts = core::AccountList::list();
    _ui->listStack->setCurrentWidget(accounts.empty() ? _ui->emptyPage : _ui->listPage);
    auto selected = core::AccountList::getSelected();

    // Set as default when there's only a single account
    if (accounts.size() == 1) {
        core::AccountList::select(accounts.at(0).getUuid());
        core::AccountList::update();

        selected = core::AccountList::getSelected();
        emit signal_accountSelected(selected->getUuid());
    }

    for (int i = 0; i < accounts.size(); i++) {
        auto &account = accounts.at(i);

        const auto isDefault = new QStandardItem();
        isDefault->setData(true, DefaultStarDelegate::CanBeDefaultRole);

        const auto headTexture = new QStandardItem();

        headTexture->setIcon(Icons::getUserHead(account.getUuid()));

        const auto mcUsername = new QStandardItem(QString::fromStdString(account.getUsername()));
        const auto xboxTag = new QStandardItem(QString::fromStdString(account.getGamerTag()));
        const auto uuid = new QStandardItem(QString::fromStdString(account.getUuid()));

        auto font = QFont("JetBrains Mono NL");
        font.setStyleHint(QFont::Monospace);
        uuid->setFont(font);

        _accTreeItemModel->setItem(i, 0, isDefault);
        _accTreeItemModel->setItem(i, 1, headTexture);
        _accTreeItemModel->setItem(i, 2, mcUsername);
        _accTreeItemModel->setItem(i, 3, xboxTag);
        _accTreeItemModel->setItem(i, 4, uuid);

        if (selected != nullptr && selected->getUuid() == account.getUuid()) {
            isDefault->setIcon(DefaultStarDelegate::defaultIcon());
        }
    }

    _ui->accTreeView->resizeColumnToContents(0);
    _ui->accTreeView->resizeColumnToContents(1);
    _ui->accTreeView->resizeColumnToContents(2);
    _ui->accTreeView->resizeColumnToContents(3);
    _ui->accTreeView->resizeColumnToContents(4);

    _ui->accTreeView->sortByColumn(2, Qt::SortOrder::AscendingOrder);

    _refreshAccountButton->setDisabled(true);
    _removeAccountButton->setDisabled(true);
}

void AccountSettingsWidget::onSetAsDefault(const QModelIndex &index) {
    const auto row = index.row();
    const QString uuid = _accTreeItemModel->item(row, 4)->text();

    core::AccountList::select(uuid.toStdString());
    core::AccountList::update();
    emit signal_accountSelected(uuid.toStdString());

    for (int i = 0; i < _accTreeItemModel->rowCount(); i++) {
        const auto icon = (i == row)
            ? QVariant(DefaultStarDelegate::defaultIcon())
            : QVariant();
        _accTreeItemModel->item(i, 0)->setData(icon, Qt::DecorationRole);
    }
}

void AccountSettingsWidget::onManageSkinsClicked() {
    QDesktopServices::openUrl(QUrl("https://www.minecraft.net/en-us/msaprofile/mygames/editskin"));
}

void AccountSettingsWidget::onAddButtonClicked() const {
    const auto msPrompt = new MSAccountPrompt();
    connect(msPrompt, SIGNAL(signal_authFinished(bool, QString)), this, SLOT(onAuthFinished(bool, QString)));
    msPrompt->show();
}

void AccountSettingsWidget::onAuthFinished(bool success, const QString &message) {
    populateAccTreeView();

    if (success || message == "canceled") {
        return;
    }

    if (message == "offline") {
        showRefreshFailDialog("offline", "");
    } else if (message == "temporarily_unavailable") {
        showRefreshFailDialog("unavailable", "");
    } else if (message == "invalid_grant") {
        showRefreshFailDialog("refresh", "");
    } else {
        showRefreshFailDialog("unknown", message.toStdString());
    }
}

void AccountSettingsWidget::onRemoveButtonClicked() {
    const auto index = _ui->accTreeView->currentIndex();

    const auto uuid = _accTreeItemModel->item(index.row(), 4)->text().toStdString();

    core::AccountList::remove(uuid);
    core::AccountList::update();

    populateAccTreeView();
}

void AccountSettingsWidget::onRefreshButtonClicked() {
    if (_refreshWatcher.isRunning()) {
        return;
    }

    const auto index = _ui->accTreeView->currentIndex();
    if (!index.isValid()) {
        return;
    }

    const auto uuid = _accTreeItemModel->item(index.row(), 4)->text().toStdString();
    const auto account = core::AccountList::get(uuid);
    if (account == nullptr) {
        return;
    }

    _refreshAccountButton->setDisabled(true);
    _removeAccountButton->setDisabled(true);

    if (account->getType() != core::Account::Type::MICROSOFT) {
        showRefreshFailDialog("unknown", "unsupported_account");
        populateAccTreeView();
        return;
    }

    const auto username = account->getUsername();
    const auto refreshToken = account->getRefreshToken();

    core::Logger::log("auth", "Refreshing account %", {username});

    _refreshDialog = new AccountRefreshDialog(this);
    _refreshDialog->setAttribute(Qt::WA_DeleteOnClose);
    _refreshDialog->setAccount(uuid, username);
    _refreshDialog->show();

    const QPointer<AccountRefreshDialog> dialog(_refreshDialog);
    const core::MicrosoftAuth::StageCallback stageCallback = [dialog](core::MicrosoftAuth::Stage stage) {
        if (dialog == nullptr) {
            return;
        }

        QMetaObject::invokeMethod(
            dialog,
            [dialog, stage]() {
                if (dialog != nullptr) {
                    dialog->setStage(stage);
                }
            },
            Qt::QueuedConnection);
    };

    const auto future = QtConcurrent::run([uuid, username, refreshToken, stageCallback] {
        RefreshResult result;
        result.uuid = uuid;
        result.username = username;

        const auto msAuth = core::MicrosoftAuth(refreshToken);
        const auto authResult = msAuth.authenticate(stageCallback);
        result.account = authResult->getAccount();
        result.error = authResult->getMSAResult();

        return result;
    });
    _refreshWatcher.setFuture(future);
}

void AccountSettingsWidget::onRefreshFinished() {
    if (_refreshDialog != nullptr) {
        _refreshDialog->finish();
    }

    const auto refresh = _refreshWatcher.future().result();
    const auto &result = refresh.error;

    if (result.empty()) {
        if (refresh.account != nullptr) {
            core::AccountList::update(*refresh.account);
            core::AccountList::update();
        }
    } else if (result != "offline" && result != "temporarily_unavailable") {
        core::Logger::log("auth", "Removing account % (failed refresh): %", {refresh.username, result});
        core::AccountList::remove(refresh.uuid);
        core::AccountList::update();
    }

    if (result == "offline") {
        showRefreshFailDialog("offline", refresh.username);
    } else if (result == "temporarily_unavailable") {
        showRefreshFailDialog("unavailable", refresh.username);
    } else if (result == "invalid_grant") {
        showRefreshFailDialog("refresh", refresh.username);
    } else if (!result.empty()) {
        showRefreshFailDialog("unknown", result);
    }

    populateAccTreeView();
}

void AccountSettingsWidget::onCurrentRowChanged(const QModelIndex &to, const QModelIndex &from) const {
    _removeAccountButton->setDisabled(!to.isValid());
    _refreshAccountButton->setDisabled(!to.isValid());
}

bool AccountSettingsWidget::eventFilter(QObject *watched, QEvent *event) {
    if (watched == _ui->accTreeView && event->type() == QEvent::Resize) {
        _buttonContainer->move(
            _ui->accTreeView->width() - _buttonContainer->width() - 16, _ui->accTreeView->height() - _buttonContainer->height() - 16);
    }

    return BaseSettingsWidget::eventFilter(watched, event);
}

void AccountSettingsWidget::onContextMenuRequested(const QPoint &point) {
    QModelIndex index = _ui->accTreeView->indexAt(point);
    if (index.isValid()) {
        const auto menu = new QMenu(_ui->accTreeView);

        const auto copyUserAction = new QAction(Icons::getIcon("copy"), translate("list.actions.copy_mc_username"), this);
        copyUserAction->setData(index.row());
        copyUserAction->setWhatsThis("copy_username");
        copyUserAction->setIconVisibleInMenu(true);

        const auto copyTagAction = new QAction(Icons::getIcon("copy"), translate("list.actions.copy_xbox_tag"), this);
        copyTagAction->setData(index.row());
        copyTagAction->setWhatsThis("copy_xbox_tag");
        copyTagAction->setIconVisibleInMenu(true);

        const auto copyUUIDAction = new QAction(Icons::getIcon("copy"), translate("list.actions.copy_mc_uuid"), this);
        copyUUIDAction->setData(index.row());
        copyUUIDAction->setWhatsThis("copy_uuid");
        copyUUIDAction->setIconVisibleInMenu(true);

        const auto copyAllAction = new QAction(Icons::getIcon("clipboard"), translate("list.actions.copy_all_info"), this);
        copyAllAction->setData(index.row());
        copyAllAction->setWhatsThis("copy_all");
        copyAllAction->setIconVisibleInMenu(true);

        menu->addActions({copyUserAction, copyTagAction, copyUUIDAction});

        menu->addSeparator();
        menu->addAction(copyAllAction);

        connect(menu, SIGNAL(triggered(QAction*)), this, SLOT(menuTrigger(QAction*)));

        menu->exec(_ui->accTreeView->viewport()->mapToGlobal(point));
    }
}

void AccountSettingsWidget::menuTrigger(QAction *action) const {
    const QString atype = action->whatsThis();
    const int index = action->data().toInt();

    QClipboard *clipboard = QApplication::clipboard();
    if (atype == "copy_username") {
        clipboard->setText(_accTreeItemModel->item(index, 2)->text());
    } else if (atype == "copy_xbox_tag") {
        clipboard->setText(_accTreeItemModel->item(index, 3)->text());
    } else if (atype == "copy_uuid") {
        clipboard->setText(_accTreeItemModel->item(index, 4)->text());
    } else if (atype == "copy_all") {
        QString all;

        const auto username = _accTreeItemModel->item(index, 2)->text();
        const auto tag = _accTreeItemModel->item(index, 3)->text();
        const auto uuid = _accTreeItemModel->item(index, 4)->text();

        all += username + '\n';
        all += tag + '\n';
        all += uuid;

        clipboard->setText(all);
    }
}
