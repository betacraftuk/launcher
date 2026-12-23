#pragma once
#include <QWidget>

class TabWidget : public QWidget {
    Q_OBJECT
public:
    explicit TabWidget(QWidget *parent = nullptr) : QWidget(parent) {}
    [[nodiscard]] bool activated() const;
public slots:
    virtual void setActivated();
    virtual void setDeactivated();
    virtual void onQuit() {}

protected:
    bool _activated = false;
};
