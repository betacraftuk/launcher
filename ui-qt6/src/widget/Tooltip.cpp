#include "Tooltip.hpp"

#include <QApplication>
#include <QMouseEvent>
#include <QStyle>
#include <QStyleOptionButton>
#include <QStylePainter>

#include <algorithm>
#include <utility>

#ifdef _WIN32
#include <windows.h>
#include <dwmapi.h>
#endif

#include "../theme/LauncherStyle.hpp"

Tooltip::Label::Label(QWidget *parent) : QLabel(parent) {
    setWindowFlag(Qt::ToolTip);
    updateMargin();
}

void Tooltip::Label::changeEvent(QEvent *event) {
    QLabel::changeEvent(event);
    if (event->type() == QEvent::StyleChange) {
        updateMargin();
        adjustSize();
    }
}

void Tooltip::Label::showEvent(QShowEvent *event) {
    QLabel::showEvent(event);

#ifdef _WIN32
    constexpr DWORD cornerPreferenceAttribute = 33;
    constexpr DWORD defaultCorners = 0;
    constexpr DWORD smallCorners = 3;
    const DWORD corners = LauncherStyle::isWindows11Active() ? smallCorners : defaultCorners;
    DwmSetWindowAttribute(reinterpret_cast<HWND>(winId()), cornerPreferenceAttribute, &corners, sizeof(corners));
#endif
}

void Tooltip::Label::paintEvent(QPaintEvent *event) {
    if (looksLikeButton()) {
        QStylePainter painter(this);
        QStyleOptionButton option;
        option.initFrom(this);
        option.state |= QStyle::State_Raised;
        option.state &= ~(QStyle::State_MouseOver | QStyle::State_HasFocus);
        painter.drawControl(QStyle::CE_PushButtonBevel, option);
    }

    QLabel::paintEvent(event);
}

bool Tooltip::Label::looksLikeButton() {
#ifdef __APPLE__
    return false;
#else
    return !LauncherStyle::isWindows11Active();
#endif
}

void Tooltip::Label::updateMargin() {
    setMargin(looksLikeButton() ? buttonMargin : 1 + style()->pixelMetric(QStyle::PM_ToolTipLabelFrameWidth, nullptr, this));
}

QLabel *Tooltip::create(const QString &text, QWidget *parent) {
    auto *tooltip = create(parent);
    tooltip->setText(text);
    tooltip->adjustSize();
    return tooltip;
}

QLabel *Tooltip::create(QWidget *parent) {
    auto *tooltip = new Label(parent);
    tooltip->hide();
    return tooltip;
}

void Tooltip::showExclusive(QLabel *tooltip, const std::vector<QLabel *> &tooltips) {
    for (auto *candidate : tooltips) {
        if (candidate != nullptr && candidate != tooltip && !candidate->isHidden()) {
            candidate->hide();
        }
    }

    if (tooltip != nullptr && tooltip->isHidden()) {
        tooltip->show();
    }
}

void Tooltip::showLeftOfButton(const QPushButton *button, QLabel *tooltip, const std::vector<QLabel *> &tooltips) {
    if (button == nullptr || tooltip == nullptr) {
        showExclusive(nullptr, tooltips);
        return;
    }

    showExclusive(tooltip, tooltips);

    const auto buttonTopLeft = button->mapToGlobal(QPoint(0, 0));
    const auto heightOffsetToCenter = (button->height() - tooltip->height()) / 2;
    tooltip->move(buttonTopLeft.x() - button->width() / 4 - tooltip->width(), buttonTopLeft.y() + heightOffsetToCenter);
}

void Tooltip::showAboveButton(const QPushButton *button, QLabel *tooltip, const std::vector<QLabel *> &tooltips, const int margin) {
    if (button == nullptr || tooltip == nullptr) {
        showExclusive(nullptr, tooltips);
        return;
    }

    showExclusive(tooltip, tooltips);

    const auto buttonTopLeft = button->mapToGlobal(QPoint(0, 0));
    const auto widthOffsetToCenter = (button->width() - tooltip->width()) / 2;
    tooltip->move(buttonTopLeft.x() + widthOffsetToCenter, buttonTopLeft.y() - tooltip->height() - margin);
}

void Tooltip::showAboveRect(
    QLabel *tooltip, const QString &text, const QRect &targetRect, const std::vector<QLabel *> &tooltips, const int margin) {
    if (tooltip == nullptr) {
        showExclusive(nullptr, tooltips);
        return;
    }

    if (tooltip->text() != text) {
        tooltip->setText(text);
        tooltip->adjustSize();
    }

    showExclusive(tooltip, tooltips);

    const int x = targetRect.left() + (targetRect.width() - tooltip->width()) / 2;
    tooltip->move(x, targetRect.top() - tooltip->height() - margin);
}

