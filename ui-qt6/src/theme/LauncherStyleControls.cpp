#include "LauncherStyle.hpp"

#include <QFrame>
#include <QPainter>

static constexpr int comboBoxIconInset = 2;
static constexpr int tabTextSpacing = 2;
static constexpr int nativeLabelMargin = 24;

void LauncherStyle::drawControl(ControlElement element, const QStyleOption *option, QPainter *painter, const QWidget *widget) const {
    bool drawn = false;

    switch (element) {
        case CE_CheckBoxLabel:
        case CE_RadioButtonLabel:
            drawn = usesFusionTweaks() && drawCheckLabel(element, option, painter, widget);
            break;
        case CE_PushButtonLabel:
            drawn = usesLayoutTweaks() && drawPushButtonLabel(option, painter, widget);
            break;
        case CE_TabBarTabLabel:
            drawn = drawTabBarTabLabel(option, painter, widget);
            break;
        case CE_ComboBoxLabel:
            drawn = usesLayoutTweaks() && drawComboBoxLabel(option, painter, widget);
            break;
        case CE_HeaderLabel:
            drawn = usesLayoutTweaks() && drawHeaderLabel(option, painter, widget);
            break;
        case CE_ShapedFrame:
            drawn = usesLayoutTweaks() && drawSeparator(option, painter);
            break;
        case CE_ItemViewItem:
            if (usesFusionTweaks()) {
                drawn = drawFusionItemViewItem(option, painter, widget);
            } else if (usesWindowsTweaks()) {
                drawn = drawWindowsItemViewItem(option, painter, widget);
            }
            break;
        default: break;
    }

    if (!drawn) {
        QProxyStyle::drawControl(element, option, painter, widget);
    }
}

bool LauncherStyle::drawCheckLabel(ControlElement element, const QStyleOption *option, QPainter *painter, const QWidget *widget) const {
    const auto *button = qstyleoption_cast<const QStyleOptionButton *>(option);
    if (button == nullptr) {
        return false;
    }

    QStyleOptionButton adjusted = *button;
    for (const auto group : {QPalette::Active, QPalette::Inactive}) {
        QColor color = adjusted.palette.color(group, QPalette::Text);
        color.setAlpha(255);
        adjusted.palette.setColor(group, QPalette::WindowText, color);
    }

    QProxyStyle::drawControl(element, &adjusted, painter, widget);
    return true;
}

bool LauncherStyle::drawPushButtonLabel(const QStyleOption *option, QPainter *painter, const QWidget *widget) const {
    const auto *button = qstyleoption_cast<const QStyleOptionButton *>(option);
    if (button == nullptr || button->icon.isNull() || button->text.isEmpty()) {
        return false;
    }

    const int horizontalPadding = pushButtonHorizontalPadding(button, widget);

    IconLabel label;
    label.icon = button->icon;
    label.iconSize = iconSizeOr(button->iconSize, PM_ButtonIconSize, button, widget);
    label.contents = button->rect.adjusted(horizontalPadding, 0, -horizontalPadding, 0);
    label.state = button->state & State_On ? QIcon::On : QIcon::Off;
    label.alignLeft = widget != nullptr && widget->property("alignLeft").toBool();
    label.textSpacing = label.alignLeft ? qMax(0, horizontalPadding - iconTextSpacing) : 0;

    if (button->state & (State_Sunken | State_On)) {
        label.contents.translate(
            pixelMetric(PM_ButtonShiftHorizontal, button, widget), pixelMetric(PM_ButtonShiftVertical, button, widget));
    }

    if (!(button->state & State_Enabled)) {
        label.mode = QIcon::Disabled;
    } else if (button->state & State_MouseOver) {
        label.mode = QIcon::Active;
    }

    QStyleOptionButton textOption = *button;
    textOption.features &= ~QStyleOptionButton::HasMenu;
    drawIconLabel(CE_PushButtonLabel, label, textOption, QPalette::ButtonText, painter, widget);
    return true;
}

