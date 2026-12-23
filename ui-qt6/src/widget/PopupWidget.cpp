#include "PopupWidget.hpp"

#include <QEvent>
#include <QGraphicsDropShadowEffect>
#include <QLayout>
#include <QPainter>
#include <QPainterPath>

PopupWidget::PopupWidget(const QColor &accentColor, QWidget *parent) :
    QWidget(parent), _accentColor{accentColor}, _shadow{new QGraphicsDropShadowEffect(this)} {
    _shadow->setBlurRadius(14);
    _shadow->setOffset(0, 3);
    setGraphicsEffect(_shadow);
}

int PopupWidget::preferredHeight(const int width) const {
    const auto *rootLayout = layout();
    if (rootLayout == nullptr) {
        return sizeHint().height();
    }

    const int h = rootLayout->hasHeightForWidth() ? rootLayout->heightForWidth(width) : rootLayout->sizeHint().height();
    return qMax(h, rootLayout->minimumSize().height());
}

void PopupWidget::updateAppearance() {
    const bool isDark = palette().color(QPalette::Window).lightness() < 128;
    _shadow->setColor(QColor(0, 0, 0, isDark ? 95 : 42));
}

void PopupWidget::paintEvent(QPaintEvent *) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    const QColor windowColor = palette().color(QPalette::Window);
    const bool isDark = windowColor.lightness() < 128;

    const QColor surfaceBase = isDark ? palette().color(QPalette::Button).lighter(118) : palette().color(QPalette::Base);
    const QColor fillColor = blendColor(surfaceBase, _accentColor, isDark ? 0.14 : 0.08);
    const QColor borderColor = blendColor(palette().color(QPalette::Mid), _accentColor, isDark ? 0.35 : 0.30);

    const QRectF bounds = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    QPainterPath path;
    path.addRoundedRect(bounds, 4.0, 4.0);

    painter.fillPath(path, fillColor);

    painter.setPen(QPen(borderColor, 1.0));
    painter.setBrush(Qt::NoBrush);
    painter.drawPath(path);
}

void PopupWidget::showEvent(QShowEvent *event) {
    QWidget::showEvent(event);
    emit visibilityChanged();
}

void PopupWidget::hideEvent(QHideEvent *event) {
    QWidget::hideEvent(event);
    emit visibilityChanged();
}

void PopupWidget::changeEvent(QEvent *event) {
    QWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange) {
        updateAppearance();
        update();
    }
}

QColor PopupWidget::blendColor(const QColor &base, const QColor &tint, const qreal ratio) {
    return QColor(
        qRound(base.red() * (1.0 - ratio) + tint.red() * ratio),
        qRound(base.green() * (1.0 - ratio) + tint.green() * ratio),
        qRound(base.blue() * (1.0 - ratio) + tint.blue() * ratio),
        base.alpha()
    );
}
