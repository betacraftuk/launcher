#include "DefaultStarDelegate.hpp"

#include <QMouseEvent>

#include "../../theme/icons/Icons.hpp"

DefaultStarDelegate::DefaultStarDelegate(QAbstractItemView *view) : QStyledItemDelegate(view) {
    view->setMouseTracking(true);
    view->viewport()->setAttribute(Qt::WA_Hover);
}

QIcon DefaultStarDelegate::defaultIcon() {
    return Icons::getIcon("star", QColor(255, 205, 0, 255));
}

QIcon DefaultStarDelegate::headerIcon() {
    return Icons::getIcon("star-regular");
}

bool DefaultStarDelegate::canBeDefault(const QModelIndex &index) {
    return index.data(CanBeDefaultRole).toBool() && qvariant_cast<QIcon>(index.data(Qt::DecorationRole)).isNull();
}

void DefaultStarDelegate::initStyleOption(QStyleOptionViewItem *option, const QModelIndex &index) const {
    QStyledItemDelegate::initStyleOption(option, index);

    if (!(option->state & QStyle::State_MouseOver) || !canBeDefault(index)) {
        return;
    }

    option->features |= QStyleOptionViewItem::HasDecoration;
    option->icon = Icons::getIcon("star-regular");
}

QSize DefaultStarDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const {
    auto hovered = option;
    hovered.state |= QStyle::State_MouseOver;

    return QStyledItemDelegate::sizeHint(hovered, index);
}

bool DefaultStarDelegate::editorEvent(QEvent *event, QAbstractItemModel *model, const QStyleOptionViewItem &option, const QModelIndex &index) {
    const auto isMouseEvent = event->type() == QEvent::MouseButtonPress
        || event->type() == QEvent::MouseButtonRelease
        || event->type() == QEvent::MouseButtonDblClick;
    if (!isMouseEvent || !canBeDefault(index)) {
        return QStyledItemDelegate::editorEvent(event, model, option, index);
    }

    const auto mouseEvent = static_cast<QMouseEvent *>(event);
    if (mouseEvent->button() != Qt::LeftButton || !option.rect.contains(mouseEvent->position().toPoint())) {
        return QStyledItemDelegate::editorEvent(event, model, option, index);
    }

    if (event->type() == QEvent::MouseButtonRelease) {
        emit defaultRequested(index);
    }

    return true;
}
