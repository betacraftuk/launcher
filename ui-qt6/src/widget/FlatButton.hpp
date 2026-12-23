#pragma once

#include <QColor>
#include <QEvent>
#include <QList>
#include <QPushButton>
#include <QString>
#include <QWidget>

class QBoxLayout;
class QGraphicsDropShadowEffect;

class FlatButton : public QPushButton {
    Q_OBJECT

public:
    static constexpr int ButtonSize = 28;
    static constexpr int IconSize = 16;

    explicit FlatButton(QWidget *parent = nullptr);
    explicit FlatButton(const QString &iconName, QWidget *parent = nullptr);
    FlatButton(const QString &iconName, const QColor &iconColor, QWidget *parent = nullptr);

    void setFlatIcon(const QString &iconName, const QColor &iconColor = {});
    void setHighlighted(bool highlighted);

protected:
    void changeEvent(QEvent *event) override;

private:
    void updateIcon();
    void updateStyle();
    void setStyleSheetIfChanged(const QString &styleSheet);

    bool _highlighted = false;
    bool _hasIcon = false;
    bool _hasCustomIconColor = false;
    QString _iconName;
    QColor _iconColor;
};

class FlatButtonGroup : public QWidget {
    Q_OBJECT

public:
    static constexpr int SeparatorInset = 4;
    static constexpr int BackgroundRadius = 4;

    explicit FlatButtonGroup(QWidget *parent = nullptr, Qt::Orientation orientation = Qt::Vertical);

    void addButton(QPushButton *button);
    QWidget *addSeparator();

protected:
    void changeEvent(QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    void updateFixedSize();
    void updateShadow();

    Qt::Orientation _orientation;
    QBoxLayout *_layout;
    QGraphicsDropShadowEffect *_shadow;
    QList<QWidget *> _separators;
};
