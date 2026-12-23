#include "JavaTabWidget.hpp"

#include "../../../../theme/icons/Icons.hpp"
#include "../../../../util/Path.hpp"
#include "JavaTabSetCustomWidget.hpp"
#include "component/ComponentList.hpp"
#include "java/JavaList.hpp"
#include "ui_JavaTabWidget.h"
#include "version/Version.hpp"

JavaTabWidget::JavaTabWidget(QWidget *parent, const std::shared_ptr<core::Instance> &instance) :
    BaseInstanceWidget("edit.tab.java", parent), _instance(instance), _ui(new Ui::JavaTabWidget) {
    auto *form = new QWidget(this);
    setupForm(_ui, form);
    _layout->addWidget(form);

    _ui->setCustomJavaButton->setIcon(Icons::getIcon("square-pen"));
    _ui->memoryResetToDefaultButton->setIcon(Icons::getIcon("clock-rotate-left"));
    _ui->memoryAdviceIcon->setPixmap(Icons::getIcon("triangle-exclamation", QColor(255, 255, 0, 255)).pixmap(16, 16));

    _ui->memoryGroup->setChecked(_instance->enablesMemorySettings());
    _ui->javaArgumentsGroup->setChecked(_instance->enablesJvmArguments());

    setJavaInfo(false, "", "", "", "");

    QString args;
    for (const auto &arg : _instance->getRawJvmArguments()) {
        args.append('\n').append(QString::fromStdString(arg));
    }
    _ui->javaArgumentsTextEdit->setText(args.remove(0, 1));

    const bool useDefault = _instance->usesDefaultJava();
    _ui->useDefaultJavaCheckbox->setChecked(useDefault);

    if (const auto javaInstall = _instance->getJava(); javaInstall != nullptr) {
        _instanceJavaInstallPath = javaInstall->getPath();
    }

    _instanceGameVersion = _instance->getVersion();
    _instanceLoaderUid = _instance->getLoaderUid();
    _instanceName = _instance->getName();

    _ui->memoryMinBox->setValue(_instance->getMinMemory());
    _ui->memoryMaxBox->setValue(_instance->getMaxMemory());

    _ui->separateWithNewlinesCheckbox->setChecked(_instance->usesNewlinesInArgs());

    this->onDefaultToggled(useDefault);
    this->onMemoryValueChanged();

    connect(_ui->useDefaultJavaCheckbox, SIGNAL(clicked(bool)), this, SLOT(onDefaultToggled(bool)));
    connect(_ui->setCustomJavaButton, SIGNAL(clicked(bool)), this, SLOT(onSetCustomClicked()));
    connect(_ui->memoryResetToDefaultButton, SIGNAL(clicked(bool)), this, SLOT(onMemoryResetClicked()));
    connect(_ui->memoryMinBox, SIGNAL(valueChanged(int)), this, SLOT(onMemoryValueChanged()));
    connect(_ui->memoryMaxBox, SIGNAL(valueChanged(int)), this, SLOT(onMemoryValueChanged()));
}

JavaTabWidget::~JavaTabWidget() {
    delete _ui;
}

void JavaTabWidget::onSetCustomClicked() {
    if (_setCustomWidget != nullptr) {
        _setCustomWidget->raise();
        return;
    }
    _setCustomWidget = new JavaTabSetCustomWidget();
    _setCustomWidget->setData(QString::fromStdString(_instanceName), QString::fromStdString(_instanceJavaInstallPath));
    connect(_setCustomWidget, SIGNAL(signal_closed()), this, SLOT(onCustomSelectionClosed()));
    connect(_setCustomWidget, SIGNAL(signal_confirmed(QString)), this, SLOT(onCustomJavaSet(QString)));

    _setCustomWidget->show();
}

void JavaTabWidget::onCustomJavaSet(const QString &path) {
    _instanceJavaInstallPath = path.toStdString();
    const auto java = core::JavaList::getByPath(_instanceJavaInstallPath);
    if (java == nullptr) {
        return;
    }

    _ui->installToBeDownloadedLabel->hide();
    setJavaInfo(true, java->getVendor(), java->getFullVersion(), java->getArch(), java->getPath());

    emit signal_javaChanged();
}

void JavaTabWidget::onCustomSelectionClosed() {
    _setCustomWidget = nullptr;
}

