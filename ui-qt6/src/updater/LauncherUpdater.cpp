#include "LauncherUpdater.hpp"

#include <atomic>
#include <cerrno>
#include <cstdio>
#include <cstring>

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QPointer>
#include <QProcess>
#include <QProcessEnvironment>
#include <QProgressDialog>
#include <QStandardPaths>
#include <QtConcurrent/QtConcurrent>

#include "../i18n/i18n.hpp"
#include "../widget/MessageDialog.hpp"
#include "Logger.hpp"
#include "Settings.hpp"
#include "util/FileSystem.hpp"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <sys/stat.h>
#endif

static std::function<void()> g_unlockCallback;
static std::atomic<bool> g_checkStarted{false};

enum class AutoUpdateState { READY, DISABLED_SILENT, NEEDS_MOVE_MACOS, NOT_WRITABLE };
enum class ApplyStatus { OK, INSTALL_FAILED, RELAUNCH_FAILED };

static bool isPortableDataDirName(const QString &name) {
    return name.compare("betacraft2", Qt::CaseInsensitive) == 0 || name.compare("betacraft2-dev", Qt::CaseInsensitive) == 0;
}

#ifdef _WIN32
static bool moveFileWin(const QString &from, const QString &to, bool replaceExisting, DWORD &lastError) {
    const std::wstring wFrom = QDir::toNativeSeparators(from).toStdWString();
    const std::wstring wTo = QDir::toNativeSeparators(to).toStdWString();
    const DWORD flags = replaceExisting ? MOVEFILE_REPLACE_EXISTING : 0;
    if (MoveFileExW(wFrom.c_str(), wTo.c_str(), flags) != 0) {
        lastError = 0;
        return true;
    }
    lastError = GetLastError();
    return false;
}

static void cleanupOldFilesWindows(const QString &exeDir) {
    QDir dir(exeDir);
    if (!dir.exists()) {
        return;
    }

    const QString updateDir = dir.filePath(".update");
    if (QDir(updateDir).exists()) {
        const bool removed = QDir(updateDir).removeRecursively();
        core::Logger::log("updater", "Cleanup staging dir %: %", {updateDir.toStdString(), removed ? "removed" : "failed"});
    }

    QStringList stack{exeDir};
    while (!stack.isEmpty()) {
        const QString current = stack.takeLast();
        QDir currentDir(current);
        const auto entries = currentDir.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QFileInfo &entry : entries) {
            if (entry.isDir()) {
                if (current == exeDir && isPortableDataDirName(entry.fileName())) {
                    continue;
                }
                stack.append(entry.absoluteFilePath());
            } else if (entry.fileName().endsWith(".old", Qt::CaseInsensitive)) {
                const bool removed = QFile::remove(entry.absoluteFilePath());
                core::Logger::log("updater", "Cleanup old file %: %", {entry.absoluteFilePath().toStdString(), removed ? "removed" : "failed"});
            }
        }
    }
}
#endif

#ifdef __APPLE__
static bool isInDownloadsFolder(const QString &appPath) {
    const QString downloads = QDir::cleanPath(QDir::fromNativeSeparators(QStandardPaths::writableLocation(QStandardPaths::DownloadLocation)));
    if (downloads.isEmpty()) {
        return false;
    }
    const QString cleanedApp = QDir::cleanPath(QDir::fromNativeSeparators(appPath));
    const QString canonicalApp = QFileInfo(appPath).canonicalFilePath();
    const QString canonicalDownloads = QFileInfo(downloads).canonicalFilePath();

    if (cleanedApp.startsWith(downloads + '/', Qt::CaseInsensitive)) {
        return true;
    }
    if (!canonicalApp.isEmpty() && !canonicalDownloads.isEmpty() &&
        canonicalApp.startsWith(canonicalDownloads + '/', Qt::CaseInsensitive)) {
        return true;
    }
    return false;
}
#endif

