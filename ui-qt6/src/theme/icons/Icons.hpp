#pragma once
#include <QApplication>
#include <QFont>
#include <QIcon>
#include <QPalette>
#include <QPixmap>

class Icons {
public:
    static QIcon getIcon(const QString &name, const QColor &color = QApplication::palette().text().color(), qreal contentScale = 1.0);
    static QIcon getResourceIcon(const QString &path, const QColor &color = QApplication::palette().text().color(), qreal contentScale = 1.0);
    static QIcon getLoaderIcon(const std::string &uid, qreal wideScale = 1.0);
    static QIcon getUserHead(const std::string &uuid);
    static QIcon getBranchIcon(const QWidget *widget, const QSize &size, bool expanded);

private:
    static constexpr int _iconRenderSize = 64;
    static bool isMonochrome(const QImage &image);
    static QPixmap createIcon(const QString &path, const QColor &color, qreal contentScale);
    static QString iconCacheKey(const QString &path, const QColor &color, const QColor &highlightColor, qreal contentScale);
};
