#pragma once
#include <QAbstractItemView>
#include <QStyledItemDelegate>

class DefaultStarDelegate final : public QStyledItemDelegate {
    Q_OBJECT
public:
    static constexpr int CanBeDefaultRole = Qt::UserRole + 1;

    explicit DefaultStarDelegate(QAbstractItemView *view);

    static QIcon defaultIcon();
    static QIcon headerIcon();

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    bool editorEvent(QEvent *event, QAbstractItemModel *model, const QStyleOptionViewItem &option, const QModelIndex &index) override;
signals:
    void defaultRequested(const QModelIndex &index);

protected:
    void initStyleOption(QStyleOptionViewItem *option, const QModelIndex &index) const override;

private:
    static bool canBeDefault(const QModelIndex &index);
};