static QProcessEnvironment sanitizedAppImageEnv() {
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    const QString oldAppDir = env.value("APPDIR");
    env.remove("APPIMAGE");
    env.remove("APPDIR");
    env.remove("ARGV0");
    env.remove("OWD");

    if (!oldAppDir.isEmpty() && env.contains("LD_LIBRARY_PATH")) {
        const QStringList parts = env.value("LD_LIBRARY_PATH").split(':', Qt::SkipEmptyParts);
        QStringList filtered;
        for (const QString &part : parts) {
            if (!part.startsWith(oldAppDir)) {
                filtered.append(part);
            }
        }
        if (filtered.isEmpty()) {
            env.remove("LD_LIBRARY_PATH");
        } else {
            env.insert("LD_LIBRARY_PATH", filtered.join(':'));
        }
    }
    return env;
}

static void unlockSingleInstanceLock() {
    if (g_unlockCallback) {
        core::Logger::log("updater", "Releasing lock");
        g_unlockCallback();
    }
}

void LauncherUpdater::setUnlockCallback(std::function<void()> unlockFn) {
    g_unlockCallback = std::move(unlockFn);
}

static QString getUpdateTargetPath() {
#ifdef __linux__
    const QByteArray appImage = qgetenv("APPIMAGE");
    if (!appImage.isEmpty()) {
        return QString::fromLocal8Bit(appImage);
    }
    return QString();
#elif defined(__APPLE__)
    QFileInfo file(QCoreApplication::applicationFilePath());
    QDir dir = file.dir();
    if (dir.dirName() == "MacOS" && dir.cdUp() && dir.dirName() == "Contents" && dir.cdUp() && dir.dirName().endsWith(".app")) {
        return dir.absolutePath();
    }
    return QString();
#else
    return QCoreApplication::applicationFilePath();
#endif
}

static AutoUpdateState getAutoUpdateState(QString &reason) {
    const QString target = getUpdateTargetPath();
#ifdef __linux__
    if (target.isEmpty()) {
        reason = "Install managed externally.";
        return AutoUpdateState::DISABLED_SILENT;
    }
    const QFileInfo targetInfo(target);
    if (!QFileInfo(targetInfo.absolutePath()).isWritable()) {
        reason = "AppImage directory is not writable: " + targetInfo.absolutePath();
        return AutoUpdateState::NOT_WRITABLE;
    }
    return AutoUpdateState::READY;
#elif defined(__APPLE__)
    if (target.isEmpty()) {
        reason = "Not running from a macOS .app bundle.";
        return AutoUpdateState::DISABLED_SILENT;
    }
    if (target.contains("/AppTranslocation/")) {
        reason = "Running from macOS AppTranslocation: " + target;
        return AutoUpdateState::NEEDS_MOVE_MACOS;
    }
    if (isInDownloadsFolder(target)) {
        reason = "Running from Downloads folder: " + target;
        return AutoUpdateState::NEEDS_MOVE_MACOS;
    }
    const QFileInfo targetInfo(target);
    if (!QFileInfo(targetInfo.absolutePath()).isWritable()) {
        reason = "Application folder is not writable: " + targetInfo.absolutePath();
        return AutoUpdateState::NOT_WRITABLE;
    }
    return AutoUpdateState::READY;
#elif defined(_WIN32)
    const QFileInfo targetInfo(target);
    if (!QFileInfo(targetInfo.absolutePath()).isWritable()) {
        reason = "Application folder is not writable: " + targetInfo.absolutePath();
        return AutoUpdateState::NOT_WRITABLE;
    }
    return AutoUpdateState::READY;
#else
    reason = "Unsupported platform.";
    return AutoUpdateState::DISABLED_SILENT;
#endif
}

bool LauncherUpdater::canAutoUpdate(QString &reason) {
    return getAutoUpdateState(reason) == AutoUpdateState::READY;
}