bool LauncherStyle::drawTabBarTabLabel(const QStyleOption *option, QPainter *painter, const QWidget *widget) const {
    const auto *tab = qstyleoption_cast<const QStyleOptionTab *>(option);
    if (tab == nullptr || tab->icon.isNull() || tab->text.isEmpty()) {
        return false;
    }

    const QRect textArea = subElementRect(SE_TabBarTabText, tab, widget);

    IconLabel label;
    label.icon = tab->icon;
    label.iconSize = iconSizeOr(tab->iconSize, PM_TabBarIconSize, tab, widget);
    label.contents = QRect(tab->rect.left(), textArea.top(), tab->rect.width(), textArea.height())
        .adjusted(elementPadding, elementPadding, -elementPadding, -elementPadding);
    label.mode = tab->state & State_Enabled ? QIcon::Normal : QIcon::Disabled;
    label.textSpacing = tabTextSpacing;

    drawIconLabel(CE_TabBarTabLabel, label, *tab, QPalette::WindowText, painter, widget);
    return true;
}

bool LauncherStyle::drawComboBoxLabel(const QStyleOption *option, QPainter *painter, const QWidget *widget) const {
    const auto *comboBox = qstyleoption_cast<const QStyleOptionComboBox *>(option);
    if (comboBox == nullptr || comboBox->editable || comboBox->currentIcon.isNull()) {
        return false;
    }

    const QRect editRect = subControlRect(CC_ComboBox, comboBox, SC_ComboBoxEditField, widget);
    painter->save();
    painter->setClipRect(editRect);

    const auto mode = comboBox->state & State_Enabled ? QIcon::Normal : QIcon::Disabled;
    const QPixmap pixmap = comboBox->currentIcon.pixmap(comboBox->iconSize, painter->device()->devicePixelRatioF(), mode);
    const QRect iconRect(editRect.left() + comboBoxIconInset, editRect.top(), comboBox->iconSize.width(), editRect.height());
    drawItemPixmap(painter, visualRect(comboBox->direction, editRect, iconRect), Qt::AlignCenter, pixmap);

    QRect textRect = editRect;
    textRect.setLeft(iconRect.right() + 1 + iconTextSpacing);
    drawItemText(painter,
        visualRect(comboBox->direction, editRect, textRect),
        visualAlignment(comboBox->direction, comboBox->textAlignment),
        comboBox->palette,
        comboBox->state & State_Enabled,
        comboBox->currentText);

    painter->restore();
    return true;
}

bool LauncherStyle::drawHeaderLabel(const QStyleOption *option, QPainter *painter, const QWidget *widget) const {
    const auto *header = qstyleoption_cast<const QStyleOptionHeader *>(option);
    if (header == nullptr) {
        return false;
    }

    QStyleOptionHeader adjusted = *header;
    if (!(adjusted.textAlignment & Qt::AlignVertical_Mask)) {
        adjusted.textAlignment |= Qt::AlignVCenter;
    }

    if (visualAlignment(adjusted.direction, adjusted.textAlignment) & Qt::AlignLeft) {
        const QRect shifted = adjusted.rect.adjusted(headerLabelShift(header, widget), 0, 0, 0);
        adjusted.rect = visualRect(adjusted.direction, header->rect, shifted);
    }

    QProxyStyle::drawControl(CE_HeaderLabel, &adjusted, painter, widget);
    return true;
}

bool LauncherStyle::drawSeparator(const QStyleOption *option, QPainter *painter) const {
    const auto *frame = qstyleoption_cast<const QStyleOptionFrame *>(option);
    if (frame == nullptr || (frame->frameShape != QFrame::HLine && frame->frameShape != QFrame::VLine)) {
        return false;
    }

    const QRect &rect = frame->rect;
    const QColor window = frame->palette.color(QPalette::Window);
    const QColor text = frame->palette.color(QPalette::WindowText);

    painter->save();
    // todo: test if looks good on other themes
    painter->setPen(QColor((window.red() * 4 + text.red()) / 5, (window.green() * 4 + text.green()) / 5, (window.blue() * 4 + text.blue()) / 5));
    if (frame->frameShape == QFrame::HLine) {
        painter->drawLine(rect.left(), rect.center().y(), rect.right(), rect.center().y());
    } else {
        painter->drawLine(rect.center().x(), rect.top(), rect.center().x(), rect.bottom());
    }
    painter->restore();
    return true;
}

