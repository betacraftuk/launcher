#include "ServerEntryWidget.hpp"

#include <QBuffer>
#include <QClipboard>
#include <QDesktopServices>
#include <QFile>
#include <QFont>
#include <QImageReader>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QRegularExpression>
#include <QSizePolicy>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

#include "../../i18n/i18n.hpp"
#include "../../theme/icons/Icons.hpp"
#include "../MessageDialog.hpp"
#include "instance/InstanceList.hpp"
#include "server/ServerListLocal.hpp"

static constexpr int ICON_SIZE = 64;
static constexpr int ICON_RADIUS = 6;

// QLabel subclass that caches heightForWidth() and sizeHint() results for performance
class DescriptionLabel final : public QLabel {
    mutable QHash<int, int> _hfwCache;
    mutable QSize _cachedSizeHint;

public:
    using QLabel::QLabel;
    int heightForWidth(int w) const override {
        auto it = _hfwCache.find(w);
        if (it == _hfwCache.end()) {
            it = _hfwCache.insert(w, QLabel::heightForWidth(w));
        }
        return it.value();
    }
    QSize sizeHint() const override {
        if (!_cachedSizeHint.isValid()) {
            _cachedSizeHint = QLabel::sizeHint();
        }
        return _cachedSizeHint;
    }
};