void JavaTabWidget::onGameVersionChanged(const QString &version) {
    _instanceGameVersion = version.toStdString();
    onDefaultToggled(_ui->useDefaultJavaCheckbox->isChecked());
}

void JavaTabWidget::onLoaderChanged(const QString &uid) {
    _instanceLoaderUid = uid.toStdString();
    onDefaultToggled(_ui->useDefaultJavaCheckbox->isChecked());
}

void JavaTabWidget::onDefaultToggled(bool checked) {
    _ui->setCustomJavaButton->setEnabled(!checked);
    if (checked && _setCustomWidget != nullptr) {
        _setCustomWidget->close();
    }

    std::shared_ptr<core::Java> javaInstall = core::JavaList::getByPath(_instanceJavaInstallPath);
    const core::Version version(_instanceGameVersion);
    const auto major =
        core::ComponentList::getRecommendedJava(_instance, _instanceGameVersion, _instanceLoaderUid, version.getRecommendedMajorJava());
    if (checked || javaInstall == nullptr) {
        javaInstall = core::JavaList::getDefault(major);
    }

    if (javaInstall == nullptr) {
        const auto repo = core::JavaRepo::getJavaRepoMatchingOS();

        for (auto &java : repo) {
            if (java.getMajorVersion() == major) {
                _ui->installToBeDownloadedLabel->show();
                setJavaInfo(false, java.getVendor(), java.getFullVersion(), java.getArch(), java.getExpectedDownloadPath());
                break;
            }
        }
    } else {
        _ui->installToBeDownloadedLabel->hide();
        setJavaInfo(true, javaInstall->getVendor(), javaInstall->getFullVersion(), javaInstall->getArch(), javaInstall->getPath());
    }
}

void JavaTabWidget::setJavaInfo(
    const bool exists, const std::string &vendor, const std::string &version, const std::string &arch, const std::string &path) {
    QString startFormat = "", endFormat = "";
    if (!exists) {
        startFormat = "<i>";
        endFormat = "</i>";
    }

    _ui->installVendorLabel->setText(translate("install.info.vendor").arg(startFormat + QString::fromStdString(vendor) + endFormat));
    _ui->installVersionLabel->setText(translate("install.info.version").arg(startFormat + QString::fromStdString(version) + endFormat));
    _ui->installArchLabel->setText(translate("install.info.arch").arg(startFormat + QString::fromStdString(arch) + endFormat));
    _ui->installPathLabel->setText(translate("install.info.path").arg(startFormat + formatPath(QString::fromStdString(path)) + endFormat));
}

void JavaTabWidget::onMemoryValueChanged() {
    if (_ui->memoryMinBox->value() > _ui->memoryMaxBox->value()) {
        if (!_ui->memoryAdviceLabel->isHidden()) {
            return;
        }
        _ui->memoryAdviceIcon->show();
        _ui->memoryAdviceLabel->show();

        emit signal_invalidData();
    } else if (!_ui->memoryAdviceLabel->isHidden()) {
        _ui->memoryAdviceIcon->hide();
        _ui->memoryAdviceLabel->hide();

        emit signal_correctData();
    }
}

void JavaTabWidget::onMemoryResetClicked() {
    _ui->memoryMinBox->setValue(1024);
    _ui->memoryMaxBox->setValue(1024);

    this->onMemoryValueChanged();
}

void JavaTabWidget::writeTo(core::Instance &target) const {
    if (_ui->useDefaultJavaCheckbox->isChecked()) {
        target.setJava(nullptr);
    } else {
        const auto java = core::JavaList::getByPath(_instanceJavaInstallPath);
        if (java != nullptr) {
            target.setJava(java.get());
        }
    }

    target.setMinMemory(_ui->memoryMinBox->value());
    target.setMaxMemory(_ui->memoryMaxBox->value());
    target.setMemorySettingsEnabled(_ui->memoryGroup->isChecked());

    target.setJvmArguments(_ui->javaArgumentsTextEdit->toPlainText().toStdString());
    target.setUsesNewlinesInArgs(_ui->separateWithNewlinesCheckbox->isChecked());
    target.setJvmArgumentsEnabled(_ui->javaArgumentsGroup->isChecked());
}

void JavaTabWidget::applyChanges() {
    writeTo(*_instance);
}
