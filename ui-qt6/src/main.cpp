#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QFontDatabase>
#include <QLockFile>
#include <QProgressDialog>
#include <QStandardPaths>

#include "CrashHandler.hpp"
#include "Logger.hpp"
#include "MainWindow.hpp"
#include "Settings.hpp"
#include "account/AccountList.hpp"
#include "game/DiscordPresence.hpp"
#include "i18n/i18n.hpp"
#include "instance/InstanceList.hpp"
#include "java/JavaList.hpp"
#include "java/JavaRepo.hpp"
#include "server/ServerListLocal.hpp"
#include "theme/LauncherStyle.hpp"
#include "updater/LauncherUpdater.hpp"
#include "util/FileSystem.hpp"
#include "version/VersionList.hpp"
#include "widget/MessageDialog.hpp"
#include "widget/onboarding/OnboardingWidget.hpp"
#include "widget/settings/LauncherSettingsWidget.hpp"

#ifdef _WIN32
#include <direct.h>
#endif

void initFonts() {
    const std::vector<std::string> fonts = {
        ":/fonts/jbmono/JetBrainsMonoNL-Regular.ttf",
    };

    for (auto &font : fonts) {
        if (QFontDatabase::addApplicationFont(QString::fromStdString(font)) == -1) {
            qWarning() << "Failed to load font: " << font.c_str();
        }
    }
}

void initJavaFiles() {
    const QString javaDir = "java/";
    const QString javaRes(":/java/");
    const QDir javaResSourceDir(javaRes);

    foreach (QString f, javaResSourceDir.entryList(QDir::Files)) {
        auto source = QString(javaRes + QDir::separator() + f);

        auto dest = QString(javaDir + f);
        if (QFile::exists(dest)) {
            QFile::remove(dest);
        }
        QFile::copy(source, dest);
    }
}

QFileInfo getLaunchedFile() {
    const QByteArray appImage = qgetenv("APPIMAGE");
    if (!appImage.isEmpty()) {
        return QFileInfo(QString::fromLocal8Bit(appImage));
    }

    QFileInfo file(QCoreApplication::applicationFilePath());
#ifdef __APPLE__
    QDir dir = file.dir();
    if (dir.dirName() == "MacOS" && dir.cdUp() && dir.dirName() == "Contents" && dir.cdUp() && dir.dirName().endsWith(".app")) {
        file = QFileInfo(dir.absolutePath());
    }
#endif
    return file;
}

void setWorkDir() {
#ifdef BETACRAFT_DEV_ENV
    const std::string betacraftDirName = "betacraft2-dev/";
#else
    const std::string betacraftDirName = "betacraft2/";
#endif

    const QFileInfo launchedFile = getLaunchedFile();
    if (launchedFile.fileName().contains("portable", Qt::CaseInsensitive)) {
        const std::string portableDirPath = launchedFile.absolutePath().toStdString() + "/" + betacraftDirName;
        if (QDir().mkpath(QString::fromStdString(portableDirPath)) && chdir(portableDirPath.c_str()) == 0) {
            core::FileSystem::portable = true;
        } else {
            MessageDialog::warning(
                nullptr,
                "Betacraft Launcher",
                QString::fromStdString("Couldn't use the portable data directory:\n" + portableDirPath + "\n\nFalling back to the default location.")
            );
        }
    }

#ifdef __APPLE__
    QString path = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    core::FileSystem::applicationSupportPath = path.toStdString() + "/";
#elif __linux__
    const passwd *pw = getpwuid(getuid());
    if (pw == nullptr || pw->pw_dir == nullptr) {
        core::FileSystem::applicationSupportPath =
            QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation).toStdString() + "/";
    } else {
        core::FileSystem::applicationSupportPath = std::string(pw->pw_dir) + "/.local/share/";
    }
#elif _WIN32
    QDir dir = QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
    dir.cdUp();
    core::FileSystem::applicationSupportPath = dir.path().toStdString() + "/";
