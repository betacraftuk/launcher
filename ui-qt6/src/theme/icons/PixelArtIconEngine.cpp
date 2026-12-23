#include "PixelArtIconEngine.hpp"

#include <QApplication>
#include <QPainter>
#include <QStyle>
#include <QStyleOption>

#include <algorithm>
#include <cmath>
#include <numeric>

PixelArtIconEngine::PixelArtIconEngine(const QImage &image, const bool tinted, const qreal wideScale) :
    _image(toNativeGrid(image)), _tinted(tinted), _contentScale(_image.width() > _image.height() ? wideScale : 1.0) {}

void PixelArtIconEngine::paint(QPainter *painter, const QRect &rect, const QIcon::Mode mode, const QIcon::State state) {
    const auto scale = painter->device() != nullptr ? painter->device()->devicePixelRatioF() : qApp->devicePixelRatio();
    painter->drawPixmap(rect.topLeft(), scaledPixmap(rect.size(), mode, state, scale));
}

QPixmap PixelArtIconEngine::pixmap(const QSize &size, const QIcon::Mode mode, const QIcon::State state) {
    return scaledPixmap(size, mode, state, 1.0);
}

QPixmap PixelArtIconEngine::scaledPixmap(const QSize &size, const QIcon::Mode mode, const QIcon::State, const qreal scale) {
    const QSize target(std::lround(size.width() * scale), std::lround(size.height() * scale));
    QPixmap result(target);
    result.fill(Qt::transparent);
    if (_image.isNull() || target.isEmpty()) {
        return result;
    }

    const QSize box = target * _contentScale;
    const int factor = std::min(box.width() / _image.width(), box.height() / _image.height());
    QImage scaled;
    if (factor >= 1) {
        scaled = _image.scaled(_image.size() * factor, Qt::IgnoreAspectRatio, Qt::FastTransformation);
    } else {
        scaled = downsample(_image, box);
    }
    {
        QPainter painter(&result);
        painter.drawImage((target.width() - scaled.width()) / 2, (target.height() - scaled.height()) / 2, scaled);
        if (_tinted) {
            const auto &palette = QApplication::palette();
            painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
            painter.fillRect(result.rect(), mode == QIcon::Selected ? palette.highlightedText().color() : palette.text().color());
        }
    }

    if (mode == QIcon::Disabled) {
        QStyleOption option;
        option.palette = QApplication::palette();
        result = QApplication::style()->generatedIconPixmap(QIcon::Disabled, result, &option);
    }

    result.setDevicePixelRatio(scale);
    return result;
}

QSize PixelArtIconEngine::actualSize(const QSize &size, QIcon::Mode, QIcon::State) {
    return size;
}

QIconEngine *PixelArtIconEngine::clone() const {
    return new PixelArtIconEngine(*this);
}

QImage PixelArtIconEngine::toNativeGrid(const QImage &image) {
    const auto argb = image.convertToFormat(QImage::Format_ARGB32);
    int left = argb.width(), right = -1, top = argb.height(), bottom = -1;
    for (int y = 0; y < argb.height(); y++) {
        const auto *line = reinterpret_cast<const QRgb *>(argb.constScanLine(y));
        for (int x = 0; x < argb.width(); x++) {
            if (qAlpha(line[x]) != 0) {
                left = std::min(left, x);
                right = std::max(right, x);
                top = std::min(top, y);
                bottom = std::max(bottom, y);
            }
        }
    }
    if (right < left) {
        return argb;
    }

    const auto content = argb.copy(left, top, right - left + 1, bottom - top + 1);
    int block = std::gcd(content.width(), content.height());
    for (int y = 0; y < content.height() && block > 1; y++) {
        const auto *line = reinterpret_cast<const QRgb *>(content.constScanLine(y));
        int run = 1;
        for (int x = 1; x <= content.width(); x++) {
            if (x < content.width() && line[x] == line[x - 1]) {
                run++;
            } else {
                block = std::gcd(block, run);
                run = 1;
            }
        }
    }
    for (int x = 0; x < content.width() && block > 1; x++) {
        int run = 1;
        for (int y = 1; y <= content.height(); y++) {
            if (y < content.height() && content.pixel(x, y) == content.pixel(x, y - 1)) {
                run++;
            } else {
                block = std::gcd(block, run);
                run = 1;
            }
        }
    }

    if (block <= 1) {
        return content;
    }
    return content.scaled(content.size() / block, Qt::IgnoreAspectRatio, Qt::FastTransformation);
}

QImage PixelArtIconEngine::downsample(const QImage &image, const QSize &box) {
    int divisor = 2;
    while ((image.width() + divisor - 1) / divisor > box.width() || (image.height() + divisor - 1) / divisor > box.height()) {
        divisor++;
    }

    const auto source = image.convertToFormat(QImage::Format_ARGB32);
    QImage result((source.width() + divisor - 1) / divisor, (source.height() + divisor - 1) / divisor, QImage::Format_ARGB32);
    for (int y = 0; y < result.height(); y++) {
        const auto *sourceLine = reinterpret_cast<const QRgb *>(source.constScanLine(y * divisor));
        auto *line = reinterpret_cast<QRgb *>(result.scanLine(y));
        for (int x = 0; x < result.width(); x++) {
            line[x] = sourceLine[x * divisor];
        }
    }
    return result;
}
