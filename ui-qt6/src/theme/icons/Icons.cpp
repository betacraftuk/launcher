#include "Icons.hpp"

#include "PixelArtIconEngine.hpp"

#include <QFile>
#include <QHash>
#include <QPainter>
#include <QStyleOption>
#include <QWidget>
#include <QSvgRenderer>

QIcon Icons::getIcon(const QString &name, const QColor &color, const qreal contentScale) {
    return getResourceIcon(QString(":/icons/fa7/%1.svg").arg(name), color, contentScale);
}

QIcon Icons::getResourceIcon(const QString &path, const QColor &color, const qreal contentScale) {
    static QHash<QString, QIcon> iconCache;

    const QColor highlightColor = QApplication::palette().highlightedText().color();
    const QString cacheKey = iconCacheKey(path, color, highlightColor, contentScale);
    const auto cached = iconCache.constFind(cacheKey);
    if (cached != iconCache.constEnd()) {
        return cached.value();
    }

    QIcon icon;
    icon.addPixmap(createIcon(path, color, contentScale), QIcon::Normal);
    icon.addPixmap(createIcon(path, highlightColor, contentScale), QIcon::Selected);

    iconCache.insert(cacheKey, icon);
    return icon;
}

QIcon Icons::getLoaderIcon(const std::string &uid, const qreal wideScale) {
    auto name = QString::fromStdString(uid);
    if (name == "legacyfabric" || name == "babric") {
        name = "fabric";
    }

    const auto pngPath = QString(":/icons/loaders/%1.png").arg(name);
    if (QFile::exists(pngPath)) {
        if (name == "ornithe") {
            return QIcon(pngPath);
        }
        const QImage image(pngPath);
        return QIcon(new PixelArtIconEngine(image, isMonochrome(image), wideScale));
    }

    const auto svgPath = QString(":/icons/loaders/%1.svg").arg(name);
    QFile svgFile(svgPath);
    if (svgFile.open(QIODevice::ReadOnly)) {
        if (svgFile.readAll().contains("currentColor")) {
            return getResourceIcon(svgPath);
        }
        return QIcon(svgPath);
    }
    return {};
}

bool Icons::isMonochrome(const QImage &image) {
    const auto argb = image.convertToFormat(QImage::Format_ARGB32);
    QRgb color = 0;
    bool found = false;
    for (int y = 0; y < argb.height(); y++) {
        const auto *line = reinterpret_cast<const QRgb *>(argb.constScanLine(y));
        for (int x = 0; x < argb.width(); x++) {
            if (qAlpha(line[x]) == 0) {
                continue;
            }
            const auto rgb = line[x] & RGB_MASK;
            if (found && rgb != color) {
                return false;
            }
            color = rgb;
            found = true;
        }
    }
    return found;
}

QIcon Icons::getUserHead(const std::string &uuid) {
    const QRect baseHeadRect(8, 8, 8, 8);
    const QRect overlayHeadRect(40, 8, 8, 8);
    const QPixmap fullSkin(QString::fromStdString("cache/skins/" + uuid + ".png"));
    if (!fullSkin.isNull()) {
        const QPixmap base = fullSkin.copy(baseHeadRect);
        const QPixmap overlay = fullSkin.copy(overlayHeadRect);
        QPixmap headResult(base.width(), base.height());
        headResult.fill(Qt::transparent);
        {
            QPainter painter(&headResult);
            painter.drawPixmap(0, 0, base);
            painter.drawPixmap(0, 0, overlay);
        }

        return { headResult.scaled(24, 24) };
    }

    return {};
}

QIcon Icons::getBranchIcon(const QWidget *widget, const QSize &size, const bool expanded) {
    const qreal dpr = widget->devicePixelRatioF();

    const auto render = [&](const QStyle::State extra) {
        QPixmap pixmap(size * dpr);
        pixmap.setDevicePixelRatio(dpr);
        pixmap.fill(Qt::transparent);

        QStyleOption option;
        option.initFrom(widget);
        option.rect = QRect(QPoint(0, 0), size);
        option.state = QStyle::State_Children | QStyle::State_Enabled | extra;
        if (expanded) {
            option.state |= QStyle::State_Open;
        }

        QPainter painter(&pixmap);
        QApplication::style()->drawPrimitive(QStyle::PE_IndicatorBranch, &option, &painter, widget);
        return pixmap;
    };

    QIcon icon;
    icon.addPixmap(render(QStyle::State_None), QIcon::Normal);
    icon.addPixmap(render(QStyle::State_Selected | QStyle::State_Active), QIcon::Selected);
    return icon;
}

QPixmap Icons::createIcon(const QString &path, const QColor &color, const qreal contentScale) {
    QFile iconFile(path);
    if (!iconFile.open(QIODevice::ReadOnly)) {
        qWarning() << "Failed to open icon resource at" << path;
        return {};
    }

    const QByteArray svgData = iconFile.readAll();
    QSvgRenderer renderer(svgData);
    if (!renderer.isValid()) {
        qWarning() << "Invalid SVG icon at" << path;
        return {};
    }

    const auto devicePixelRatio = qApp->devicePixelRatio();
    QPixmap pixmap(_iconRenderSize * devicePixelRatio, _iconRenderSize * devicePixelRatio);
    pixmap.setDevicePixelRatio(devicePixelRatio);
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QRectF viewBox = renderer.viewBoxF();
    const QSizeF renderSize = viewBox.isValid()
        ? viewBox.size().scaled(QSizeF(_iconRenderSize, _iconRenderSize) * contentScale, Qt::KeepAspectRatio)
        : QSizeF(_iconRenderSize, _iconRenderSize) * contentScale;
    QRectF renderRect(QPointF(0, 0), renderSize);
    renderRect.moveCenter(QRectF(QPointF(0, 0), QSizeF(_iconRenderSize, _iconRenderSize)).center());

    renderer.render(&painter, renderRect);

    painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
    painter.fillRect(QRectF(QPointF(0, 0), QSizeF(_iconRenderSize, _iconRenderSize)), color);
    painter.end();

    return pixmap;
}

QString Icons::iconCacheKey(const QString &path, const QColor &color, const QColor &highlightColor, const qreal contentScale) {
    return QString("%1|%2|%3|%4|%5")
        .arg(path,
            QString::number(color.rgba(), 16),
            QString::number(highlightColor.rgba(), 16),
            QString::number(qApp->devicePixelRatio()),
            QString::number(contentScale));
}
