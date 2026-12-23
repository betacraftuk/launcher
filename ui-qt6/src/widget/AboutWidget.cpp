#include "AboutWidget.hpp"

#include <QApplication>
#include <QDate>
#include <QDesktopServices>
#include <QFile>
#include <QTextBrowser>
#include <QTextStream>
#include <QUrl>
#include <qtextobject.h>

#include "../i18n/UiTranslator.hpp"
#include "../i18n/i18n.hpp"
#include "../theme/icons/Icons.hpp"
#include "SupportPopupWidget.hpp"
#include "ui_AboutWidget.h"
#include "util/FileSystem.hpp"

AboutWidget::AboutWidget(QWidget *parent) : TabWidget(parent), _ui{new Ui::AboutWidget} {
    UiTranslator::setup(_ui, this, "about.");

    _ui->logo->setPixmap(QPixmap(":/assets/logo.png"));

    initAboutLayout();
    initCreditsLayout();
    initLicenseLayout();

    connect(_ui->websiteLink, SIGNAL(linkActivated(QString)), this, SLOT(onLinkActivated(QString)));
    connect(_ui->discordLink, SIGNAL(linkActivated(QString)), this, SLOT(onLinkActivated(QString)));
    connect(_ui->githubLink, SIGNAL(linkActivated(QString)), this, SLOT(onLinkActivated(QString)));
    connect(_ui->patreonLink, SIGNAL(linkActivated(QString)), this, SLOT(onLinkActivated(QString)));
}

AboutWidget::~AboutWidget() {
    delete _ui;
}

void AboutWidget::changeEvent(QEvent *event) {
    TabWidget::changeEvent(event);

    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange) {
        initAboutLayoutLinks();
    }
}

void AboutWidget::initCreditsLayout() const {
    _ui->creditsList->document()->setDefaultTextOption(QTextOption(Qt::AlignHCenter));
    _ui->creditsList->document()->setDocumentMargin(12);

    QFile file(":/CONTRIBUTORS.md");
    if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QTextStream in(&file);
        const QString content = in.readAll();
        _ui->creditsList->setMarkdown(content);
    }
}

void AboutWidget::initLicenseLayout() const {
    _ui->licenseList->document()->setDefaultTextOption(QTextOption(Qt::AlignHCenter));
    _ui->licenseList->document()->setDocumentMargin(12);

    QStringList lines;
    for (const auto *path : {":/LICENSE", ":/THIRD_PARTY_NOTICES.txt"}) {
        if (QFile file(path); file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            if (!lines.isEmpty()) {
                lines << QString();
            }
            for (const QString &line : QString::fromUtf8(file.readAll()).split('\n')) {
                lines << line.trimmed();
            }
        }
    }
    _ui->licenseList->setPlainText(lines.join('\n'));
}

void AboutWidget::initAboutLayoutLinks() const {
    const auto linkColor = QApplication::palette().link().color().name();
    const auto setLink = [linkColor](QLabel *icon, QLabel *link, const QString &iconName, const QString &text, const QUrl &url) {
        icon->setPixmap(Icons::getIcon(iconName).pixmap(20, 20));
        link->setText(QString(R"(<a href="%1" style="color: %2; text-decoration: underline;">%3</a>)")
                .arg(url.toString().toHtmlEscaped(), linkColor, text.toHtmlEscaped()));
    };

    setLink(_ui->websiteIcon, _ui->websiteLink, "globe", i18n::translate("about.links.website"), QUrl("https://betacraft.uk/"));
    setLink(_ui->discordIcon, _ui->discordLink, "discord", i18n::translate("about.links.discord"), QUrl("https://discord.gg/d4WvXeQ"));
    setLink(_ui->githubIcon,
        _ui->githubLink,
        "github",
        i18n::translate("about.links.github"),
        QUrl("https://github.com/betacraftuk/betacraft-launcher/"));
    setLink(_ui->patreonIcon, _ui->patreonLink, "patreon", i18n::translate("about.links.patreon"), QUrl(SupportPopupWidget::PatreonUrl));
}

void AboutWidget::initAboutLayout() const {
    initAboutLayoutLinks();

    const std::string os = core::FileSystem::getPlatform();
    _ui->versionLabel->setText(QString("%1 - %2 - qt-%3").arg(BETACRAFT_FULL_VERSION, QString::fromStdString(os), QT6_VERSION));
    _ui->copyrightLabel->setText(QString("© Betacraft 2018-") + QString::number(QDate::currentDate().year()));
}

void AboutWidget::onLinkActivated(const QString &link) {
    QDesktopServices::openUrl(QUrl(link));
}
