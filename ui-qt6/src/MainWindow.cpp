#include "MainWindow.hpp"

#include <QPointer>

#include "Game.hpp"
#include "i18n/i18n.hpp"
#include "instance/InstanceList.hpp"
#include "loader/BetaEvolutions.hpp"
#include "network/Networking.hpp"
#include "server/BetaEvolutionsServers.hpp"
#include "server/ServerListLocal.hpp"
#include "theme/icons/Icons.hpp"
#include "updater/LauncherUpdater.hpp"
#include "widget/instances/InstancesViewWidget.hpp"
#include "widget/MessageDialog.hpp"

QTabWidget *MainWindow::_menu;
BottomWidget *MainWindow::_bottomWidget;
SettingsWidget *MainWindow::_settingsWidget;

MainWindow::MainWindow(QWidget *parent) :
    QWidget{parent}, _mainLayout{new QGridLayout(this)},
    _instanceViewWidget{new InstancesViewWidget(this)}, _changelogWidget{new ChangelogWidget(this)}, _aboutWidget{new AboutWidget(this)},
    _serverListWidget{new ServerListWidget(this)}, _offlinePopup{new OfflinePopupWidget(this)},
    _supportPopup{new SupportPopupWidget(this)},
    _progressBar{new QProgressBar(this)} {
    _menu = new QTabWidget(this);
    _bottomWidget = new BottomWidget(this);
    _settingsWidget = new SettingsWidget(this);

    initMenu();
    initMainLayout();
    initWindow();
    onStartup();

    connect(_instanceViewWidget, SIGNAL(signal_instanceSelected()), _bottomWidget, SLOT(onInstanceSelected()));
    connect(_instanceViewWidget, &InstancesViewWidget::signal_groupSelected, _bottomWidget, &BottomWidget::onGroupSelected);
    connect(
        _settingsWidget->_accountsWidget, SIGNAL(signal_accountSelected(std::string)), _bottomWidget, SLOT(onInstanceSelected()));

    _instanceViewWidget->populate();

    connect(_instanceViewWidget,
        SIGNAL(signal_joinModeTriggered(std::string)),
        _bottomWidget,
        SLOT(onPlayClicked(std::string)));
    connect(_bottomWidget, SIGNAL(signal_gameStarted(std::string)), _instanceViewWidget, SLOT(onGameStarted(std::string)));
    connect(_bottomWidget, &BottomWidget::signal_runStateChanged, _instanceViewWidget, &InstancesViewWidget::updateRunningIndicators);
    connect(_instanceViewWidget, &InstancesViewWidget::signal_joinModeTriggered, []() { _menu->setCurrentIndex(1); });
    connect(_instanceViewWidget, &InstancesViewWidget::signal_joinModeCanceled, []() { _menu->setCurrentIndex(1); });
    connect(
        _instanceViewWidget, &InstancesViewWidget::signal_instancePickedForServer, [](const QString &address, const QString &instancePath) {
            core::ServerListLocal::setInstanceForServer(address.toStdString(), instancePath.toStdString());
            _menu->setCurrentIndex(1);
        });
    connect(_instanceViewWidget, &InstancesViewWidget::signal_pickModeCanceled, []() { _menu->setCurrentIndex(1); });
    connect(_serverListWidget,
        &ServerListWidget::signal_setInstanceForServer,
        [this](const QString &address, const QString &version, const QString &pvn) {
            _menu->setCurrentIndex(0);
            _instanceViewWidget->enterPickMode(address, version, pvn);
        });
    connect(_serverListWidget, &ServerListWidget::signal_joinServer, this, &MainWindow::onJoinServer);
    connect(_menu, SIGNAL(currentChanged(int)), this, SLOT(onTabChanged(int)));
    connect(_bottomWidget, &BottomWidget::signal_launchDone, [this]() {
        _progressBar->hide();
        _progressBar->setValue(0);
    });
    connect(_bottomWidget, &BottomWidget::signal_recommendedJavaDownloadProgress, this, &MainWindow::onRecommendedJavaDownloadProgress);

    connect(_bottomWidget, &BottomWidget::signal_gameClosed, this, &MainWindow::onGameClosed);
    connect(_offlinePopup, &PopupWidget::visibilityChanged, this, &MainWindow::updatePopupPosition);
    connect(_supportPopup, &PopupWidget::visibilityChanged, this, &MainWindow::updatePopupPosition);

    SupportPopupWidget::recordFirstSeen();

    QPointer<MainWindow> self(this);
    core::Game::setProgressCallback([self]() {
        if (self != nullptr) {
            QMetaObject::invokeMethod(self, &MainWindow::onProgressUpdate, Qt::QueuedConnection);
        }
    });
}

