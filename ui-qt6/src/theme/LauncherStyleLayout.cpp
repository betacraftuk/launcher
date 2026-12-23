#include "LauncherStyle.hpp"

#include <QAbstractItemView>
#include <QApplication>
#include <QFontMetrics>

static constexpr int buttonIconSize = 14;
static constexpr int tabBarIconSize = 16;
static constexpr int windowsListIconSize = 24;
static constexpr int lineEditIconMargin = 5;
static constexpr int toolTipPadding = 3;
static constexpr int groupTitleContentSpacing = 4;
static constexpr int comboBoxBaseIconTextSpacing = 3;
static constexpr int itemViewTextMargin = 4;
static constexpr int itemViewVerticalPadding = 2;

QSize LauncherStyle::sizeFromContents(ContentsType type, const QStyleOption *option, const QSize &size, const QWidget *widget) const {
    QSize contentsSize = QProxyStyle::sizeFromContents(type, option, size, widget);

    if (!usesLayoutTweaks()) {
        return contentsSize;
    }

    switch (type) {
        case CT_PushButton:
            return pushButtonSize(option, size, contentsSize, widget);
        case CT_ItemViewItem:
            return itemViewItemSize(option, contentsSize, widget);
        case CT_LineEdit:
            if (usesWindowsTweaks()) {
                contentsSize.rheight() += (elementPadding + 1) * 2;
            }
            break;
        case CT_ToolButton:
            if (usesWindowsTweaks()) {
                contentsSize.rheight() += (elementPadding + 1) * (isWindows11() ? 3 : 2);
            }
            break;
        case CT_HeaderSection:
            contentsSize.setHeight(itemViewRowHeight(widget != nullptr ? widget->font() : QApplication::font(),
                widget != nullptr ? widget->parentWidget() : nullptr));
            contentsSize.rwidth() += headerLabelShift(option, widget);
            break;
        case CT_ComboBox:
            contentsSize.rheight() += (elementPadding + 1) * 2;
            contentsSize.rwidth() += elementPadding * (usesWindowsTweaks() ? 6 : 2);
            if (const auto *comboBox = qstyleoption_cast<const QStyleOptionComboBox *>(option);
                comboBox && !comboBox->currentIcon.isNull()) {
                contentsSize.rwidth() += iconTextSpacing - comboBoxBaseIconTextSpacing;
            }
            break;
        case CT_TabBarTab:
            contentsSize.rheight() += (elementPadding + 1) * 2;
            contentsSize.rwidth() += elementPadding * 2;
            break;
        default: break;
    }

    return contentsSize;
}

int LauncherStyle::pixelMetric(PixelMetric metric, const QStyleOption *option, const QWidget *widget) const {
    if (usesWindowsTweaks() && metric == PM_ListViewIconSize) {
        return windowsListIconSize;
    }

    if (usesLayoutTweaks()) {
        switch (metric) {
            case PM_ButtonIconSize:
            case PM_LineEditIconSize:
                return buttonIconSize;
            case PM_TabBarIconSize:
                return tabBarIconSize;
            case PM_LineEditIconMargin:
                return lineEditIconMargin;
            case PM_ToolTipLabelFrameWidth:
                return toolTipPadding;
            case PM_FocusFrameHMargin:
                if (isItemView(widget)) {
                    return itemViewTextMargin;
                }
                break;
            default: break;
        }
    }

    return QProxyStyle::pixelMetric(metric, option, widget);
}

QRect LauncherStyle::subControlRect(
    ComplexControl control, const QStyleOptionComplex *option, SubControl subControl, const QWidget *widget) const {
    QRect rect = QProxyStyle::subControlRect(control, option, subControl, widget);

    if (usesLayoutTweaks() && control == CC_ComboBox && subControl == SC_ComboBoxEditField) {
        return rect.adjusted(elementPadding * 2, elementPadding, -elementPadding * 2, -elementPadding);
    }

    if (!usesFusionTweaks() || control != CC_GroupBox) {
        return rect;
    }

    if (subControl == SC_GroupBoxFrame || subControl == SC_GroupBoxContents) {
        const auto *groupBox = qstyleoption_cast<const QStyleOptionGroupBox *>(option);
        if (groupBox != nullptr && !groupBox->text.isEmpty()) {
            rect.adjust(0, groupTitleContentSpacing, 0, 0);
        }
    }

    if (!(option->subControls & SC_GroupBoxCheckBox)) {
        return rect;
    }

    if (subControl == SC_GroupBoxCheckBox) {
        const QRect labelRect = QProxyStyle::subControlRect(control, option, SC_GroupBoxLabel, widget);
        if (labelRect.isValid()) {
            rect.moveTop(labelRect.top() + (labelRect.height() - rect.height()) / 2);
        }
        rect.translate(-1, 1);
    } else if (subControl == SC_GroupBoxLabel) {
        rect.translate(0, 1);
    }

    return rect;
}

QRect LauncherStyle::subElementRect(SubElement element, const QStyleOption *option, const QWidget *widget) const {
    if (usesWindowsTweaks() && (element == SE_ItemViewItemDecoration || element == SE_ItemViewItemText)) {
        const auto *item = qstyleoption_cast<const QStyleOptionViewItem *>(option);
        if (item && hasLeadingIcon(*item) && item->direction == Qt::LeftToRight) {
            if (element == SE_ItemViewItemDecoration) {
                return itemViewIconRect(*item, widget);
            }

            QRect textRect = QProxyStyle::subElementRect(element, option, widget);
            const int margin = pixelMetric(PM_FocusFrameHMargin, item, widget) + 1;
            textRect.setLeft(itemViewIconSlotRect(*item, widget).right() + 1 + itemViewIconPadding * 2 - margin);
            return textRect;
        }
    }

    return QProxyStyle::subElementRect(element, option, widget);
}

