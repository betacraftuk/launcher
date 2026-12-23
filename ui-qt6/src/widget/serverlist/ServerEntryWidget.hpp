#pragma once

#include <QColor>
#include <QEnterEvent>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QWidget>

struct ServerEntry {
    QString address;
    QString name;
    QString description;
    QString gameVersion;
    QString iconBase64;
    QString pvn;
    QStringList players;
    int onlinePlayers = -1;
    int maxPlayers = -1;
    bool fromCache = false;
    bool isLocal = false;
    bool favorited = false;
    bool onlineMode = true;
    bool isModded = false;
    bool showOnlineModeIndicator = false;
};

class ServerEntryWidget final : public QWidget {
    Q_OBJECT
public:
    explicit ServerEntryWidget(const ServerEntry &entry, QWidget *parent = nullptr);

    void setFavorited(bool favorited);
    [[nodiscard]] QString address() const { return _entry.address; }
    [[nodiscard]] bool tooltipAt(const QPoint &globalPos, QString *text, QRect *targetRect) const;

signals:
    void signal_favoriteToggled(QString address, bool favorited);
    void signal_joinRequested(QString address, QString version, QString pvn);
    void signal_editRequested(QString address);
    void signal_removeRequested(QString address);
    void signal_setInstanceRequested(QString address, QString version, QString pvn);
    void signal_unsetInstanceRequested(QString address);

private:
    ServerEntry _entry;
    int _rowIndex = 0;
    QColor _bgColor;

    QLabel *_iconLabel;
    QLabel *_nameLabel;
    QLabel *_onlineModeIndicator;
    QPushButton *_starButton;
    QLabel *_addressLabel;
    QLabel *_descriptionLabel;
    QLabel *_gameVersionLabel;
    QLabel *_playerCountLabel;
    QPushButton *_joinButton;
    bool _joinRequestBlocked = false;

    void updateStarButton();
    void updateBackground(bool hovered);
    void requestJoin();
    void showDescContextMenu(const QPoint &pos);
    void showContextMenu(const QPoint &pos);
    static QPixmap roundedPixmap(const QPixmap &src, int radius);
    static QIcon makeStarIcon(bool filled);

protected:
    void paintEvent(QPaintEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;

public:
    void setRowIndex(int index);
};