static QString linkifyText(const QString &text) {
    QString html = text.toHtmlEscaped();
    html.replace('\n', "<br>");

    // Matches full URLs (https?://) OR bare domains (e.g. "play.example.gg/path")
    static const QRegularExpression urlRe(
        R"((https?://[^\s<>"]+|(?<![/@.a-zA-Z0-9])(?:[a-zA-Z0-9](?:[a-zA-Z0-9\-]{0,61}[a-zA-Z0-9])?\.)+[a-zA-Z]{2,10}(?:/[^\s<>"]*)?))",
        QRegularExpression::CaseInsensitiveOption);

    QString result;
    int lastEnd = 0;
    auto it = urlRe.globalMatch(html);
    while (it.hasNext()) {
        const auto match = it.next();
        result += html.mid(lastEnd, match.capturedStart() - lastEnd);
        const QString matched = match.captured(0);
        const QString href = matched.startsWith("http", Qt::CaseInsensitive) ? matched : "http://" + matched;
        result += QString(R"(<a href="%1">%2</a>)").arg(href, matched);
        lastEnd = match.capturedEnd();
    }
    result += html.mid(lastEnd);
    return result;
}

QPixmap ServerEntryWidget::roundedPixmap(const QPixmap &src, int radius) {
    QPixmap result(src.size());
    result.fill(Qt::transparent);
    QPainter p(&result);
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath path;
    path.addRoundedRect(QRectF(src.rect()), radius, radius);
    p.setClipPath(path);
    p.drawPixmap(0, 0, src);
    return result;
}

QIcon ServerEntryWidget::makeStarIcon(bool filled) {
    const QColor color = filled ? QColor(255, 205, 0) : QApplication::palette().text().color();
    return Icons::getIcon("star", color);
}

static QPixmap loadServerIcon(const QString &iconBase64) {
    QByteArray imgData;
    if (!iconBase64.isEmpty()) {
        imgData = QByteArray::fromBase64(iconBase64.toUtf8());
    } else {
        QFile defaultIcon(":/assets/unknown_pack.png");
        if (defaultIcon.open(QFile::ReadOnly)) {
            imgData = defaultIcon.readAll();
        }
    }

    if (imgData.isEmpty()) {
        return {};
    }

    QBuffer buffer(&imgData);
    if (!buffer.open(QIODevice::ReadOnly)) {
        return {};
    }

    QImageReader reader(&buffer);
    reader.setAutoTransform(true);

    const QSize sourceSize = reader.size();
    if (sourceSize.isValid()) {
        const QSize scaledSize = sourceSize.scaled(ICON_SIZE, ICON_SIZE, Qt::KeepAspectRatio);
        if (scaledSize.isValid() && scaledSize != sourceSize) {
            reader.setScaledSize(scaledSize);
        }
    }

    const QImage image = reader.read();
    if (image.isNull()) {
        return {};
    }

    QPixmap pixmap = QPixmap::fromImage(image);
    if (pixmap.width() > ICON_SIZE || pixmap.height() > ICON_SIZE) {
        pixmap = pixmap.scaled(ICON_SIZE, ICON_SIZE, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    return pixmap;
}

ServerEntryWidget::ServerEntryWidget(const ServerEntry &entry, QWidget *parent) : QWidget(parent), _entry(entry) {
    setMinimumHeight(ICON_SIZE + 16);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Minimum);
    setContextMenuPolicy(Qt::CustomContextMenu);

    _iconLabel = new QLabel(this);
    _iconLabel->setFixedSize(ICON_SIZE, ICON_SIZE);
    _iconLabel->setAlignment(Qt::AlignCenter);

    QPixmap pm = loadServerIcon(_entry.iconBase64);
    if (!pm.isNull()) {
        _iconLabel->setPixmap(roundedPixmap(pm, ICON_RADIUS));
    }
    if (_iconLabel->pixmap().isNull()) {
        QPixmap placeholder(ICON_SIZE, ICON_SIZE);
        placeholder.fill(QColor(80, 80, 80));
        _iconLabel->setPixmap(roundedPixmap(placeholder, ICON_RADIUS));
    }
    _entry.iconBase64.clear();
    _entry.iconBase64.squeeze();

    _nameLabel = new QLabel(entry.name, this);
    QFont nameFont = _nameLabel->font();
    nameFont.setBold(true);
    nameFont.setPointSize(nameFont.pointSize() + 2);
    _nameLabel->setFont(nameFont);
    _nameLabel->setAlignment(Qt::AlignVCenter | Qt::AlignLeft);
    _nameLabel->setContentsMargins(0, 0, 2, 0);

    _onlineModeIndicator = new QLabel(this);
    _onlineModeIndicator->setFixedSize(10, 10);
    const QString indicatorColor = entry.onlineMode ? "#4CAF50" : "#9E9E9E";
    _onlineModeIndicator->setStyleSheet(QString("background: %1; border-radius: 5px;").arg(indicatorColor));
    if (!entry.showOnlineModeIndicator) {
        _onlineModeIndicator->hide();
    }

    _starButton = new QPushButton(this);
    _starButton->setFlat(true);
    _starButton->setFixedSize(16, 16);
    _starButton->setIconSize(QSize(12, 12));
    _starButton->setStyleSheet(
        "QPushButton { border: none; background: none; } QPushButton:hover { background: rgba(255,255,255,20); border-radius: 4px; }");
    updateStarButton();

    _addressLabel = new QLabel(entry.address, this);
    QFont addrFont = _addressLabel->font();
    addrFont.setItalic(true);
    _addressLabel->setFont(addrFont);
    _addressLabel->setAlignment(Qt::AlignVCenter | Qt::AlignLeft);
    _addressLabel->setStyleSheet("color: rgba(180,180,180,200);");

    _descriptionLabel = new DescriptionLabel(this);
    _descriptionLabel->setTextFormat(Qt::RichText);
    _descriptionLabel->setText(linkifyText(entry.description));
    _descriptionLabel->setOpenExternalLinks(false);
    _descriptionLabel->setContextMenuPolicy(Qt::ContextMenuPolicy::CustomContextMenu);
    _descriptionLabel->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::LinksAccessibleByMouse);
    _descriptionLabel->setWordWrap(true);
    _descriptionLabel->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    _descriptionLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    if (entry.description.isEmpty()) {
        _descriptionLabel->hide();
    }
    connect(_descriptionLabel, &QLabel::linkActivated, this, [this](const QString &url) {
        MessageDialog dialog(
            this,
            MessageDialog::QUESTION,
            i18n::translate("server_list.entry.open_link.title"),
            i18n::translate("server_list.entry.open_link.text").arg(url),
            QDialogButtonBox::Yes | QDialogButtonBox::No,
            QDialogButtonBox::No
        );
        dialog.exec();
        if (dialog.getClickedButton() == QDialogButtonBox::Yes) {
            QDesktopServices::openUrl(QUrl(url));
        }
    });

    if (entry.isModded) {
        _gameVersionLabel = new QLabel(i18n::translate("server_list.entry.modded_version").arg(entry.gameVersion), this);
    } else {
        _gameVersionLabel = new QLabel(entry.gameVersion, this);
    }
    _gameVersionLabel->setAlignment(Qt::AlignTop | Qt::AlignRight);
    QFont vf = _gameVersionLabel->font();
    vf.setPointSize(vf.pointSize() - 1);
    _gameVersionLabel->setFont(vf);
    _gameVersionLabel->setStyleSheet("color: rgba(160,160,160,200);");

    QString countText;
    if (entry.onlinePlayers >= 0 && entry.maxPlayers >= 0) {
        countText = QString("%1 / %2").arg(entry.onlinePlayers).arg(entry.maxPlayers);
        if (entry.fromCache) {
            countText += "?";
        }
    } else {
        countText = "? / ?";
    }
    _playerCountLabel = new QLabel(countText, this);
    _playerCountLabel->setAlignment(Qt::AlignTop | Qt::AlignRight);
    if (entry.players.isEmpty() && entry.onlinePlayers > 0) {
        _playerCountLabel->setToolTip(i18n::translate("server_list.entry.no_player_data"));
    } else {
        _playerCountLabel->setToolTip(entry.players.join('\n'));
    }
    if (entry.fromCache) {
        QFont cacheFont = _playerCountLabel->font();
        cacheFont.setItalic(true);
        _playerCountLabel->setFont(cacheFont);
    }

    _joinButton = new QPushButton(Icons::getIcon("arrow-right-to-bracket"), i18n::translate("server_list.entry.join"), this);
    if (entry.isModded) {
        _joinButton->setDisabled(true);
        _joinButton->setToolTip(i18n::translate("server_list.entry.join_modded_unsupported"));
    }

    auto *topRow = new QHBoxLayout();
    topRow->setSpacing(4);
    topRow->setContentsMargins(0, 0, 0, 0);
    topRow->addWidget(_nameLabel);
    topRow->addWidget(_onlineModeIndicator, 0, Qt::AlignVCenter);
    topRow->addWidget(_starButton);
    topRow->addWidget(_addressLabel);
    topRow->addStretch(1);

    auto *infoLayout = new QVBoxLayout();
    infoLayout->setSpacing(2);
    infoLayout->setContentsMargins(0, 0, 0, 0);
    infoLayout->addLayout(topRow);
    infoLayout->addWidget(_descriptionLabel);
    infoLayout->addStretch(1);

    auto *infoWidget = new QWidget(this);
    infoWidget->setLayout(infoLayout);
    infoWidget->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);

    auto *rightLayout = new QVBoxLayout();
    rightLayout->setSpacing(2);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->addWidget(_gameVersionLabel, 0, Qt::AlignRight | Qt::AlignTop);
    rightLayout->addWidget(_playerCountLabel, 0, Qt::AlignRight | Qt::AlignTop);
    rightLayout->addStretch(1);
    rightLayout->addWidget(_joinButton, 0, Qt::AlignRight | Qt::AlignBottom);

    auto *rightWidget = new QWidget(this);
    rightWidget->setLayout(rightLayout);

    auto *mainLayout = new QHBoxLayout(this);
    mainLayout->setSpacing(8);
    mainLayout->setContentsMargins(8, 8, 8, 8);
    mainLayout->addWidget(_iconLabel, 0, Qt::AlignVCenter);
    mainLayout->addWidget(infoWidget, 1);
    mainLayout->addWidget(rightWidget, 0, Qt::AlignVCenter);
    setLayout(mainLayout);

    connect(_starButton, &QPushButton::clicked, [this]() {
        _entry.favorited = !_entry.favorited;
        updateStarButton();
        emit signal_favoriteToggled(_entry.address, _entry.favorited);
    });

    connect(_joinButton, &QPushButton::clicked, this, &ServerEntryWidget::requestJoin);

    connect(this, &QWidget::customContextMenuRequested, this, &ServerEntryWidget::showContextMenu);
    connect(_descriptionLabel, &DescriptionLabel::customContextMenuRequested, this, &ServerEntryWidget::showDescContextMenu);
}

