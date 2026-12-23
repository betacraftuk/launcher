#pragma once
#include <QHeaderView>

class CheckableHeaderView final : public QHeaderView {
    Q_OBJECT
public:
    explicit CheckableHeaderView(QWidget *parent = nullptr);

    bool isChecked() const;
signals:
    void toggled(bool checked);

protected:
    void paintSection(QPainter *painter, const QRect &rect, int logicalIndex) const override;
    void mousePressEvent(QMouseEvent *event) override;

private:
    bool _checked = true;
};
