#pragma once

#include "../../BaseInstanceWidget.hpp"
#include "instance/Instance.hpp"

namespace Ui {
class JavaTabSetCustomWidget;
}

class JavaTabSetCustomWidget final : public BaseInstanceWidget {
    Q_OBJECT
public:
    explicit JavaTabSetCustomWidget(QWidget *parent = nullptr);
    ~JavaTabSetCustomWidget() override;
    void setData(const QString &instance, const QString &javaPath);
private slots:
    void onCurrentRowChanged(const QModelIndex &from, const QModelIndex &to) const;
    void onConfirmButtonClicked();
    void onRefreshButtonClicked();
    void onManageJavaInstallsButtonClicked();
signals:
    void signal_closed();
    void signal_confirmed(const QString &);

private:
    void closeEvent(QCloseEvent *event) override;

    Ui::JavaTabSetCustomWidget *_ui;
};