void ServerEntryWidget::setFavorited(bool favorited) {
    _entry.favorited = favorited;
    updateStarButton();
}

void ServerEntryWidget::updateStarButton() {
    _starButton->setIcon(makeStarIcon(_entry.favorited));
}

void ServerEntryWidget::requestJoin() {
    if (_joinRequestBlocked) {
        return;
    }

    _joinRequestBlocked = true;
    _joinButton->setEnabled(false);
    emit signal_joinRequested(_entry.address, _entry.gameVersion, _entry.pvn);

    QTimer::singleShot(1500, this, [this]() {
        _joinRequestBlocked = false;
        _joinButton->setEnabled(true);
    });
}

void ServerEntryWidget::setRowIndex(int index) {
    _rowIndex = index;
    updateBackground(false);
}

void ServerEntryWidget::updateBackground(bool hovered) {
    const QPalette &pal = QApplication::palette();
    if (hovered) {
        _bgColor = pal.color(QPalette::Highlight);
        _bgColor.setAlpha(80);
    } else if (_rowIndex % 2 == 0) {
        _bgColor = pal.color(QPalette::Base);
    } else {
        _bgColor = pal.color(QPalette::AlternateBase);
        _bgColor.setAlpha(25);
    }
    update();
}

void ServerEntryWidget::paintEvent(QPaintEvent *event) {
    QPainter painter(this);
    painter.fillRect(rect(), _bgColor);
    QWidget::paintEvent(event);
}

void ServerEntryWidget::enterEvent(QEnterEvent *event) {
    QWidget::enterEvent(event);
    updateBackground(true);
}

void ServerEntryWidget::leaveEvent(QEvent *event) {
    QWidget::leaveEvent(event);
    updateBackground(false);
}

