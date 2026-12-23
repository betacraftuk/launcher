#pragma once

#include <QDialog>

#include "server/ServerListLocal.hpp"

namespace Ui {
class AddLocalServerWidget;
}

class AddLocalServerWidget final : public QDialog {
    Q_OBJECT
public:
    explicit AddLocalServerWidget(QWidget *parent = nullptr);
    ~AddLocalServerWidget() override;

    void prefill(const core::ServerLocal &server);

signals:
    void signal_serverAdded();

private slots:
    void onAddClicked();
    void onIconClicked();
    void onVersionSelected(const QString &version);

private:
    Ui::AddLocalServerWidget *_ui;

    QString _iconBase64;
    QString _selectedVersion;
};