static QString getDownloadPath(const core::updater::UpdateInfo &info) {
    const QString target = getUpdateTargetPath();
    const QFileInfo targetInfo(target);
#ifdef __linux__
    return QDir(targetInfo.absolutePath()).filePath("." + targetInfo.fileName() + ".update");
#elif defined(__APPLE__)
    return QDir(targetInfo.absolutePath()).filePath("." + targetInfo.fileName() + ".update/update.zip");
#elif defined(_WIN32)
    if (QString::fromStdString(info.asset.name).endsWith(".exe", Qt::CaseInsensitive)) {
        const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/updates";
        QDir().mkpath(dir);
        return QDir(dir).filePath(QString::fromStdString(info.asset.name));
    }
    return QDir(targetInfo.absolutePath()).filePath(".update/update.zip");
#else
    Q_UNUSED(info);
    return QString();
#endif
}

void LauncherUpdater::cleanupOldFiles() {
    const QString target = getUpdateTargetPath();
    if (target.isEmpty()) {
        return;
    }
    const QFileInfo targetInfo(target);
#ifdef __linux__
    const QString stale = QDir(targetInfo.absolutePath()).filePath("." + targetInfo.fileName() + ".update");
    if (QFile::exists(stale)) {
        const bool removed = QFile::remove(stale);
        core::Logger::log("updater", "Cleanup stale file %: %", {stale.toStdString(), removed ? "removed" : "failed"});
    }
#elif defined(__APPLE__)
    const QString backup = target + ".old";
    if (QDir(backup).exists()) {
        const bool removed = QDir(backup).removeRecursively();
        core::Logger::log("updater", "Cleanup backup bundle %: %", {backup.toStdString(), removed ? "removed" : "failed"});
    }
    const QString staging = QDir(targetInfo.absolutePath()).filePath("." + targetInfo.fileName() + ".update");
    if (QDir(staging).exists()) {
        const bool removed = QDir(staging).removeRecursively();
        core::Logger::log("updater", "Cleanup staging dir %: %", {staging.toStdString(), removed ? "removed" : "failed"});
    }
#elif defined(_WIN32)
    cleanupOldFilesWindows(targetInfo.absolutePath());
#endif
}

