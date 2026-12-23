#pragma once

#include <QDialog>
#include <string>

#include "account/MicrosoftAuth.hpp"

namespace Ui {
class AccountRefreshDialog;
}

class AccountRefreshDialog final : public QDialog {
    Q_OBJECT
public:
    explicit AccountRefreshDialog(QWidget *parent = nullptr);
    ~AccountRefreshDialog() override;

    void setAccount(const std::string &uuid, const std::string &username, int index = 1, int count = 1);
    void setStage(core::MicrosoftAuth::Stage stage);
    void finish();

public slots:
    void reject() override;

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    Ui::AccountRefreshDialog *_ui;
    bool _finished = false;
};
