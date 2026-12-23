#pragma once

#include <QTreeView>

class CheckTreeView final : public QTreeView {
    Q_OBJECT
public:
    static constexpr int CheckRole = Qt::UserRole + 10;

    explicit CheckTreeView(QWidget *parent = nullptr);
public slots:
    void fitFirstColumn();
signals:
    void signal_filesDropped(const QStringList &paths, const QModelIndex &index);

protected:
    void drawBranches(QPainter *painter, const QRect &rect, const QModelIndex &index) const override;
    void mousePressEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void dataChanged(const QModelIndex &topLeft, const QModelIndex &bottomRight, const QList<int> &roles) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    [[nodiscard]] QRect indicatorRect(const QRect &slot) const;
    [[nodiscard]] QRect slotRect(const QModelIndex &index) const;
    void toggle(const QModelIndex &index);
};
