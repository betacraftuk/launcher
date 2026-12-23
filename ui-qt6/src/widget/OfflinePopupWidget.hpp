#pragma once
#include "PopupWidget.hpp"

namespace Ui {
class OfflinePopupWidget;
}

class OfflinePopupWidget final : public PopupWidget {
    Q_OBJECT

public:
    explicit OfflinePopupWidget(QWidget *parent = nullptr);
    ~OfflinePopupWidget() override;

    [[nodiscard]] bool isDismissed() const;

protected:
    void updateAppearance() override;

private slots:
    void onCloseClicked();

private:
    static constexpr QColor AccentColor{224, 146, 30};

    Ui::OfflinePopupWidget *_ui;
    bool _dismissed;
};