void Tooltip::showRightOfRect(
    QLabel *tooltip, const QString &text, const QRect &targetRect, const std::vector<QLabel *> &tooltips, const int margin) {
    if (tooltip == nullptr) {
        showExclusive(nullptr, tooltips);
        return;
    }

    if (tooltip->text() != text) {
        tooltip->setText(text);
        tooltip->adjustSize();
    }

    showExclusive(tooltip, tooltips);
    tooltip->move(targetRect.right() + margin, targetRect.top() + (targetRect.height() - tooltip->height()) / 2);
}

Tooltip::Controller::Controller(QWidget *tooltipParent, std::function<bool()> enabled) :
    QObject(tooltipParent), _tooltipParent(tooltipParent), _enabled(std::move(enabled)) {
    qApp->installEventFilter(this);

    connect(qApp, &QGuiApplication::applicationStateChanged, this, [this](const Qt::ApplicationState state) {
        if (state != Qt::ApplicationActive) {
            hideAll();
        }
    });
}

Tooltip::Controller::~Controller() {
    if (qApp != nullptr) {
        qApp->removeEventFilter(this);
    }
}

void Tooltip::Controller::addLeftOfButton(QPushButton *button, const QString &text, std::function<bool()> condition) {
    _buttons.push_back({button, create(text, _tooltipParent), Placement::Left, std::move(condition), 0});
}

void Tooltip::Controller::addAboveButton(QPushButton *button, const QString &text, std::function<bool()> condition) {
    _buttons.push_back({button, create(text, _tooltipParent), Placement::Above, std::move(condition), 0});
}

void Tooltip::Controller::addCursorTooltip(QPushButton *button, const QString &text, std::function<bool()> condition, const int yOffset) {
    _buttons.push_back({button, create(text, _tooltipParent), Placement::Cursor, std::move(condition), yOffset});
}

void Tooltip::Controller::addAboveArea(
    QWidget *host, std::function<bool(const QPoint &, QString *, QRect *)> resolver, std::function<bool()> condition) {
    _areas.push_back({host, create(_tooltipParent), std::move(resolver), std::move(condition), Placement::Above});
}

void Tooltip::Controller::addRightOfArea(
    QWidget *host, std::function<bool(const QPoint &, QString *, QRect *)> resolver, std::function<bool()> condition) {
    _areas.push_back({host, create(_tooltipParent), std::move(resolver), std::move(condition), Placement::Right});
}

void Tooltip::Controller::hideAll() const {
    showExclusive(nullptr, labels());
}

bool Tooltip::Controller::eventFilter(QObject *watched, QEvent *event) {
    if (_enabled && !_enabled()) {
        hideAll();
        return false;
    }

    if (event->type() != QEvent::MouseMove) {
        return false;
    }

    const auto *mouseEvent = dynamic_cast<QMouseEvent *>(event);
    if (mouseEvent == nullptr) {
        return false;
    }

    const auto *widget = qobject_cast<QWidget *>(watched);
    if (widget == nullptr) {
        return false;
    }
    const auto ownLabels = labels();
    if (std::find(ownLabels.begin(), ownLabels.end(), widget) != ownLabels.end()) {
        return false;
    }
    if (widget->window() != _tooltipParent->window()) {
        hideAll();
        return false;
    }

    const QPoint mouseGlobalPos = mouseEvent->globalPosition().toPoint();

    for (const auto &button : _buttons) {
        if (!button.isActive()) {
            continue;
        }
        if (button.button->rect().translated(button.button->mapToGlobal(QPoint(0, 0))).contains(mouseGlobalPos)) {
            showButtonTooltip(button, mouseGlobalPos);
            return false;
        }
    }

    for (const auto &area : _areas) {
        if (!area.isActive()) {
            continue;
        }
        QString text;
        QRect targetRect;
        if (area.resolver(mouseGlobalPos, &text, &targetRect)) {
            if (area.placement == Placement::Right) {
                showRightOfRect(area.tooltip, text, targetRect, labels());
            } else {
                showAboveRect(area.tooltip, text, targetRect, labels());
            }
            return false;
        }
    }

    hideAll();
    return false;
}

bool Tooltip::Controller::ButtonRegistration::isActive() const {
    return button != nullptr && button->isVisible() && (!condition || condition());
}

bool Tooltip::Controller::AreaRegistration::isActive() const {
    return host != nullptr && host->isVisible() && (!condition || condition());
}

std::vector<QLabel *> Tooltip::Controller::labels() const {
    std::vector<QLabel *> result;
    result.reserve(_buttons.size() + _areas.size());
    for (const auto &button : _buttons) {
        result.push_back(button.tooltip);
    }
    for (const auto &area : _areas) {
        result.push_back(area.tooltip);
    }
    return result;
}

void Tooltip::Controller::showButtonTooltip(const ButtonRegistration &button, const QPoint &mouseGlobalPos) const {
    if (button.placement == Placement::Left) {
        showLeftOfButton(button.button, button.tooltip, labels());
        return;
    }

    if (button.placement == Placement::Above) {
        showAboveButton(button.button, button.tooltip, labels());
        return;
    }

    showExclusive(button.tooltip, labels());
    button.tooltip->move(mouseGlobalPos.x(), mouseGlobalPos.y() + button.yOffset);
}
