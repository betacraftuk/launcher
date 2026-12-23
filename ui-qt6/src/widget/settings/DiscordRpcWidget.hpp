#pragma once
#include <QPixmap>
#include <QWidget>
#include <memory>

#include "Settings.hpp"
#include "instance/Instance.hpp"

class QLineEdit;

namespace Ui {
class DiscordRpcWidget;
}

class DiscordRpcWidget final : public QWidget {
    Q_OBJECT
public:
    explicit DiscordRpcWidget(QWidget *parent = nullptr);
    ~DiscordRpcWidget() override;

    void setValues(const core::Settings::DiscordRpc &values);
    void setBase(const core::Settings::DiscordRpc &base);
    void setPreviewInstance(const std::shared_ptr<core::Instance> &instance);
    core::Settings::DiscordRpc values() const;

    bool eventFilter(QObject *watched, QEvent *event) override;

protected:
    void changeEvent(QEvent *event) override;

signals:
    void signal_changed();

private slots:
    void onModeChanged(int index);
    void onEdited();
    void onPlaceholderClicked();

private:
    bool isServerMode() const;
    void updatePlaceholders();
    void updatePreview();
    void updatePreviewAppearance();
    void elidePreview() const;
    core::Settings::DiscordRpc effective() const;
    static QString orDefault(const std::string &value, const std::string &key);
    static std::string text(const QLineEdit *edit);

    static constexpr const char *FULL_TEXT = "fullText";

    Ui::DiscordRpcWidget *_ui;
    QLineEdit *_targetEdit;
    core::Settings::DiscordRpc _base;
    std::shared_ptr<core::Instance> _previewInstance;
    QPixmap _icon;
};