void MainWindow::onTabChanged(const int index) {
    for (int i = 0; i < _menu->count(); i++) {
        const auto tabWidget = dynamic_cast<TabWidget *>(_menu->widget(i));
        if (i == index) {
            tabWidget->setActivated();
        } else {
            tabWidget->setDeactivated();
        }
    }

    updatePopupPosition();
}

void MainWindow::initMainLayout() {
    _progressBar->setRange(0, 100);
    _progressBar->setValue(0);
    _progressBar->setFixedHeight(18);
    _progressBar->setAlignment(Qt::AlignCenter);
    _progressBar->hide();

    _mainLayout->addWidget(_menu, 0, 0, 1, 11);
    _mainLayout->addWidget(_progressBar, 1, 0, 1, 11);
    _mainLayout->addWidget(_bottomWidget, 2, 0, 1, 11);

    _mainLayout->setSpacing(0);
    _mainLayout->setContentsMargins(0, 0, 0, 0);

    _mainLayout->setColumnMinimumWidth(10, 20);
    _mainLayout->setColumnMinimumWidth(0, 20);

    _mainLayout->setRowMinimumHeight(0, 100);
    _mainLayout->setRowMinimumHeight(2, 100);

    setLayout(_mainLayout);
}

void MainWindow::initWindow() {
    setWindowTitle("Betacraft Launcher " + QString("(%1)").arg(BETACRAFT_VERSION));
    resize(850, 480);
    setMinimumSize(700, 440);
    setFocusPolicy(Qt::StrongFocus);

    qApp->installEventFilter(this);
}

void MainWindow::initMenu() {
    _menu->addTab(_instanceViewWidget, i18n::translate("tabs.instances"));
    _menu->addTab(_serverListWidget, i18n::translate("tabs.server_list"));
    _menu->addTab(_settingsWidget, i18n::translate("tabs.settings"));
    _menu->addTab(_changelogWidget, i18n::translate("tabs.news"));
    _menu->addTab(_aboutWidget, i18n::translate("tabs.about"));

    if (QApplication::style()->name() != "macos") {
        _menu->setTabIcon(0, Icons::getIcon("box"));
        _menu->setTabIcon(1, Icons::getIcon("users"));
        _menu->setTabIcon(2, Icons::getIcon("gear"));
        _menu->setTabIcon(3, Icons::getIcon("newspaper"));
        _menu->setTabIcon(4, Icons::getIcon("circle-info"));
    }

    onTabChanged(0);
}

void MainWindow::onStartup() {
    QPointer<MainWindow> self(this);
    core::Networking::setConnectionStatusCallback([self](bool online) {
        if (self != nullptr) {
            self->runOnUiThread([self, online] {
                if (self != nullptr) {
                    self->checkOnlineStatus(online);
                }
            });
        }
    });

    core::Networking::checkConnectionAsync();
}

void MainWindow::changeEvent(QEvent *event) {
    if (event->type() == QEvent::StyleChange) {
        if (QApplication::style()->name() != "macos") {
            _menu->setTabIcon(0, Icons::getIcon("box"));
            _menu->setTabIcon(1, Icons::getIcon("users"));
            _menu->setTabIcon(2, Icons::getIcon("gear"));
            _menu->setTabIcon(3, Icons::getIcon("newspaper"));
            _menu->setTabIcon(4, Icons::getIcon("circle-info"));
        } else {
            for (int i = 0; i < _menu->count(); i++) {
                _menu->setTabIcon(i, QIcon());
            }
        }
    }

    QWidget::changeEvent(event);
}

void MainWindow::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    updatePopupPosition();
}

