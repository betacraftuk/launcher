#include "LoaderDialog.hpp"

#include <QFormLayout>
#include <QPushButton>
#include <QVBoxLayout>
#include <QtConcurrent>

#include <future>

#include "../../../i18n/i18n.hpp"
#include "../../../theme/icons/Icons.hpp"

LoaderDialog::LoaderDialog(QWidget *parent, const std::string &minecraftVersion, const std::string &currentUid,
    const std::string &currentVersion) :
    QDialog(parent), _minecraftVersion(minecraftVersion), _currentUid(currentUid), _currentVersion(currentVersion),
    _statusLabel(new QLabel(this)), _loaderComboBox(new QComboBox(this)), _versionComboBox(new QComboBox(this)),
    _autoUpdateCheckBox(new QCheckBox(this)), _buttons(new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this)) {
    setWindowTitle(translate("title").arg(QString::fromStdString(minecraftVersion)));
    setMinimumWidth(360);

    _statusLabel->setText(translate("loading"));
    _autoUpdateCheckBox->setText(translate("auto_update"));
    _autoUpdateCheckBox->setChecked(!currentUid.empty() && currentVersion.empty());
    _buttons->button(QDialogButtonBox::Ok)->setText(translate("install"));
    _buttons->button(QDialogButtonBox::Ok)->setEnabled(false);
    _loaderComboBox->setEnabled(false);
    _loaderComboBox->setIconSize(QSize(22, 22));
    _versionComboBox->setEnabled(false);

    auto *form = new QFormLayout;
    form->addRow(translate("loader"), _loaderComboBox);
    form->addRow(translate("version"), _versionComboBox);
    form->addRow(QString(), _autoUpdateCheckBox);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(_statusLabel);
    layout->addLayout(form);
    layout->addWidget(_buttons);

    connect(_buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(_buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(_autoUpdateCheckBox, &QCheckBox::toggled, _versionComboBox, &QComboBox::setDisabled);
    connect(_loaderComboBox, &QComboBox::currentIndexChanged, this, &LoaderDialog::onLoaderChanged);
    connect(&_watcher, &QFutureWatcher<std::vector<Available>>::finished, this, &LoaderDialog::onLoadersFetched);

    _watcher.setFuture(QtConcurrent::run([minecraftVersion] {
        std::vector<std::future<Available>> pending;
        for (const auto &info : core::Loader::list()) {
            pending.push_back(std::async(std::launch::async, [info, minecraftVersion] {
                Available entry{info, core::Loader::getVersions(info.uid, minecraftVersion), ""};
                if (!entry.versions.empty()) {
                    entry.recommended = core::Loader::getRecommended(info.uid, minecraftVersion);
                }
                return entry;
            }));
        }

        std::vector<Available> available;
        for (auto &future : pending) {
            auto entry = future.get();
            if (!entry.versions.empty()) {
                available.push_back(entry);
            }
        }
        return available;
    }));
}

QString LoaderDialog::translate(const std::string &key) {
    return i18n::translate("instance.edit.loader_dialog." + key);
}

void LoaderDialog::onLoadersFetched() {
    _available = _watcher.result();
    if (_available.empty()) {
        _statusLabel->setText(translate("none_available").arg(QString::fromStdString(_minecraftVersion)));
        return;
    }

    _statusLabel->setVisible(false);
    _loaderComboBox->setEnabled(true);
    _versionComboBox->setEnabled(!_autoUpdateCheckBox->isChecked());
    _buttons->button(QDialogButtonBox::Ok)->setEnabled(true);

    int selected = 0;
    for (int i = 0; i < static_cast<int>(_available.size()); i++) {
        _loaderComboBox->addItem(Icons::getLoaderIcon(_available[i].info.uid), QString::fromStdString(_available[i].info.name));
        if (_available[i].info.uid == _currentUid) {
            selected = i;
        }
    }
    _loaderComboBox->setCurrentIndex(selected);
    onLoaderChanged(selected);
}

void LoaderDialog::onLoaderChanged(const int index) {
    _versionComboBox->clear();
    if (index < 0 || index >= static_cast<int>(_available.size())) {
        return;
    }

    const auto &entry = _available[index];
    const auto &preferred = entry.info.uid == _currentUid && !_currentVersion.empty() ? _currentVersion : entry.recommended;
    for (const auto &version : entry.versions) {
        auto label = QString::fromStdString(core::Loader::getDisplayVersion(_minecraftVersion, version));
        if (version == entry.recommended) {
            label = translate("recommended").arg(label);
        }
        _versionComboBox->addItem(label, QString::fromStdString(version));
        if (version == preferred) {
            _versionComboBox->setCurrentIndex(_versionComboBox->count() - 1);
        }
    }
}

std::string LoaderDialog::getUid() const {
    const auto index = _loaderComboBox->currentIndex();
    if (index < 0 || index >= static_cast<int>(_available.size())) {
        return "";
    }
    return _available[index].info.uid;
}

std::string LoaderDialog::getVersion() const {
    if (_autoUpdateCheckBox->isChecked()) {
        return "";
    }
    return _versionComboBox->currentData().toString().toStdString();
}
