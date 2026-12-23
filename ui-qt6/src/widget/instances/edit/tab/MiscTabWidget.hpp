#pragma once

#include "../../BaseInstanceWidget.hpp"
#include "instance/Instance.hpp"

namespace Ui {
class MiscTabWidget;
}

class MiscTabWidget final : public BaseInstanceWidget {
    Q_OBJECT
public:
    explicit MiscTabWidget(QWidget *parent = nullptr, const std::shared_ptr<core::Instance> &instance = nullptr);
    ~MiscTabWidget() override;
    void writeTo(core::Instance &target) const;
    void applyChanges() const;
private slots:
    void onCustomizeJsonClicked();
    void onEditJsonClicked();

private:
    void updateJsonButtons();

    std::shared_ptr<core::Instance> _instance;

    Ui::MiscTabWidget *_ui;
};
