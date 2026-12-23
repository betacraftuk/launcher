#pragma once

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFutureWatcher>
#include <QLabel>

#include "loader/Loader.hpp"

class LoaderDialog final : public QDialog {
    Q_OBJECT
public:
    struct Available {
        core::Loader::Info info;
        std::vector<std::string> versions;
        std::string recommended;
    };

    LoaderDialog(QWidget *parent, const std::string &minecraftVersion, const std::string &currentUid, const std::string &currentVersion);
    [[nodiscard]] std::string getUid() const;
    [[nodiscard]] std::string getVersion() const;

private slots:
    void onLoadersFetched();
    void onLoaderChanged(int index);

private:
    static QString translate(const std::string &key);

    std::string _minecraftVersion;
    std::string _currentUid;
    std::string _currentVersion;
    std::vector<Available> _available;
    QFutureWatcher<std::vector<Available>> _watcher;

    QLabel *_statusLabel;
    QComboBox *_loaderComboBox;
    QComboBox *_versionComboBox;
    QCheckBox *_autoUpdateCheckBox;
    QDialogButtonBox *_buttons;
};
