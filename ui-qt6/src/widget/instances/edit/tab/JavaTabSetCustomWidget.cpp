#include "JavaTabSetCustomWidget.hpp"

#include <utility>

#include "../../../../MainWindow.hpp"
#include "../../../../theme/icons/Icons.hpp"
#include "../../../settings/SettingsWidget.hpp"
#include "Betacraft.hpp"
#include "java/JavaList.hpp"
#include "ui_JavaTabSetCustomWidget.h"

JavaTabSetCustomWidget::JavaTabSetCustomWidget(QWidget *parent) :
    BaseInstanceWidget("edit.tab.java.install.custom", parent), _ui(new Ui::JavaTabSetCustomWidget) {
    auto *form = new QWidget(this);
    setupForm(_ui, form);
    _layout->addWidget(form);

    _ui->confirmButton->setIcon(Icons::getIcon("check"));
    _ui->refreshButton->setIcon(Icons::getIcon("rotate"));
    _ui->manageButton->setIcon(Icons::getIcon("toolbox"));

    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(translate("title"));

    resize(500, 300);
    setMinimumSize(300, 300);

    connect(_ui->confirmButton, SIGNAL(clicked(bool)), this, SLOT(onConfirmButtonClicked()));
    connect(_ui->refreshButton, SIGNAL(clicked(bool)), this, SLOT(onRefreshButtonClicked()));
    connect(_ui->manageButton, SIGNAL(clicked(bool)), this, SLOT(onManageJavaInstallsButtonClicked()));
    connect(_ui->javaTreeView->selectionModel(),
        SIGNAL(currentRowChanged(QModelIndex, QModelIndex)),
        this,
        SLOT(onCurrentRowChanged(QModelIndex, QModelIndex)));
}

JavaTabSetCustomWidget::~JavaTabSetCustomWidget() {
    delete _ui;
}

void JavaTabSetCustomWidget::setData(const QString &instance, const QString &javaPath) {
    _ui->javaTreeView->selectJava(javaPath);

    setWindowTitle(translate("title").arg(instance));
}

void JavaTabSetCustomWidget::onConfirmButtonClicked() {
    const auto index = _ui->javaTreeView->currentIndex();
    const QString path = _ui->javaTreeView->_model->item(index.row(), 5)->data(Qt::UserRole).toString();

    emit signal_confirmed(path);

    this->close();
}

void JavaTabSetCustomWidget::onRefreshButtonClicked() {
    core::JavaList::refresh(true);
    core::JavaList::update();
    _ui->javaTreeView->populate();

    _ui->confirmButton->setEnabled(false);
}

void JavaTabSetCustomWidget::onManageJavaInstallsButtonClicked() {
    MainWindow::raiseJavaManager();
}

void JavaTabSetCustomWidget::onCurrentRowChanged(const QModelIndex &to, const QModelIndex &from) const {
    if (!to.isValid()) {
        _ui->confirmButton->setEnabled(false);
    } else if (!_ui->confirmButton->isEnabled()) {
        _ui->confirmButton->setEnabled(true);
    }
}

void JavaTabSetCustomWidget::closeEvent(QCloseEvent *event) {
    emit signal_closed();
}
