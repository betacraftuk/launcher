#include "LauncherStyle.hpp"

#include <QApplication>
#include <QImage>
#include <QPainter>
#include <QStyleHints>

static constexpr qreal windows11TickOffset = 0.5;
static constexpr int windows11FrameRadius = 4;

void LauncherStyle::drawPrimitive(PrimitiveElement element, const QStyleOption *option, QPainter *painter, const QWidget *widget) const {
    switch (element) {
        case PE_FrameFocusRect:
            if (usesFusionTweaks() && isItemView(widget)) {
                return;
            }
            break;
        case PE_FrameGroupBox:
            if (isWindows11() && drawSubtleGroupBoxFrame(option, painter)) {
                return;
            }
            break;
        case PE_IndicatorCheckBox:
        case PE_IndicatorRadioButton:
#ifdef _WIN32
            if (usesFusionTweaks() && !isItemView(widget)) {
                drawAppColoredIndicator(element, option, painter, widget);
                return;
            }
#endif
            if (element == PE_IndicatorCheckBox && isWindows11() && (option->state & State_On)) {
                drawCenteredTickCheckBox(option, painter, widget);
                return;
            }
            break;
        case PE_IndicatorBranch:
            if (const qreal scale = branchIndicatorScale(widget); (option->state & State_Children) && scale != 1.0) {
                drawScaledBranchIndicator(scale, option, painter, widget);
                return;
            }
            break;
        default: break;
    }

    QProxyStyle::drawPrimitive(element, option, painter, widget);
}

void LauncherStyle::drawAppColoredIndicator(PrimitiveElement element, const QStyleOption *option, QPainter *painter, const QWidget *widget) const {
    const QPalette appPalette = QApplication::palette();
    const auto drawAdjusted = [&](auto adjusted) {
        for (const auto group : {QPalette::Active, QPalette::Inactive}) {
            adjusted.palette.setColor(group, QPalette::Base, appPalette.color(group, QPalette::Base));
            adjusted.palette.setColor(group, QPalette::Button, appPalette.color(group, QPalette::Button));
        }
        QProxyStyle::drawPrimitive(element, &adjusted, painter, widget);
    };

    if (const auto *button = qstyleoption_cast<const QStyleOptionButton *>(option)) {
        drawAdjusted(*button);
    } else {
        drawAdjusted(*option);
    }
}

bool LauncherStyle::drawSubtleGroupBoxFrame(const QStyleOption *option, QPainter *painter) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    const auto *frame = qstyleoption_cast<const QStyleOptionFrame *>(option);
    if (frame == nullptr || (frame->features & QStyleOptionFrame::Flat)) {
        return false;
    }

    const auto colorScheme = QGuiApplication::styleHints()->colorScheme();
    if (colorScheme == Qt::ColorScheme::Unknown) {
        return false;
    }

    const QColor color = colorScheme == Qt::ColorScheme::Dark ? QColor(255, 255, 255, 0x12) : QColor(0, 0, 0, 0x0F);
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(color);
    painter->setBrush(Qt::NoBrush);
    painter->drawRoundedRect(QRectF(frame->rect).adjusted(1.5, 1.5, -1.5, -1.5), windows11FrameRadius, windows11FrameRadius);
    painter->restore();
    return true;
#else
    Q_UNUSED(option)
    Q_UNUSED(painter)
    return false;
#endif
}

void LauncherStyle::drawCenteredTickCheckBox(const QStyleOption *option, QPainter *painter, const QWidget *widget) const {
    const qreal dpr = painter->device()->devicePixelRatioF();
    const qreal offset = qRound(windows11TickOffset * dpr) / dpr;
    const QRect tickArea = option->rect.adjusted(2, 2, -2, -2);

    painter->save();
    painter->setClipRegion(QRegion(option->rect).subtracted(tickArea), Qt::IntersectClip);
    QProxyStyle::drawPrimitive(PE_IndicatorCheckBox, option, painter, widget);
    painter->restore();

    painter->save();
    painter->setClipRect(tickArea, Qt::IntersectClip);
    painter->translate(offset, -offset);
    QProxyStyle::drawPrimitive(PE_IndicatorCheckBox, option, painter, widget);
    painter->restore();
}

qreal LauncherStyle::branchIndicatorScale(const QWidget *widget) {
    if (widget == nullptr) {
        return 1.0;
    }

    bool ok = false;
    const qreal scale = widget->property("branchIndicatorScale").toReal(&ok);
    return ok && scale > 0 ? scale : 1.0;
}

void LauncherStyle::drawScaledBranchIndicator(const qreal scale, const QStyleOption *option, QPainter *painter, const QWidget *widget) const {
    constexpr qreal oversample = 4;
    const qreal dpr = painter->device()->devicePixelRatioF();

    QImage source(option->rect.size() * dpr * oversample, QImage::Format_ARGB32_Premultiplied);
    source.setDevicePixelRatio(dpr * oversample);
    source.fill(Qt::transparent);

    auto sourceOption = *option;
    sourceOption.rect.moveTopLeft(QPoint(0, 0));

    QPainter sourcePainter(&source);
    QProxyStyle::drawPrimitive(PE_IndicatorBranch, &sourceOption, &sourcePainter, widget);
    sourcePainter.end();

    int left = source.width(), top = source.height(), right = -1, bottom = -1;
    for (int y = 0; y < source.height(); y++) {
        const auto *line = reinterpret_cast<const QRgb *>(source.constScanLine(y));
        for (int x = 0; x < source.width(); x++) {
            if (qAlpha(line[x]) == 0) {
                continue;
            }
            left = qMin(left, x);
            right = qMax(right, x);
            top = qMin(top, y);
            bottom = qMax(bottom, y);
        }
    }

    if (right < 0) {
        return;
    }

    QImage arrow = source.copy(QRect(QPoint(left, top), QPoint(right, bottom)));
    arrow.setDevicePixelRatio(1);
    arrow = arrow.scaled((QSizeF(arrow.size()) * scale / oversample).toSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
    arrow.setDevicePixelRatio(dpr);

    const QSizeF arrowSize = QSizeF(arrow.size()) / dpr;
    const QPointF origin = QRectF(option->rect).center() - QPointF(arrowSize.width(), arrowSize.height()) / 2;
    painter->drawImage(origin, arrow);
}
