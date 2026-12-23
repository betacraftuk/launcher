#include "MessageDialog.hpp"

#include <QApplication>
#include <QPushButton>

#include "../theme/icons/Icons.hpp"
#include "ui_MessageDialog.h"

MessageDialog::MessageDialog(QWidget *parent, const Type type, const QString &title, const QString &text,
    const QDialogButtonBox::StandardButtons buttons, const QDialogButtonBox::StandardButton defaultButton) :
    QDialog(parent), _ui(new Ui::MessageDialog) {
    _ui->setupUi(this);

    setWindowTitle(title);

    _ui->iconLabel->setPixmap(Icons::getIcon(type == WARNING ? "triangle-exclamation" : "circle-info").pixmap(32, 32));
    _ui->textLabel->setText(text);
    _ui->buttonBox->setStandardButtons(buttons);

    if (defaultButton != QDialogButtonBox::NoButton) {
        if (auto *button = _ui->buttonBox->button(defaultButton)) {
            button->setDefault(true);
            button->setFocus();
        }
    }

    connect(_ui->buttonBox, SIGNAL(clicked(QAbstractButton *)), this, SLOT(onButtonClicked(QAbstractButton *)));
}

MessageDialog::~MessageDialog() {
    delete _ui;
}

void MessageDialog::onButtonClicked(QAbstractButton *button) {
    _clickedButton = _ui->buttonBox->standardButton(button);
    const auto role = _ui->buttonBox->buttonRole(button);
    role == QDialogButtonBox::AcceptRole || role == QDialogButtonBox::YesRole ? accept() : reject();
}

QDialogButtonBox::StandardButton MessageDialog::getClickedButton() const {
    return _clickedButton;
}

bool MessageDialog::question(QWidget *parent, const QString &title, const QString &text) {
    MessageDialog dialog(parent, QUESTION, title, text, QDialogButtonBox::Yes | QDialogButtonBox::No, QDialogButtonBox::Yes);
    dialog.exec();
    return dialog.getClickedButton() == QDialogButtonBox::Yes;
}

void MessageDialog::warning(QWidget *parent, const QString &title, const QString &text) {
    MessageDialog(parent, WARNING, title, text, QDialogButtonBox::Ok, QDialogButtonBox::Ok).exec();
}

void MessageDialog::information(QWidget *parent, const QString &title, const QString &text) {
    MessageDialog(parent, INFORMATION, title, text, QDialogButtonBox::Ok, QDialogButtonBox::Ok).exec();
}

void MessageDialog::warning(const QString &text) {
    warning(QApplication::activeWindow(), "Betacraft", text);
}

void MessageDialog::information(const QString &text) {
    information(QApplication::activeWindow(), "Betacraft", text);
}