bool ServerEntryWidget::tooltipAt(const QPoint &globalPos, QString *text, QRect *targetRect) const {
    const QRect starRect = _starButton->rect().translated(_starButton->mapToGlobal(QPoint(0, 0)));
    if (starRect.contains(globalPos)) {
        if (text != nullptr) {
            *text = _entry.favorited ? i18n::translate("server_list.entry.star_remove") : i18n::translate("server_list.entry.star_add");
        }
        if (targetRect != nullptr) {
            *targetRect = starRect;
        }
        return true;
    }

    if (_onlineModeIndicator->isVisible()) {
        const QRect indicatorRect = _onlineModeIndicator->rect().translated(_onlineModeIndicator->mapToGlobal(QPoint(0, 0)));
        if (indicatorRect.contains(globalPos)) {
            if (text != nullptr) {
                *text = _entry.onlineMode ? i18n::translate("server_list.entry.online_mode")
                                          : i18n::translate("server_list.entry.offline_mode");
            }
            if (targetRect != nullptr) {
                *targetRect = indicatorRect;
            }
            return true;
        }
    }

    return false;
}

// Helper method to display the context menu in the correct position when triggered from description label
void ServerEntryWidget::showDescContextMenu(const QPoint &pos) {
    showContextMenu(_descriptionLabel->mapTo(this, pos));
}

void ServerEntryWidget::showContextMenu(const QPoint &pos) {
    QMenu menu(this);

    auto titleAction = menu.addAction(Icons::getIcon("people-group"), _entry.name);
    titleAction->setEnabled(false);

    menu.addSeparator();

    auto *joinAction = menu.addAction(Icons::getIcon("arrow-right-to-bracket"), i18n::translate("server_list.entry.join"));
    connect(joinAction, &QAction::triggered, this, &ServerEntryWidget::requestJoin);

    const std::string assignedPath = core::ServerListLocal::getInstanceForServer(_entry.address.toStdString());
    if (assignedPath.empty()) {
        auto *setInstAction = menu.addAction(Icons::getIcon("link"), i18n::translate("server_list.entry.link_instance"));
        connect(setInstAction, &QAction::triggered, [this]() {
            emit signal_setInstanceRequested(_entry.address, _entry.gameVersion, _entry.pvn);
        });
    } else {
        QString instanceName = QString::fromStdString(assignedPath);
        if (const auto inst = core::InstanceList::get(assignedPath)) {
            instanceName = QString::fromStdString(inst->getName());
        }
        auto *unsetInstAction =
            menu.addAction(Icons::getIcon("link-slash"), i18n::translate("server_list.entry.unlink_instance").arg(instanceName));
        connect(unsetInstAction, &QAction::triggered, [this]() { emit signal_unsetInstanceRequested(_entry.address); });
    }

    const QString favLabel =
        _entry.favorited ? i18n::translate("server_list.entry.unfavorite") : i18n::translate("server_list.entry.favorite");
    const QIcon favIcon =
        _entry.favorited ? Icons::getIcon("star-half-stroke", QColor(255, 205, 0, 255)) : Icons::getIcon("star", QColor(255, 205, 0, 255));
    auto *favAction = menu.addAction(favIcon, favLabel);
    connect(favAction, &QAction::triggered, [this]() {
        _entry.favorited = !_entry.favorited;
        updateStarButton();
        emit signal_favoriteToggled(_entry.address, _entry.favorited);
    });

    menu.addSeparator();

    auto *copyAddrAction = menu.addAction(Icons::getIcon("at"), i18n::translate("server_list.entry.copy_address"));
    connect(copyAddrAction, &QAction::triggered, [this]() { QApplication::clipboard()->setText(_entry.address); });

    auto *copyInfoAction = menu.addAction(Icons::getIcon("clipboard"), i18n::translate("server_list.entry.copy_info"));
    connect(copyInfoAction, &QAction::triggered, [this]() {
        const QString info = _entry.name + "\n" + _entry.address + "\n" + _entry.gameVersion + "\n" + _entry.description;
        QApplication::clipboard()->setText(info);
    });

    if (_entry.isLocal) {
        menu.addSeparator();

        auto *editAction = menu.addAction(Icons::getIcon("pen-to-square"), i18n::translate("server_list.entry.edit"));
        connect(editAction, &QAction::triggered, [this]() { emit signal_editRequested(_entry.address); });

        auto *removeAction =
            menu.addAction(Icons::getIcon("trash-can", QColorConstants::Svg::indianred), i18n::translate("server_list.entry.remove"));
        connect(removeAction, &QAction::triggered, [this]() { emit signal_removeRequested(_entry.address); });
    }

    menu.exec(mapToGlobal(pos));
}
