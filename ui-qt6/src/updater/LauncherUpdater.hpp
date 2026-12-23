#pragma once

#include <functional>

#include <QString>

#include "updater/Updater.hpp"

class QWidget;

class LauncherUpdater {
public:
    static void setUnlockCallback(std::function<void()> unlockFn);
    static void cleanupOldFiles();
    static bool canAutoUpdate(QString &reason);
    static void checkAsync(QWidget *parent);
};
