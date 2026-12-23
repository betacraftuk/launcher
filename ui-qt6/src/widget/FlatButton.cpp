#include "FlatButton.hpp"

#include <QGraphicsDropShadowEffect>
#include <QPalette>
#include <QStyleOptionButton>
#include <QStylePainter>
#include <QBoxLayout>

#include "../theme/icons/Icons.hpp"

FlatButton::FlatButton(QWidget *parent) : QPushButton(parent) {
    setFixedSize(ButtonSize, ButtonSize);
    setIconSize({IconSize, IconSize});
    updateStyle();
}

FlatButton::FlatButton(const QString &iconName, QWidget *parent) : FlatButton(parent) {
    setFlatIcon(iconName);
}

FlatButton::FlatButton(const QString &iconName, const QColor &iconColor, QWidget *parent) : FlatButton(parent) {
    setFlatIcon(iconName, iconColor);
}

void FlatButton::setHighlighted(const bool highlighted) {
    if (_highlighted == highlighted) {
        return;
    }

    _highlighted = highlighted;
    updateStyle();
}

void FlatButton::changeEvent(QEvent *event) {
    QPushButton::changeEvent(event);

    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::EnabledChange) {
        updateIcon();
    }
    if (event->type() == QEvent::PaletteChange) {
        updateStyle();
    }
}

void FlatButton::setFlatIcon(const QString &iconName, const QColor &iconColor) {
    _hasIcon = true;
    _iconName = iconName;
    _iconColor = iconColor;
    _hasCustomIconColor = iconColor.isValid();
    updateIcon();
}

void FlatButton::updateIcon() {
    if (!_hasIcon) {
        return;
    }

    const QColor normalColor = _hasCustomIconColor ? _iconColor : palette().color(QPalette::ButtonText);
    const QColor disabledColor = palette().color(QPalette::Disabled, QPalette::ButtonText);

    QIcon icon;
    icon.addPixmap(Icons::getIcon(_iconName, normalColor).pixmap(iconSize()), QIcon::Normal, QIcon::Off);
    icon.addPixmap(Icons::getIcon(_iconName, normalColor).pixmap(iconSize()), QIcon::Active, QIcon::Off);
    icon.addPixmap(Icons::getIcon(_iconName, disabledColor).pixmap(iconSize()), QIcon::Disabled, QIcon::Off);
    setIcon(icon);
}

void FlatButton::setStyleSheetIfChanged(const QString &styleSheet) {
    if (this->styleSheet() != styleSheet) {
        setStyleSheet(styleSheet);
    }
}

void FlatButton::updateStyle() {
    if (_highlighted) {
        setStyleSheetIfChanged("QPushButton { border: none; background: rgba(255,220,0,40); border-radius: 4px; }"
                               "QPushButton:hover { background: rgba(255,220,0,80); }");
        return;
    }

    QColor hover = palette().color(QPalette::ButtonText);
    hover.setAlpha(30);
    setStyleSheetIfChanged(QString("QPushButton { border: none; background: none; border-radius: 4px; }"
                                   "QPushButton:hover { background: %1; }").arg(hover.name(QColor::HexArgb)));
}

FlatButtonGroup::FlatButtonGroup(QWidget *parent, Qt::Orientation orientation) :
    QWidget(parent), _orientation{orientation},
    _layout{new QBoxLayout(orientation == Qt::Vertical ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight, this)},
    _shadow{new QGraphicsDropShadowEffect(this)} {
    _layout->setSpacing(0);
    _layout->setContentsMargins(0, 0, 0, 0);
    _layout->setAlignment(Qt::AlignBottom | Qt::AlignRight);

    setLayout(_layout);

    _shadow->setBlurRadius(8);
    _shadow->setOffset(0, 1);
    setGraphicsEffect(_shadow);
    updateShadow();
}

void FlatButtonGroup::paintEvent(QPaintEvent *) {
    QStylePainter painter(this);
    QStyleOptionButton option;
    option.initFrom(this);
    option.state |= QStyle::State_Raised;
    option.state &= ~QStyle::State_MouseOver;

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(palette().base());
    painter.drawRoundedRect(QRectF(rect()).adjusted(1.5, 1.5, -1.5, -1.5), BackgroundRadius, BackgroundRadius);
    painter.restore();

    painter.drawControl(QStyle::CE_PushButtonBevel, option);

    QColor line = palette().color(QPalette::ButtonText);
    line.setAlpha(60);
    painter.setPen(line);
    for (const auto *separator : _separators) {
        if (_orientation == Qt::Vertical) {
            const auto rect = separator->geometry().adjusted(SeparatorInset, 0, -SeparatorInset, 0);
            painter.drawLine(rect.left(), rect.center().y(), rect.right(), rect.center().y());
        } else {
            const auto rect = separator->geometry().adjusted(0, SeparatorInset, 0, -SeparatorInset);
            painter.drawLine(rect.center().x(), rect.top(), rect.center().x(), rect.bottom());
        }
    }
}

void FlatButtonGroup::changeEvent(QEvent *event) {
    QWidget::changeEvent(event);

    if (event->type() == QEvent::StyleChange) {
        updateFixedSize();
    }
    if (event->type() == QEvent::StyleChange || event->type() == QEvent::PaletteChange) {
        updateShadow();
    }
}

void FlatButtonGroup::updateShadow() {
    const bool isDark = palette().color(QPalette::Window).lightness() < 128;
    _shadow->setColor(QColor(0, 0, 0, isDark ? 110 : 50));
}

void FlatButtonGroup::addButton(QPushButton *button) {
    _layout->addWidget(button);
    updateFixedSize();
}

QWidget *FlatButtonGroup::addSeparator() {
    auto *separator = new QWidget(this);
    const int extent = style()->pixelMetric(QStyle::PM_ToolBarSeparatorExtent, nullptr, this);
    if (_orientation == Qt::Vertical) {
        separator->setFixedSize(FlatButton::ButtonSize, extent);
    } else {
        separator->setFixedSize(extent, FlatButton::ButtonSize);
    }
    _separators.append(separator);
    _layout->addWidget(separator);
    updateFixedSize();
    return separator;
}

void FlatButtonGroup::updateFixedSize() {
    const int frame = style()->pixelMetric(QStyle::PM_DefaultFrameWidth, nullptr, this);
    _layout->setContentsMargins(frame, frame, frame, frame);

    int length = 0;
    for (int i = 0; i < _layout->count(); i++) {
        const auto *item = _layout->itemAt(i);
        if (const auto *widget = item->widget()) {
            length += _orientation == Qt::Vertical ? widget->height() : widget->width();
        }
    }

    if (_orientation == Qt::Vertical) {
        setFixedSize(FlatButton::ButtonSize + 2 * frame, length + 2 * frame);
    } else {
        setFixedSize(length + 2 * frame, FlatButton::ButtonSize + 2 * frame);
    }
}
