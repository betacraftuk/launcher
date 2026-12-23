#pragma once
#include <cstdint>

#include "PopupWidget.hpp"

namespace Ui {
class SupportPopupWidget;
}

class SupportPopupWidget final : public PopupWidget {
    Q_OBJECT

public:
    static constexpr const char *PatreonUrl = "https://patreon.com/Betacraft";

    explicit SupportPopupWidget(QWidget *parent = nullptr);
    ~SupportPopupWidget() override;

    void present();
    void postpone();

    static void recordFirstSeen();
    static bool isDue(uint64_t sessionSeconds);

protected:
    void updateAppearance() override;

private slots:
    void onOpenClicked();
    void onNeverClicked();

private:
    static constexpr int64_t SecondsPerDay = 24 * 60 * 60;
    static constexpr int64_t FirstDelay = 14 * SecondsPerDay;
    static constexpr int64_t RepeatDelay = 365 * SecondsPerDay;
    static constexpr uint64_t MinimumSession = 10 * 60;
    static constexpr QColor AccentColor{219, 98, 131};

    static void optOut();

    Ui::SupportPopupWidget *_ui;
    int64_t _previouslyShown;
};
