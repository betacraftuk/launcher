#include "CheckTreeView.hpp"

#include <QKeyEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QResizeEvent>
#include <QStyleOptionViewItem>

CheckTreeView::CheckTreeView(QWidget *parent) : QTreeView(parent) {
    setAcceptDrops(true);
    setDropIndicatorShown(false);
}

static QStringList localFiles(const QMimeData *mimeData) {
    QStringList paths;
    for (const auto &url : mimeData->urls()) {
        if (url.isLocalFile()) {
            paths << url.toLocalFile();
        }
    }
    return paths;
}

void CheckTreeView::dragEnterEvent(QDragEnterEvent *event) {
    if (localFiles(event->mimeData()).isEmpty()) {
        event->ignore();
        return;
    }
    event->acceptProposedAction();
}

void CheckTreeView::dragMoveEvent(QDragMoveEvent *event) {
    event->acceptProposedAction();
}

void CheckTreeView::dropEvent(QDropEvent *event) {
    const auto paths = localFiles(event->mimeData());
    if (paths.isEmpty()) {
        event->ignore();
        return;
    }
    event->acceptProposedAction();
    emit signal_filesDropped(paths, indexAt(event->position().toPoint()));
}

void CheckTreeView::fitFirstColumn() {
    const int available = qMax(0, viewport()->width() - sizeHintForColumn(1));
    const int width = qMin(sizeHintForColumn(0), available);
    if (width > columnWidth(0) || columnWidth(0) > available) {
        setColumnWidth(0, width);
    }
}

void CheckTreeView::resizeEvent(QResizeEvent *event) {
    QTreeView::resizeEvent(event);
    fitFirstColumn();
}

QRect CheckTreeView::indicatorRect(const QRect &slot) const {
    QStyleOptionViewItem option;
    option.initFrom(this);
    const auto size = style()->subElementRect(QStyle::SE_ItemViewItemCheckIndicator, &option, this).size();
    QRect rect(QPoint(), size.isEmpty() ? QSize(16, 16) : size);
    rect.moveCenter(slot.center());
    return rect;
}

QRect CheckTreeView::slotRect(const QModelIndex &index) const {
    const auto item = visualRect(index.siblingAtColumn(0));
    return {item.left() - indentation(), item.top(), indentation(), item.height()};
}

void CheckTreeView::drawBranches(QPainter *painter, const QRect &rect, const QModelIndex &index) const {
    QTreeView::drawBranches(painter, rect, index);

    const auto checked = index.siblingAtColumn(0).data(CheckRole);
    if (!checked.isValid()) {
        return;
    }

    QStyleOptionViewItem option;
    option.initFrom(this);
    option.features |= QStyleOptionViewItem::HasCheckIndicator;
    option.state |= checked.toBool() ? QStyle::State_On : QStyle::State_Off;
    option.rect = indicatorRect(QRect(rect.right() - indentation() + 1, rect.top(), indentation(), rect.height()));
    style()->drawPrimitive(QStyle::PE_IndicatorItemViewItemCheck, &option, painter, this);
}

void CheckTreeView::toggle(const QModelIndex &index) {
    const auto first = index.siblingAtColumn(0);
    const bool checked = !first.data(CheckRole).toBool();
    if (!selectionModel()->isRowSelected(first.row(), first.parent())) {
        model()->setData(first, checked, CheckRole);
        return;
    }

    for (const auto &row : selectionModel()->selectedRows()) {
        if (row.data(CheckRole).isValid()) {
            model()->setData(row, checked, CheckRole);
        }
    }
}

void CheckTreeView::mousePressEvent(QMouseEvent *event) {
    const auto index = indexAt(event->position().toPoint());
    if (index.isValid() && index.siblingAtColumn(0).data(CheckRole).isValid() && slotRect(index).contains(event->position().toPoint())) {
        if (selectionModel()->isRowSelected(index.row(), index.parent())) {
            selectionModel()->setCurrentIndex(index, QItemSelectionModel::NoUpdate);
        } else {
            setCurrentIndex(index);
        }
        toggle(index);
        event->accept();
        return;
    }
    QTreeView::mousePressEvent(event);
}

void CheckTreeView::keyPressEvent(QKeyEvent *event) {
    const auto index = currentIndex();
    if (event->key() == Qt::Key_Space && index.isValid() && index.siblingAtColumn(0).data(CheckRole).isValid()) {
        toggle(index);
        event->accept();
        return;
    }
    QTreeView::keyPressEvent(event);
}

void CheckTreeView::dataChanged(const QModelIndex &topLeft, const QModelIndex &bottomRight, const QList<int> &roles) {
    QTreeView::dataChanged(topLeft, bottomRight, roles);
    viewport()->update();
}
