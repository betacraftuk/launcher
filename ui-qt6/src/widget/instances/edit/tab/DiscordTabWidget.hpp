#pragma once

#include "../../BaseInstanceWidget.hpp"
#include "instance/Instance.hpp"

namespace Ui {
class DiscordTabWidget;
}

class DiscordTabWidget final : public BaseInstanceWidget {
    Q_OBJECT
public:
    explicit DiscordTabWidget(QWidget *parent = nullptr, const std::shared_ptr<core::Instance> &instance = nullptr);
    ~DiscordTabWidget() override;
    void writeTo(core::Instance &target) const;
    void applyChanges() const;

private:
    std::shared_ptr<core::Instance> _instance;

    Ui::DiscordTabWidget *_ui;
};