void MainWindow::updatePopupPosition() {
    PopupWidget *popup = _supportPopup;
    if (!_offlinePopup->isHidden()) {
        popup = _offlinePopup;
    }

    auto *content = _menu->currentWidget();
    if (!popup->isVisible() || content == nullptr) {
        if (_reservedPopupTab != nullptr && _reservedPopupTab->layout() != nullptr) {
            _reservedPopupTab->layout()->setContentsMargins(_reservedPopupMargins);
        }
        _reservedPopupTab = nullptr;
        return;
    }

    const int bannerWidth = content->width() - 2 * PopupWidget::Margin;
    if (bannerWidth <= 0) {
        return;
    }

    const int bannerHeight = popup->preferredHeight(bannerWidth);

    if (_reservedPopupTab != content) {
        if (_reservedPopupTab != nullptr && _reservedPopupTab->layout() != nullptr) {
            _reservedPopupTab->layout()->setContentsMargins(_reservedPopupMargins);
        }
        _reservedPopupTab = content;
        if (content->layout() != nullptr) {
            _reservedPopupMargins = content->layout()->contentsMargins();
        }
    }

    if (auto *layout = content->layout(); layout != nullptr) {
        const QMargins targetMargins(
            _reservedPopupMargins.left(),
            PopupWidget::Margin + bannerHeight + PopupWidget::Gap,
            _reservedPopupMargins.right(),
            _reservedPopupMargins.bottom()
        );
        if (layout->contentsMargins() != targetMargins) {
            layout->setContentsMargins(targetMargins);
        }
    }

    const QPoint topLeft = content->mapTo(this, QPoint(PopupWidget::Margin, PopupWidget::Margin));
    popup->setGeometry(topLeft.x(), topLeft.y(), bannerWidth, bannerHeight);
    popup->raise();
}

void MainWindow::onGameClosed(const std::string &instancePath) {
    const auto instance = core::InstanceList::get(instancePath);
    if (instance == nullptr
        || !_offlinePopup->isHidden()
        || !SupportPopupWidget::isDue(instance->getLastPlayTime())) {
        return;
    }

    _supportPopup->present();
    updatePopupPosition();
}

void MainWindow::checkOnlineStatus(bool online) const {
    if (online) {
        _changelogWidget->loadChangelog("https://raw.githubusercontent.com/betacraftuk/launcher/main/CHANGELOG.md");
        LauncherUpdater::checkAsync(const_cast<MainWindow *>(this));
    }

    if (online) {
        _offlinePopup->hide();
    } else if (!_offlinePopup->isDismissed()) {
        _supportPopup->postpone();
        _offlinePopup->show();
        _offlinePopup->raise();
    }
}

void MainWindow::runOnUiThread(const std::function<void()> &func) {
    QMetaObject::invokeMethod(this, func);
}

void MainWindow::raiseJavaManager() {
    _menu->setCurrentIndex(2);
    _settingsWidget->_content->setCurrentWidget(_settingsWidget->_javaWidget);
    _menu->parentWidget()->raise();
}

void MainWindow::repopulateJavaManager() {
    _settingsWidget->_javaWidget->populateJavaTreeView();
}

void MainWindow::processAccountRefreshFailForUsername(const std::string &key, const std::string &username) {
    _settingsWidget->_accountsWidget->showRefreshFailDialog(key, username);
    _settingsWidget->_accountsWidget->populateAccTreeView();
}

static const char *const BETA_EVOLUTIONS_UID = "betaevolutions";

static std::string findBetaEvolutionsInstance() {
    for (const auto &instance : core::InstanceList::getInstances()) {
        if (instance.getLoaderUid() == BETA_EVOLUTIONS_UID && instance.getVersion() == core::BetaEvolutions::MINECRAFT_VERSION) {
            return instance.getPath();
        }
    }
    return "";
}

static std::string createBetaEvolutionsInstance() {
    core::Instance instance("Beta Evolutions V2", "", core::BetaEvolutions::MINECRAFT_VERSION);
    instance.setLoader(BETA_EVOLUTIONS_UID, "");

    try {
        instance.create();
    } catch (std::invalid_argument &e) {
        MessageDialog::warning(i18n::translate("instance.create.failed").arg(e.what()));
        return "";
    }

    QPixmap(":/icons/loaders/betaevolutions.png").save(QString::fromStdString(instance.getDirectory()) + "instance_icon.png", "PNG");
    core::InstanceList::addGroup(std::make_shared<core::InstanceGroup>(instance.getPath()));
    core::InstanceList::update();
    return instance.getPath();
}