#endif

    qDebug() << QString::fromStdString("Application support path: " + core::FileSystem::applicationSupportPath);
    if (core::FileSystem::portable) {
        qDebug() << QString::fromStdString("Portable mode: " + core::FileSystem::getWorkingDirectory());
        return;
    }

    const std::string betacraftDirPath = core::FileSystem::applicationSupportPath + betacraftDirName;
    core::FileSystem::makePath(betacraftDirPath, false);
    chdir(betacraftDirPath.c_str());
}

bool acquireLauncherLock(QLockFile &lockFile) {
    if (lockFile.tryLock(100)) {
        return true;
    }

    QString message = "Another launcher instance is already using this data directory.";
    qint64 pid = 0;
    QString hostname;
    QString appname;
    if (lockFile.getLockInfo(&pid, &hostname, &appname)) {
        message += QString("\nLock owner: %1 on %2, PID %3").arg(appname, hostname).arg(pid);
    }

    MessageDialog::warning(nullptr, "Betacraft Launcher", message);
    return false;
}

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);

#ifndef __APPLE__
    QApplication::setWindowIcon(QIcon(":/assets/favicon.ico"));
#endif
#ifdef __linux__
    QApplication::setStyle(new LauncherStyle(QApplication::style()->name()));
#else
    QApplication::setStyle(new LauncherStyle);
#endif

    QProgressDialog progress("", QString(), 0, 10);
    progress.setWindowTitle("Starting Betacraft");
    progress.setWindowModality(Qt::WindowModal);
    progress.setMinimumDuration(0);
    progress.setCancelButton(nullptr);

    const auto updateProgress = [&](int value, const QString &text) {
        progress.setLabelText(text);
        progress.setValue(value);
        QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
    };

    updateProgress(1, "Initializing fonts...");
    initFonts();

    updateProgress(2, "Initializing filesystem");
    LauncherUpdater::cleanupOldFiles();
    setWorkDir();
    CrashHandler::install();
    core::Logger::log("init", "Starting Betacraft % in % (portable: %)",
                      {BETACRAFT_VERSION, core::FileSystem::getWorkingDirectory(), core::FileSystem::portable ? "yes" : "no"});

    QLockFile launcherLock(QDir::current().absoluteFilePath("betacraft.lock"));
    launcherLock.setStaleLockTime(30000);
    if (!acquireLauncherLock(launcherLock)) {
        return 0;
    }
    LauncherUpdater::setUnlockCallback([&launcherLock]() { launcherLock.unlock(); });

    const bool firstRun = !core::FileSystem::exists("accounts.json") && !core::FileSystem::exists("instances.json");
    core::FileSystem::init();

    updateProgress(3, "Copying Java detection & repo files");
    initJavaFiles();

    updateProgress(4, "Initializing instances");
    core::InstanceList::init();

    updateProgress(5, "Initializing java repo");
    core::JavaRepo::init();

    updateProgress(6, "Initializing java installations");
    core::JavaList::init();

    updateProgress(7, "Initializing accounts");
    core::AccountList::init();
    core::ServerListLocal::init();

    updateProgress(8, "Initializing languages");
    i18n::init();

    updateProgress(9, "Initializing version list");
    QTimer::singleShot(0, nullptr, &core::VersionList::fetch);

    updateProgress(10, "Done");
    progress.hide();

    LauncherSettingsWidget::applySavedTheme();

    const auto settings = core::Settings::get();
    if (!settings->onboardingCompleted || !qgetenv("BC_FORCE_ONBOARDING").isEmpty()) {
        OnboardingWidget onboarding;
        if (onboarding.exec() != QDialog::Accepted) {
            return 0;
        }
        settings->onboardingCompleted = true;
        settings->save();
    }

    MainWindow window;
    window.show();

    DiscordPresence::init();
    const int exitCode = QApplication::exec();
    DiscordPresence::shutdown();

    return exitCode;
}