QSize LauncherStyle::pushButtonSize(const QStyleOption *option, const QSize &contents, const QSize &baseSize, const QWidget *widget) const {
    const auto *button = qstyleoption_cast<const QStyleOptionButton *>(option);
    const int horizontalPadding = pushButtonHorizontalPadding(option, widget);
    int width = contents.width();

    if (button && !button->icon.isNull() && !button->text.isEmpty()) {
        const QSize iconSize = iconSizeOr(button->iconSize, PM_ButtonIconSize, button, widget);
        const int textWidth = button->fontMetrics.size(Qt::TextShowMnemonic, button->text).width();
        const bool alignLeft = widget != nullptr && widget->property("alignLeft").toBool();
        const int spacing = alignLeft ? qMax(iconTextSpacing, horizontalPadding) : iconTextSpacing;
        width = iconSize.width() + spacing + textWidth;
    }

    return {width + horizontalPadding * 2, baseSize.height() + (elementPadding + 1) * 2};
}

QSize LauncherStyle::itemViewItemSize(const QStyleOption *option, const QSize &baseSize, const QWidget *widget) const {
    QSize itemSize = baseSize;

    if (const auto *item = qstyleoption_cast<const QStyleOptionViewItem *>(option);
        item && usesWindowsTweaks() && hasLeadingIcon(*item)) {
        const int itemTextMargin = pixelMetric(PM_FocusFrameHMargin, item, widget) + 1;
        const int baseTextOffset = item->decorationSize.width() + itemTextMargin * 2;
        const int textOffset = itemViewIconSlotRect(*item, widget).width() + itemViewIconPadding * 2;
        itemSize.rwidth() += qMax(0, textOffset - baseTextOffset);
    }

    const int rowHeight = itemViewRowHeight(widget != nullptr ? widget->font() : QApplication::font(), widget);
    itemSize.setHeight(qMax(itemSize.height() + itemViewVerticalPadding * 2, rowHeight));
    return itemSize;
}

QSize LauncherStyle::iconSizeOr(const QSize &iconSize, PixelMetric fallback, const QStyleOption *option, const QWidget *widget) const {
    if (iconSize.isValid()) {
        return iconSize;
    }

    const int size = pixelMetric(fallback, option, widget);
    return {size, size};
}

int LauncherStyle::pushButtonHorizontalPadding(const QStyleOption *option, const QWidget *widget) const {
    return pixelMetric(PM_ButtonMargin, option, widget) + 4;
}

int LauncherStyle::headerLabelShift(const QStyleOption *option, const QWidget *widget) const {
    const int itemTextMargin = pixelMetric(PM_FocusFrameHMargin, option, widget) + 1;
    return qMax(0, itemTextMargin - pixelMetric(PM_HeaderMargin, option, widget));
}

int LauncherStyle::itemViewRowHeight(const QFont &font, const QWidget *widget) const {
    const int iconSize = pixelMetric(PM_SmallIconSize, nullptr, widget);

    QStyleOptionViewItem item;
    item.widget = widget;
    item.font = font;
    item.fontMetrics = QFontMetrics(font);
    item.features = QStyleOptionViewItem::HasDisplay | QStyleOptionViewItem::HasDecoration;
    item.decorationSize = QSize(iconSize, iconSize);
    item.text = QStringLiteral("Ag");
    return QProxyStyle::sizeFromContents(CT_ItemViewItem, &item, QSize(), widget).height() + itemViewVerticalPadding * 2;
}

QRect LauncherStyle::itemViewTextRect(const QStyleOptionViewItem &item, const QWidget *widget) const {
    const QRect textRect = subElementRect(SE_ItemViewItemText, &item, widget);

    if (!usesFusionTweaks()) {
        const int margin = pixelMetric(PM_FocusFrameHMargin, &item, widget) + 1;
        return textRect.adjusted(margin, 0, -margin, 0);
    }

    return QRect(QPoint(itemViewIconSlotRect(item, widget).right() + 1 + itemViewIconPadding * 2, textRect.top()), textRect.bottomRight());
}

QRect LauncherStyle::itemViewIconSlotRect(const QStyleOptionViewItem &item, const QWidget *widget) const {
    const QRect decorationRect = QProxyStyle::subElementRect(SE_ItemViewItemDecoration, &item, widget);
    const int minimumSize = pixelMetric(PM_SmallIconSize, &item, widget);

    QSize slotSize;
    if (hasCompactIconPadding(widget)) {
        const auto *view = itemViewOf(widget);
        slotSize = view != nullptr ? view->iconSize() : item.decorationSize;
    } else {
        const int longestSide = qMax(item.decorationSize.width(), item.decorationSize.height());
        slotSize = QSize(longestSide, longestSide);
    }

    slotSize = slotSize.expandedTo(QSize(minimumSize, minimumSize));
    return {QPoint(decorationRect.left(), item.rect.top() + (item.rect.height() - slotSize.height()) / 2), slotSize};
}

QRect LauncherStyle::itemViewIconRect(const QStyleOptionViewItem &item, const QWidget *widget) const {
    const QRect iconSlotRect = itemViewIconSlotRect(item, widget);
    const int iconPadding = hasCompactIconPadding(widget) ? 0 : itemViewIconPadding;
    const QRect iconRect = iconSlotRect.adjusted(iconPadding, iconPadding, -iconPadding, -iconPadding);
    return iconRect.isValid() ? iconRect : iconSlotRect;
}
