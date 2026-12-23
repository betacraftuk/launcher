#pragma once

#include <QLabel>
#include <QPushButton>
#include <QRect>
#include <QWidget>

#include <functional>
#include <vector>

class Tooltip {
public:
    class Label final : public QLabel {
    public:
        explicit Label(QWidget *parent);

    protected:
        void changeEvent(QEvent *event) override;
        void showEvent(QShowEvent *event) override;
        void paintEvent(QPaintEvent *event) override;

    private:
        static constexpr int buttonMargin = 5;

        static bool looksLikeButton();
        void updateMargin();
    };

    class Controller final : public QObject {
    public:
        explicit Controller(QWidget *tooltipParent, std::function<bool()> enabled = {});
        ~Controller() override;

        void addLeftOfButton(QPushButton *button, const QString &text, std::function<bool()> condition = {});
        void addAboveButton(QPushButton *button, const QString &text, std::function<bool()> condition = {});
        void addCursorTooltip(QPushButton *button, const QString &text, std::function<bool()> condition = {}, int yOffset = -16);
        void addAboveArea(QWidget *host, std::function<bool(const QPoint &, QString *, QRect *)> resolver, std::function<bool()> condition = {});
        void addRightOfArea(QWidget *host, std::function<bool(const QPoint &, QString *, QRect *)> resolver, std::function<bool()> condition = {});
        void hideAll() const;
        bool eventFilter(QObject *watched, QEvent *event) override;

    private:
        enum class Placement { Left, Above, Cursor, Right };

        struct ButtonRegistration {
            QPushButton *button;
            QLabel *tooltip;
            Placement placement;
            std::function<bool()> condition;
            int yOffset;

            [[nodiscard]] bool isActive() const;
        };

        struct AreaRegistration {
            QWidget *host;
            QLabel *tooltip;
            std::function<bool(const QPoint &, QString *, QRect *)> resolver;
            std::function<bool()> condition;
            Placement placement;

            [[nodiscard]] bool isActive() const;
        };

        [[nodiscard]] std::vector<QLabel *> labels() const;
        void showButtonTooltip(const ButtonRegistration &button, const QPoint &mouseGlobalPos) const;

        QWidget *_tooltipParent;
        std::function<bool()> _enabled;
        std::vector<ButtonRegistration> _buttons;
        std::vector<AreaRegistration> _areas;
    };

private:
    static QLabel *create(const QString &text, QWidget *parent);
    static QLabel *create(QWidget *parent);
    static void showExclusive(QLabel *tooltip, const std::vector<QLabel *> &tooltips);
    static void showLeftOfButton(const QPushButton *button, QLabel *tooltip, const std::vector<QLabel *> &tooltips);
    static void showAboveButton(const QPushButton *button, QLabel *tooltip, const std::vector<QLabel *> &tooltips, int margin = 4);
    static void showAboveRect(QLabel *tooltip, const QString &text, const QRect &targetRect, const std::vector<QLabel *> &tooltips, int margin = 4);
    static void showRightOfRect(QLabel *tooltip, const QString &text, const QRect &targetRect, const std::vector<QLabel *> &tooltips, int margin = 4);
};
