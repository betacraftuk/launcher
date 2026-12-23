#pragma once
#include <QLineEdit>

#include "BaseInstanceWidget.hpp"
#include "VersionSelectionWidget.hpp"

namespace Ui {
class CreateInstanceWidget;
}

class CreateInstanceWidget final : public BaseInstanceWidget {
    Q_OBJECT
public:
    explicit CreateInstanceWidget(QWidget *parent = nullptr);
    ~CreateInstanceWidget() override;
private slots:
    std::string onCreateButtonClicked();
    void onCreateEditButtonClicked();
    void onNewGroupButtonClicked();
    void updateNamePlaceholder(const QString &);

protected:
    void keyPressEvent(QKeyEvent *e) override;
signals:
    void signal_instanceAdded();

public:
    QLineEdit *_instanceNameTextbox;
    VersionSelectionWidget *_versionWidget;

private:
    Ui::CreateInstanceWidget *_ui;
};
