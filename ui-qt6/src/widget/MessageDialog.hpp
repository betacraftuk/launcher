#pragma once

#include <QDialog>
#include <QDialogButtonBox>

namespace Ui {
class MessageDialog;
}

class MessageDialog final : public QDialog {
    Q_OBJECT
public:
    enum Type { INFORMATION, WARNING, QUESTION };

    MessageDialog(QWidget *parent, Type type, const QString &title, const QString &text, QDialogButtonBox::StandardButtons buttons,
        QDialogButtonBox::StandardButton defaultButton = QDialogButtonBox::NoButton);
    ~MessageDialog() override;
    [[nodiscard]] QDialogButtonBox::StandardButton getClickedButton() const;

    static bool question(QWidget *parent, const QString &title, const QString &text);
    static void warning(QWidget *parent, const QString &title, const QString &text);
    static void information(QWidget *parent, const QString &title, const QString &text);
    static void warning(const QString &text);
    static void information(const QString &text);

private slots:
    void onButtonClicked(QAbstractButton *button);

private:
    Ui::MessageDialog *_ui;
    QDialogButtonBox::StandardButton _clickedButton = QDialogButtonBox::NoButton;
};