void MainWindow::onJoinServer(const QString &address, const QString &version, const QString &pvn) {
    if (_instanceViewWidget->isInJoinMode()) {
        return;
    }
    // if a specific instance is linked for this server, use it directly
    const std::string assignedPath = core::ServerListLocal::getInstanceForServer(address.toStdString());
    if (!assignedPath.empty()) {
        // avoid instances that have been removed but still exists in filesystem
        const auto instanceList = core::InstanceList::getInstances();
        const auto listed = std::find_if(instanceList.begin(), instanceList.end(), [&assignedPath](const core::Instance &instance) {
            return instance.getPath() == assignedPath;
        });
        if (listed != instanceList.end()) {
            const auto assignedInst = core::InstanceList::get(assignedPath);
            core::InstanceList::setSelected(assignedPath);
            _bottomWidget->onInstanceSelected();
            _bottomWidget->onPlayClicked(address.toStdString());
            return;
        }
        // linked instance no longer exists - fall through to normal flow
    }

    static bool declinedBetaEvolutions = false;
    const auto evolutionsServer = core::findBetaEvolutionsServer(address.toStdString());
    if (evolutionsServer != nullptr && version == core::BetaEvolutions::MINECRAFT_VERSION) {
        auto path = findBetaEvolutionsInstance();
        if (path.empty() && !declinedBetaEvolutions) {
            if (MessageDialog::question(this, i18n::translate("server_list.recommended_client.title"),
                    i18n::translate("server_list.recommended_client.text").arg(evolutionsServer->name))) {
                path = createBetaEvolutionsInstance();
            } else {
                // asked once per session, the vanilla flow below takes over from here
                declinedBetaEvolutions = true;
            }
        }

        if (!path.empty()) {
            core::ServerListLocal::setInstanceForServer(address.toStdString(), path);
            core::InstanceList::setSelected(path);
            QMetaObject::invokeMethod(_instanceViewWidget, "onInstanceAdded");
            _bottomWidget->onInstanceSelected();
            _bottomWidget->onPlayClicked(address.toStdString());
            return;
        }
    }

    const auto selected = core::InstanceList::getSelected();
    if (selected && QString::fromStdString(selected->getVersion()) == version) {
        _bottomWidget->onPlayClicked(address.toStdString());
        return;
    }
    // selected instance is not compatible - switch to instances tab and enter join mode
    _menu->setCurrentIndex(0);
    _instanceViewWidget->enterJoinMode(address, version, pvn);
}

bool MainWindow::eventFilter(QObject *obj, QEvent *event) {
    return _menu->currentWidget()->eventFilter(obj, event);
}

void MainWindow::onProgressUpdate() {
    const auto p = core::Game::getProgressSnapshot();
    if (p.totalBytes == 0)
        return;

    const uint64_t processed = p.processedBytes > p.totalBytes ? p.totalBytes : p.processedBytes;
    const uint64_t percentage = processed * 100 / p.totalBytes;

    _progressBar->setRange(0, 100);
    _progressBar->setFormat(i18n::translate("status.download_progress")
        // .arg(p.processedObjects)
        // .arg(p.totalObjects)
        .arg(bytesToHuman(processed), bytesToHuman(p.totalBytes)));
    _progressBar->setValue(static_cast<int>(percentage));
    _progressBar->show();
    _bottomWidget->setGameDownloadProgress(static_cast<int>(percentage));
}

void MainWindow::onRecommendedJavaDownloadProgress(const long long bytesDownloaded, const long long bytesTotal) {
    if (bytesTotal == 0) {
        _progressBar->setRange(0, 0);
        _progressBar->setFormat(i18n::translate("settings.java.installations.status.extracting"));
        _progressBar->show();
        return;
    }

    if (bytesTotal > 0) {
        const int percentage = static_cast<int>(bytesDownloaded * 100 / bytesTotal);
        _progressBar->setRange(0, 100);
        _progressBar->setValue(percentage);
        _progressBar->setFormat(i18n::translate("status.java_download_progress").arg(bytesToHuman(bytesDownloaded), bytesToHuman(bytesTotal)));
        _progressBar->show();
        return;
    }

    _progressBar->setRange(0, 0);
    _progressBar->setFormat(i18n::translate("status.java_downloading"));
    _progressBar->show();
}

// TODO: move to some util class
QString MainWindow::bytesToHuman(const uint64_t bytes) {
    const double kilo = bytes / 1024;
    const double mega = kilo / 1024;
    const double giga = mega / 1024;
    const double tera = giga / 1024;

    if (tera < 1 && giga < 1 && mega < 1 && kilo < 1) {
        return QString("%1 bytes").arg(bytes);
    }
    if (tera < 1 && giga < 1 && mega < 1) {
        return QString("%1 KB").arg(kilo, 0, 'f', 2);
    }
    if (tera < 1 && giga < 1) {
        return QString("%1 MB").arg(mega, 0, 'f', 2);
    }
    if (tera < 1) {
        return QString("%1 GB").arg(giga, 0, 'f', 2);
    }
    return QString("%1 TB").arg(tera, 0, 'f', 2);
}

MainWindow::~MainWindow() {
    core::Game::setProgressCallback(nullptr);
    core::Networking::setConnectionStatusCallback(nullptr);

    for (int i = 0; i < _menu->count(); i++) {
        const auto tabWidget = dynamic_cast<TabWidget *>(_menu->widget(i));
        tabWidget->onQuit();
    }
}