static ApplyStatus applyAndRestart(const core::updater::UpdateInfo &info, const QString &downloadedPath, QString &error) {
    const QString target = getUpdateTargetPath();
    const QFileInfo targetInfo(target);
    if (target.isEmpty()) {
        error = "No valid update target path.";
        return ApplyStatus::INSTALL_FAILED;
    }

    core::Logger::log("updater", "Starting install of % to %", {info.version, target.toStdString()});

#ifdef __APPLE__
    const QString stagingDir = QDir(targetInfo.absolutePath()).filePath("." + targetInfo.fileName() + ".update");
    const QString extractedDir = QDir(stagingDir).filePath("extracted");
    QDir(extractedDir).removeRecursively();
    if (!QDir().mkpath(extractedDir)) {
        error = "Couldn't create extraction directory: " + extractedDir;
        return ApplyStatus::INSTALL_FAILED;
    }

    core::Logger::log("updater", "Extracting % to %", {downloadedPath.toStdString(), extractedDir.toStdString()});
    QProcess ditto;
    ditto.start("/usr/bin/ditto", {"-x", "-k", downloadedPath, extractedDir});
    if (!ditto.waitForFinished(120000) || ditto.exitStatus() != QProcess::NormalExit || ditto.exitCode() != 0) {
        const QString stderrText = QString::fromUtf8(ditto.readAllStandardError()).trimmed();
        error = QString("ditto failed (exit=%1, status=%2): %3")
            .arg(ditto.exitCode())
            .arg(static_cast<int>(ditto.exitStatus()))
            .arg(stderrText);
        QDir(stagingDir).removeRecursively();
        return ApplyStatus::INSTALL_FAILED;
    }

    const QStringList apps = QDir(extractedDir).entryList({"*.app"}, QDir::Dirs | QDir::NoDotAndDotDot);
    if (apps.size() != 1) {
        error = QString("Expected 1 .app bundle in archive, found %1 (%2)").arg(apps.size()).arg(apps.join(", "));
        QDir(stagingDir).removeRecursively();
        return ApplyStatus::INSTALL_FAILED;
    }

    const QString stagedApp = QDir(extractedDir).filePath(apps.first());
    const QString backupApp = target + ".old";
    if (QDir(backupApp).exists() && !QDir(backupApp).removeRecursively()) {
        error = "Failed to remove existing backup bundle: " + backupApp;
        QDir(stagingDir).removeRecursively();
        return ApplyStatus::INSTALL_FAILED;
    }

    core::Logger::log("updater", "Moving existing bundle % to %", {target.toStdString(), backupApp.toStdString()});
    if (std::rename(target.toLocal8Bit().constData(), backupApp.toLocal8Bit().constData()) != 0) {
        error = QString("Failed to move existing bundle (%1 to %2): %3")
            .arg(target, backupApp, QString::fromLocal8Bit(std::strerror(errno)));
        QDir(stagingDir).removeRecursively();
        return ApplyStatus::INSTALL_FAILED;
    }

    core::Logger::log("updater", "Moving new bundle % to %", {stagedApp.toStdString(), target.toStdString()});
    if (std::rename(stagedApp.toLocal8Bit().constData(), target.toLocal8Bit().constData()) != 0) {
        const QString moveErr = QString::fromLocal8Bit(std::strerror(errno));
        const int rb = std::rename(backupApp.toLocal8Bit().constData(), target.toLocal8Bit().constData());
        error = QString("Failed to move updated bundle into place (%1 to %2): %3 (rollback: %4)")
            .arg(stagedApp, target, moveErr, rb == 0 ? "ok" : QString::fromLocal8Bit(std::strerror(errno)));
        QDir(stagingDir).removeRecursively();
        return ApplyStatus::INSTALL_FAILED;
    }

    const bool cleaned = QDir(stagingDir).removeRecursively();
    core::Logger::log("updater", "Removed staging dir %: %", {stagingDir.toStdString(), cleaned ? "ok" : "failed"});

    unlockSingleInstanceLock();
    core::Logger::log("updater", "Relaunching %", {target.toStdString()});
    if (!QProcess::startDetached("/usr/bin/open", {"-n", target})) {
        error = "Updated successfully, failed to relaunch: " + target;
        return ApplyStatus::RELAUNCH_FAILED;
    }

    core::Logger::log("updater", "Relaunch requested, exiting current process");
    QCoreApplication::quit();
    return ApplyStatus::OK;

#elif defined(__linux__)
    core::Logger::log("updater", "Setting executable permissions on %", {downloadedPath.toStdString()});
    if (::chmod(downloadedPath.toLocal8Bit().constData(), 0755) != 0) {
        error = QString("chmod(0755) failed for %1: %2").arg(downloadedPath, QString::fromLocal8Bit(std::strerror(errno)));
        return ApplyStatus::INSTALL_FAILED;
    }

    core::Logger::log("updater", "Replacing AppImage % to %", {downloadedPath.toStdString(), target.toStdString()});
    if (std::rename(downloadedPath.toLocal8Bit().constData(), target.toLocal8Bit().constData()) != 0) {
        error = QString("rename(%1 -> %2) failed: %3").arg(downloadedPath, target, QString::fromLocal8Bit(std::strerror(errno)));
        return ApplyStatus::INSTALL_FAILED;
    }

    unlockSingleInstanceLock();
    core::Logger::log("updater", "Relaunching AppImage % with sanitized env", {target.toStdString()});
    QProcess proc;
    proc.setProgram(target);
    proc.setArguments({});
    proc.setProcessEnvironment(sanitizedAppImageEnv());
    if (!proc.startDetached()) {
        error = "Updated successfully, failed to relaunch: " + target;
        return ApplyStatus::RELAUNCH_FAILED;
    }

    core::Logger::log("updater", "Relaunch requested, exiting current process");
    QCoreApplication::quit();
    return ApplyStatus::OK;

#elif defined(_WIN32)
    // installer
    if (QString::fromStdString(info.asset.name).endsWith(".exe", Qt::CaseInsensitive)) {
        core::Logger::log("updater", "Handing off to installer at %", {downloadedPath.toStdString()});
        unlockSingleInstanceLock();
        if (!QProcess::startDetached(downloadedPath, {"/SILENT", "/CLOSEAPPLICATIONS", "/RESTARTAPPLICATIONS"})) {
            error = "Failed to launch update installer: " + downloadedPath;
            return ApplyStatus::INSTALL_FAILED;
        }
        core::Logger::log("updater", "Installer started, exiting");
        QCoreApplication::quit();
        return ApplyStatus::OK;
    }

    // zip
    const QString exeDir = targetInfo.absolutePath();
    const QString stagingRoot = QDir(exeDir).filePath(".update");
    const QString stagedDir = QDir(stagingRoot).filePath("staged");
    QDir(stagedDir).removeRecursively();
    if (!QDir().mkpath(stagedDir)) {
        error = "Couldn't create update staging directory: " + stagedDir;
        return ApplyStatus::INSTALL_FAILED;
    }

    core::Logger::log("updater", "Extracting % to %", {downloadedPath.toStdString(), stagedDir.toStdString()});
    try {
        core::FileSystem::extract(downloadedPath.toStdString(), stagedDir.toStdString());
    } catch (const std::exception &e) {
        error = QString("Failed to extract update archive: %1").arg(QString::fromUtf8(e.what()));
        QDir(stagingRoot).removeRecursively();
        return ApplyStatus::INSTALL_FAILED;
    }

    const QString defaultExe = QDir(stagedDir).filePath("Betacraft.exe");
    const QString currentExeName = targetInfo.fileName();
    if (QFile::exists(defaultExe) && currentExeName.compare("Betacraft.exe", Qt::CaseInsensitive) != 0) {
        if (!QFile::rename(defaultExe, QDir(stagedDir).filePath(currentExeName))) {
            error = QString("Failed to rename staged executable to %1").arg(currentExeName);
            QDir(stagingRoot).removeRecursively();
            return ApplyStatus::INSTALL_FAILED;
        }
    }

    QStringList relFiles;
    QDirIterator it(stagedDir, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString fullPath = it.next();
        const QString rel = QDir(stagedDir).relativeFilePath(fullPath);
        const QString topDir = rel.section('/', 0, 0);
        if (isPortableDataDirName(topDir)) {
            continue;
        }
        relFiles.append(rel);
    }

    if (relFiles.isEmpty()) {
        error = "Update archive contained no files?";
        QDir(stagingRoot).removeRecursively();
        return ApplyStatus::INSTALL_FAILED;
    }

    core::Logger::log("updater", "Replacing % file(s) in %", {std::to_string(relFiles.size()), exeDir.toStdString()});

    struct MovedRecord {
        QString src;
        QString dst;
    };
    QVector<MovedRecord> backedUp;
    QVector<MovedRecord> installed;

    auto rollback = [&]() {
        core::Logger::log(
            "updater",
            "Rolling back % installed and % backup file(s)",
            {std::to_string(installed.size()), std::to_string(backedUp.size())}
        );
        DWORD ignoredErr = 0;
        for (int i = installed.size() - 1; i >= 0; --i) {
            moveFileWin(installed[i].dst, installed[i].src, true, ignoredErr);
        }
        for (int i = backedUp.size() - 1; i >= 0; --i) {
            moveFileWin(backedUp[i].dst, backedUp[i].src, true, ignoredErr);
        }
    };

    for (const QString &rel : relFiles) {
        const QString stagedFile = QDir(stagedDir).filePath(rel);
        const QString targetFile = QDir(exeDir).filePath(rel);
        const QString backupFile = targetFile + ".old";
        QDir().mkpath(QFileInfo(targetFile).absolutePath());

        DWORD winErr = 0;
        if (QFile::exists(targetFile)) {
            if (!moveFileWin(targetFile, backupFile, true, winErr)) {
                rollback();
                error = QString("Failed to back up %1 (MoveFileExW error %2)").arg(rel).arg(winErr);
                QDir(stagingRoot).removeRecursively();
                return ApplyStatus::INSTALL_FAILED;
            }
            backedUp.append({targetFile, backupFile});
        }
        if (!moveFileWin(stagedFile, targetFile, false, winErr)) {
            rollback();
            error = QString("Failed to install %1 (MoveFileExW error %2)").arg(rel).arg(winErr);
            QDir(stagingRoot).removeRecursively();
            return ApplyStatus::INSTALL_FAILED;
        }
        installed.append({stagedFile, targetFile});
    }

    const bool cleaned = QDir(stagingRoot).removeRecursively();
    core::Logger::log("updater", "Removed staging dir %: %", {stagingRoot.toStdString(), cleaned ? "ok" : "failed"});

    unlockSingleInstanceLock();
    core::Logger::log("updater", "Relaunching %", {target.toStdString()});
    if (!QProcess::startDetached(target, {}, exeDir)) {
        error = "Updated successfully, failed to relaunch: " + target;
        return ApplyStatus::RELAUNCH_FAILED;
    }

    core::Logger::log("updater", "Relaunch requested, exiting");
    QCoreApplication::quit();
    return ApplyStatus::OK;
#else
    Q_UNUSED(info);
    Q_UNUSED(downloadedPath);
    error = "Auto-update is not supported on this platform.";
    return ApplyStatus::INSTALL_FAILED;
#endif
}

