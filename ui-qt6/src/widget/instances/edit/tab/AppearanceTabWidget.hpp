#pragma once

#include <QPixmap>

#include "../../BaseInstanceWidget.hpp"
#include "instance/Instance.hpp"

namespace Ui {
class AppearanceTabWidget;
}

class AppearanceTabWidget final : public BaseInstanceWidget {
    Q_OBJECT
public:
    explicit AppearanceTabWidget(QWidget *parent = nullptr, const std::shared_ptr<core::Instance> &instance = nullptr);
    ~AppearanceTabWidget() override;
    void writeTo(core::Instance &target) const;
    [[nodiscard]] bool hasPendingChanges() const { return !_pendingIcon.isNull(); }
    void applyChanges();

private slots:
    void onBrowseButtonClicked();
    void onRevertDefaultButtonClicked();

private:
    std::shared_ptr<core::Instance> _instance;

    Ui::AppearanceTabWidget *_ui;

    QString _targetIconPath;
    QPixmap _pendingIcon;
};
