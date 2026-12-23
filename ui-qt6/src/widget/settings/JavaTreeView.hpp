#pragma once

#include <QStandardItemModel>
#include <QTreeView>

class JavaTreeView final : public QTreeView {
    Q_OBJECT
public:
    explicit JavaTreeView(QWidget *parent = nullptr);
    void populate();
    void selectJava(const QString &path);
private slots:
    void menuTrigger(QAction *action) const;
    void onContextMenuRequested(const QPoint &point);

public:
    QStandardItemModel *_model;
};
