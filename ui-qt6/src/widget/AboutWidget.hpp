#pragma once
#include "TabWidget.hpp"

namespace Ui {
class AboutWidget;
}

class AboutWidget final : public TabWidget {
    Q_OBJECT

public:
    explicit AboutWidget(QWidget *parent = nullptr);
    ~AboutWidget() override;

protected:
    void changeEvent(QEvent *event) override;

private slots:
    void onLinkActivated(const QString &link);

private:
    Ui::AboutWidget *_ui;

    void initAboutLayout() const;
    void initAboutLayoutLinks() const;
    void initLicenseLayout() const;
    void initCreditsLayout() const;
};
