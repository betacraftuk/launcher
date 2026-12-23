#include "Path.hpp"

#include <QDir>

QString formatPath(const QString &path) {
#ifdef _WIN32
    constexpr auto sensitivity = Qt::CaseInsensitive;
#else
    constexpr auto sensitivity = Qt::CaseSensitive;
#endif
    const QString home = QDir::homePath();
    const QString normalized = QDir::fromNativeSeparators(path);
    if (normalized.compare(home, sensitivity) == 0) {
        return QStringLiteral("~");
    }

    if (!normalized.startsWith(home + '/', sensitivity)) {
        return path;
    }

    return QDir::toNativeSeparators(QStringLiteral("~") + normalized.mid(home.length()));
}