bool LauncherStyle::drawFusionItemViewItem(const QStyleOption *option, QPainter *painter, const QWidget *widget) const {
    const auto *item = qstyleoption_cast<const QStyleOptionViewItem *>(option);
    if (item == nullptr || !hasLeadingIcon(*item)) {
        return false;
    }

    QStyleOptionViewItem panel = *item;
    panel.text.clear();
    panel.icon = QIcon();
    QProxyStyle::drawControl(CE_ItemViewItem, &panel, painter, widget);

    auto mode = QIcon::Normal;
    if (!(item->state & State_Enabled)) {
        mode = QIcon::Disabled;
    } else if (item->state & State_Selected) {
        mode = QIcon::Selected;
    }

    const QRect iconRect = itemViewIconRect(*item, widget);
    QRect paintedIconRect(QPoint(0, 0), item->icon.actualSize(iconRect.size(), mode));
    paintedIconRect.moveCenter(iconRect.center());
    item->icon.paint(painter, paintedIconRect, Qt::AlignCenter, mode);

    painter->save();
    painter->setFont(item->font);
    drawItemText(painter,
        itemViewTextRect(*item, widget),
        item->displayAlignment | Qt::AlignVCenter,
        item->palette,
        item->state & State_Enabled,
        item->text,
        item->state & State_Selected ? QPalette::HighlightedText : QPalette::Text);
    painter->restore();
    return true;
}

bool LauncherStyle::drawWindowsItemViewItem(const QStyleOption *option, QPainter *painter, const QWidget *widget) const {
    const auto *item = qstyleoption_cast<const QStyleOptionViewItem *>(option);
    if (item == nullptr || item->icon.isNull() || !hasSubtleItemViewSelection(widget)) {
        return false;
    }

    if (!(item->state & State_Selected) || !(item->state & State_Enabled)) {
        return false;
    }

    QStyleOptionViewItem adjusted = *item;
    const QPixmap pixmap = item->icon.pixmap(itemViewIconRect(*item, widget).size(), painter->device()->devicePixelRatioF());
    adjusted.icon = QIcon(pixmap);
    adjusted.icon.addPixmap(pixmap, QIcon::Selected);
    QProxyStyle::drawControl(CE_ItemViewItem, &adjusted, painter, widget);
    return true;
}

template<typename Option>
void LauncherStyle::drawIconLabel(ControlElement element, const IconLabel &label, const Option &option, QPalette::ColorRole textRole,
    QPainter *painter, const QWidget *widget) const {
    const QSize textSize = option.fontMetrics.size(Qt::TextShowMnemonic, option.text);
    const int labelWidth = label.iconSize.width() + iconTextSpacing + textSize.width();

    QRect labelRect(QPoint(0, 0), QSize(labelWidth, qMax(label.iconSize.height(), textSize.height())));
    labelRect.moveCenter(label.contents.center());
    if (label.alignLeft) {
        labelRect.moveLeft(label.contents.left());
    }

    QRect iconRect(labelRect.topLeft(), label.iconSize);
    iconRect.moveTop(labelRect.top() + (labelRect.height() - label.iconSize.height()) / 2);

    QRect textRect(iconRect.right() + iconTextSpacing + label.textSpacing, labelRect.top(), textSize.width(), labelRect.height());

    iconRect = visualRect(option.direction, label.contents, iconRect);
    textRect = visualRect(option.direction, label.contents, textRect);

    QRect paintedIconRect(QPoint(0, 0), label.icon.actualSize(iconRect.size(), label.mode, label.state));
    paintedIconRect.moveCenter(iconRect.center());
    label.icon.paint(painter, paintedIconRect, Qt::AlignCenter, label.mode, label.state);

    if (!usesWindowsTweaks()) {
        drawItemText(painter,
            textRect,
            Qt::AlignVCenter | Qt::AlignLeft | Qt::TextShowMnemonic,
            option.palette,
            option.state & State_Enabled,
            option.text,
            textRole);
        return;
    }

    Option textOption = option;
    textOption.icon = QIcon();
    textOption.rect = textRect.adjusted(-nativeLabelMargin, -nativeLabelMargin, nativeLabelMargin, nativeLabelMargin);
    if (element == CE_TabBarTabLabel) {
        textOption.rect.translate(textRect.center() - QProxyStyle::subElementRect(SE_TabBarTabText, &textOption, widget).center());
    }

    QProxyStyle::drawControl(element, &textOption, painter, widget);
}
