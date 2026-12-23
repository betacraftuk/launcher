#pragma once
#include <QColor>
#include <QWidget>

class QGraphicsDropShadowEffect;

class PopupWidget : public QWidget {
    Q_OBJECT

public:
    static constexpr int Margin = 4;
    static constexpr int Gap = 4;

    explicit PopupWidget(const QColor &accentColor, QWidget *parent = nullptr);

    [[nodiscard]] int preferredHeight(int width) const;

signals:
    void visibilityChanged();

protected:
    virtual void updateAppearance();

    void paintEvent(QPaintEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void changeEvent(QEvent *event) override;

private:
    static QColor blendColor(const QColor &base, const QColor &tint, qreal ratio);

    QColor _accentColor;
    QGraphicsDropShadowEffect *_shadow;
};