void LauncherUpdater::checkAsync(QWidget *parent) {
#ifdef BETACRAFT_DEV_ENV
    Q_UNUSED(parent);
    return;
#endif

    bool expected = false;
    if (!g_checkStarted.compare_exchange_strong(expected, true)) {
        return;
    }

    if (!core::Settings::get()->autoUpdate) {
        core::Logger::log("updater", "Auto-update disabled in settings");
        return;
    }

    QString stateReason;
    const AutoUpdateState state = getAutoUpdateState(stateReason);
    if (state == AutoUpdateState::DISABLED_SILENT) {
        core::Logger::log("updater", "Auto-update disabled: %", {stateReason.toStdString()});
        return;
    }
    if (state != AutoUpdateState::READY) {
        core::Logger::log("updater", "Auto-update blocked (will still check for updates): %", {stateReason.toStdString()});
    } else {
        core::Logger::log("updater", "Checking for updates (current: %, target: %)", {BETACRAFT_VERSION, getUpdateTargetPath().toStdString()});
    }

    QPointer<QWidget> safeParent(parent);
    (void)QtConcurrent::run([safeParent, state]() {
        const core::updater::CheckResult result = core::updater::Updater::checkForUpdate(BETACRAFT_VERSION);
        if (!result.ok) {
            core::Logger::log("updater", "Update check failed: %", {result.error});
            return;
        }
        if (!result.updateAvailable) {
            core::Logger::log("updater", "No update available (current: %)", {BETACRAFT_VERSION});
            return;
        }

        QMetaObject::invokeMethod(
            safeParent ? static_cast<QObject *>(safeParent.data()) : static_cast<QObject *>(QCoreApplication::instance()),
            [safeParent, state, info = result.info]() {
                if (safeParent == nullptr) {
                    return;
                }

                if (state == AutoUpdateState::NEEDS_MOVE_MACOS) {
                    const QString text = i18n::translate("updater.available.move_required")
                        .arg(QString::fromStdString(info.version), BETACRAFT_VERSION);
                    MessageDialog::information(safeParent, i18n::translate("updater.available.title"), text);
                    return;
                }

                if (state == AutoUpdateState::NOT_WRITABLE) {
                    const QString text = i18n::translate("updater.available.not_writable")
                        .arg(QString::fromStdString(info.version), BETACRAFT_VERSION);
                    MessageDialog::information(safeParent, i18n::translate("updater.available.title"), text);
                    return;
                }

                const QString prompt = i18n::translate("updater.available.text")
                    .arg(QString::fromStdString(info.version), BETACRAFT_VERSION);
                if (!MessageDialog::question(safeParent, i18n::translate("updater.available.title"), prompt)) {
                    core::Logger::log("updater", "User declined update %", {info.version});
                    return;
                }

                auto *progress = new QProgressDialog(
                    i18n::translate("updater.downloading.text"), i18n::translate("updater.downloading.cancel"),
                    0, 100, safeParent
                );
                progress->setWindowTitle(i18n::translate("updater.downloading.title"));
                progress->setWindowModality(Qt::WindowModal);
                progress->setAutoClose(false);
                progress->setAutoReset(false);
                progress->show();

                const auto canceled = std::make_shared<std::atomic<bool>>(false);
                QObject::connect(progress, &QProgressDialog::canceled, [canceled]() { canceled->store(true); });

                const QString destPath = getDownloadPath(info);
                core::Logger::log(
                    "updater",
                    "Downloading update % from % to % (% bytes)",
                    {info.version, info.asset.url, destPath.toStdString(), std::to_string(info.asset.size)}
                );
                QPointer<QProgressDialog> safeProgress(progress);

                (void)QtConcurrent::run([safeParent, safeProgress, info, destPath, canceled]() {
                    std::string downloadError;
                    const bool ok = core::updater::Updater::downloadUpdate(
                        info,
                        destPath.toStdString(),
                        downloadError,
                        [safeProgress, canceled](uint64_t done, uint64_t total) {
                            if (canceled->load()) {
                                return false;
                            }

                            if (total > 0 && safeProgress != nullptr) {
                                const int pct = static_cast<int>((done * 100) / total);
                                QMetaObject::invokeMethod(safeProgress, [safeProgress, pct]() {
                                    if (safeProgress != nullptr) {
                                        safeProgress->setValue(pct);
                                    }
                                });
                            }

                            return true;
                        });

                    QMetaObject::invokeMethod(
                        safeParent ? static_cast<QObject *>(safeParent.data()) : static_cast<QObject *>(QCoreApplication::instance()),
                        [safeParent, safeProgress, info, destPath, ok, downloadError, canceled]() {
                            const bool wasCanceled = canceled->load();
                            if (safeProgress != nullptr) {
                                safeProgress->disconnect();
                                safeProgress->close();
                                safeProgress->deleteLater();
                            }

                            if (safeParent == nullptr) {
                                return;
                            }

                            if (wasCanceled) {
                                core::Logger::log("updater", "Update download canceled");
                                QFile::remove(destPath);
                                return;
                            }

                            if (!ok) {
                                core::Logger::log("updater", "Update download failed: %", {downloadError});
                                MessageDialog::warning(safeParent,
                                    i18n::translate("updater.failed.title"),
                                    i18n::translate("updater.failed.download"));
                                return;
                            }

                            core::Logger::log("updater", "Download verified, applying update % from %", {info.version, destPath.toStdString()});
                            QString applyError;
                            const ApplyStatus status = applyAndRestart(info, destPath, applyError);
                            if (status != ApplyStatus::OK) {
                                core::Logger::log("updater", "Update apply failed: %", {applyError.toStdString()});
                                const auto key = status == ApplyStatus::RELAUNCH_FAILED ? "updater.failed.relaunch" : "updater.failed.install";
                                MessageDialog::warning(safeParent, i18n::translate("updater.failed.title"), i18n::translate(key));
                            }
                        });
                });
            });
    });
}
