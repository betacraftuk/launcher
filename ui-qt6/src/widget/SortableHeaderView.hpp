#pragma once
#include <QHeaderView>
#include <QSet>

class SortableHeaderView final : public QHeaderView {
    Q_OBJECT
public:
    explicit SortableHeaderView(QWidget *parent = nullptr);

    void setSectionSortable(int logicalIndex, bool sortable);
    bool isSectionSortable(int logicalIndex) const;

protected:
    QSize sectionSizeFromContents(int logicalIndex) const override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;

private slots:
    void applyResizeModes();

private:
    bool isUnsortableAt(const QPoint &pos) const;

    QSet<int> _unsortableSections;
};
