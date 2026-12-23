#pragma once

#include <QIconEngine>
#include <QImage>

class PixelArtIconEngine final : public QIconEngine {
public:
    PixelArtIconEngine(const QImage &image, bool tinted, qreal wideScale = 1.0);

    void paint(QPainter *painter, const QRect &rect, QIcon::Mode mode, QIcon::State state) override;
    QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override;
    QPixmap scaledPixmap(const QSize &size, QIcon::Mode mode, QIcon::State state, qreal scale) override;
    QSize actualSize(const QSize &size, QIcon::Mode mode, QIcon::State state) override;
    [[nodiscard]] QIconEngine *clone() const override;

private:
    [[nodiscard]] static QImage toNativeGrid(const QImage &image);
    [[nodiscard]] static QImage downsample(const QImage &image, const QSize &box);

    QImage _image;
    bool _tinted;
    qreal _contentScale = 1.0;
};
