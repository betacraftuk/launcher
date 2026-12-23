#include "AddLocalServerWidget.hpp"

#include <QBuffer>
#include <QFileDialog>

#include "../../i18n/UiTranslator.hpp"
#include "../../i18n/i18n.hpp"
#include "../MessageDialog.hpp"
#include "server/ServerListLocal.hpp"
#include "ui_AddLocalServerWidget.h"

AddLocalServerWidget::AddLocalServerWidget(QWidget *parent) : QDialog(parent), _ui{new Ui::AddLocalServerWidget} {
    UiTranslator::setup(_ui, this, "server_list.add_local.");

    setWindowTitle(i18n::translate("server_list.add_local.add_title"));
    setAttribute(Qt::WA_DeleteOnClose);

    _ui->versionWidget->populateVersionList();

    connect(_ui->versionWidget, SIGNAL(signal_versionSelected(QString)), this, SLOT(onVersionSelected(QString)));
    connect(_ui->iconButton, SIGNAL(clicked(bool)), this, SLOT(onIconClicked()));
    connect(_ui->addButton, SIGNAL(clicked(bool)), this, SLOT(onAddClicked()));
}

AddLocalServerWidget::~AddLocalServerWidget() {
    delete _ui;
}

void AddLocalServerWidget::onVersionSelected(const QString &version) {
    _selectedVersion = version;
}

void AddLocalServerWidget::prefill(const core::ServerLocal &server) {
    setWindowTitle(i18n::translate("server_list.add_local.edit_title"));
    _ui->addButton->setText(i18n::translate("server_list.add_local.actions.save"));
    _ui->nameEdit->setText(QString::fromStdString(server.name));
    _ui->addressEdit->setText(QString::fromStdString(server.address));
    _ui->descriptionEdit->setPlainText(QString::fromStdString(server.description));
    _selectedVersion = QString::fromStdString(server.version);
    _ui->versionWidget->setSelectedVersionId(server.version);
    _ui->versionWidget->populateVersionList();

    if (!server.icon.empty()) {
        _iconBase64 = QString::fromStdString(server.icon);
        const QByteArray imgData = QByteArray::fromBase64(_iconBase64.toUtf8());
        QPixmap pm;
        if (pm.loadFromData(imgData)) {
            _ui->iconPreview->setPixmap(pm.scaled(32, 32, Qt::KeepAspectRatio, Qt::SmoothTransformation));
        }
    }
}

void AddLocalServerWidget::onIconClicked() {
    const QString path = QFileDialog::getOpenFileName(
        this, i18n::translate("server_list.add_local.icon_select_title"), "", "Images (*.png *.jpg *.bmp *.ico)");
    if (path.isEmpty()) {
        return;
    }
    QPixmap pm(path);
    if (pm.isNull()) {
        MessageDialog::warning(
            this,
            i18n::translate("server_list.add_local.error_title"),
            i18n::translate("server_list.add_local.image_error")
        );
        return;
    }
    pm = pm.scaled(64, 64, Qt::KeepAspectRatio, Qt::SmoothTransformation);

    QByteArray bytes;
    QBuffer buf(&bytes);
    buf.open(QIODevice::WriteOnly);
    pm.save(&buf, "PNG");
    _iconBase64 = QString::fromLatin1(bytes.toBase64());

    _ui->iconPreview->setPixmap(pm.scaled(32, 32, Qt::KeepAspectRatio, Qt::SmoothTransformation));
}

void AddLocalServerWidget::onAddClicked() {
    QString name = _ui->nameEdit->text().trimmed();
    const QString address = _ui->addressEdit->text().trimmed();

    if (name.isEmpty()) {
        name = _ui->nameEdit->placeholderText();
    }
    if (address.isEmpty()) {
        MessageDialog::warning(
            this,
            i18n::translate("server_list.add_local.validation_title"),
            i18n::translate("server_list.add_local.address_required")
        );
        return;
    }
    if (_selectedVersion.isEmpty()) {
        MessageDialog::warning(
            this,
            i18n::translate("server_list.add_local.validation_title"),
            i18n::translate("server_list.add_local.version_required")
        );
        return;
    }

    core::ServerLocal server;
    server.name = name.toStdString();
    server.address = address.toStdString();
    server.description = _ui->descriptionEdit->toPlainText().trimmed().toStdString();
    server.version = _selectedVersion.toStdString();
    server.icon = _iconBase64.toStdString();

    core::ServerListLocal::add(server);
    emit signal_serverAdded();
    accept();
}
