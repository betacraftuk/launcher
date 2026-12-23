#include "CheckableHeaderView.hpp"

#include <QMouseEvent>
#include <QPainter>

CheckableHeaderView::CheckableHeaderView(QWidget *parent) : QHeaderView(Qt::Horizontal, parent) {
    setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
}

bool CheckableHeaderView::isChecked() const {
    return _checked;
}

void CheckableHeaderView::paintSection(QPainter *painter, const QRect &rect, int logicalIndex) const {
    if (logicalIndex != 0) {
        QHeaderView::paintSection(painter, rect, logicalIndex);
        return;
    }

    QStyleOptionHeader header;
    initStyleOption(&header);
    header.rect = rect;
    header.section = logicalIndex;
    style()->drawControl(QStyle::CE_Header, &header, painter, this);

    QStyleOptionViewItem item;
    item.initFrom(this);
    item.widget = parentWidget();
    item.rect = rect;
    item.font = font();
    item.features = QStyleOptionViewItem::HasCheckIndicator | QStyleOptionViewItem::HasDisplay;
    item.text = model()->headerData(logicalIndex, orientation()).toString();

    QStyleOptionButton check;
    check.initFrom(this);
    check.state |= _checked ? QStyle::State_On : QStyle::State_Off;
    check.rect = style()->subElementRect(QStyle::SE_ItemViewItemCheckIndicator, &item, parentWidget());
    style()->drawPrimitive(QStyle::PE_IndicatorCheckBox, &check, painter, this);

    const int margin = style()->pixelMetric(QStyle::PM_FocusFrameHMargin, nullptr, parentWidget()) + 1;
    const QRect textRect = style()->subElementRect(QStyle::SE_ItemViewItemText, &item, parentWidget()).adjusted(margin, 0, -margin, 0);
    style()->drawItemText(painter,
        textRect,
        Qt::AlignLeft | Qt::AlignVCenter,
        palette(),
        isEnabled(),
        item.text,
        QPalette::ButtonText);
}

void CheckableHeaderView::mousePressEvent(QMouseEvent *event) {
    if (logicalIndexAt(event->pos()) != 0) {
        QHeaderView::mousePressEvent(event);
        return;
    }

    _checked = !_checked;
    viewport()->update();
    emit toggled(_checked);
}
