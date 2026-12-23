#include "SortableHeaderView.hpp"

#include <QMouseEvent>

SortableHeaderView::SortableHeaderView(QWidget *parent) : QHeaderView(Qt::Horizontal, parent) {
    connect(this, SIGNAL(sectionCountChanged(int, int)), this, SLOT(applyResizeModes()));
}

void SortableHeaderView::setSectionSortable(int logicalIndex, bool sortable) {
    if (sortable) {
        _unsortableSections.remove(logicalIndex);
    } else {
        _unsortableSections.insert(logicalIndex);
    }

    applyResizeModes();
}

bool SortableHeaderView::isSectionSortable(int logicalIndex) const {
    return !_unsortableSections.contains(logicalIndex);
}

void SortableHeaderView::applyResizeModes() {
    for (const auto section : _unsortableSections) {
        if (section < count()) {
            setSectionResizeMode(section, Fixed);
        }
    }
}

QSize SortableHeaderView::sectionSizeFromContents(int logicalIndex) const {
    if (isSectionSortable(logicalIndex)) {
        return QHeaderView::sectionSizeFromContents(logicalIndex);
    }

    QStyleOptionHeader option;
    initStyleOptionForIndex(&option, logicalIndex);
    option.sortIndicator = QStyleOptionHeader::None;

    return style()->sizeFromContents(QStyle::CT_HeaderSection, &option, QSize(), this);
}

bool SortableHeaderView::isUnsortableAt(const QPoint &pos) const {
    const auto section = logicalIndexAt(pos);
    return section != -1 && !isSectionSortable(section);
}

void SortableHeaderView::mousePressEvent(QMouseEvent *event) {
    if (isUnsortableAt(event->position().toPoint())) {
        event->accept();
        return;
    }

    QHeaderView::mousePressEvent(event);
}

void SortableHeaderView::mouseReleaseEvent(QMouseEvent *event) {
    if (isUnsortableAt(event->position().toPoint())) {
        event->accept();
        return;
    }

    QHeaderView::mouseReleaseEvent(event);
}

void SortableHeaderView::mouseDoubleClickEvent(QMouseEvent *event) {
    if (isUnsortableAt(event->position().toPoint())) {
        event->accept();
        return;
    }

    QHeaderView::mouseDoubleClickEvent(event);
}
