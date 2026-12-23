#include "JavaSettingsWidget.hpp"

#include <QLabel>

#include "../../i18n/i18n.hpp"
#include "../../theme/icons/Icons.hpp"
#include "Betacraft.hpp"
#include "DefaultStarDelegate.hpp"
#include "java/JavaList.hpp"
#include "java/JavaRepo.hpp"
#include "ui_JavaSettingsWidget.h"

#ifdef _WIN32
QString _javaExecName = "java.exe (*.exe)";
#elif defined(__linux__) || defined(__APPLE__)
QString _javaExecName = "java (java *.plugin)";
#endif

#include <QApplication>
#include <QClipboard>
#include <QFileDialog>
#include <QHeaderView>
#include <QTimer>
#include <QToolTip>
#include <qtconcurrentrun.h>

QIcon xicon;
QIcon plus;
QIcon minus;
QIcon download;

JavaSettingsWidget::JavaSettingsWidget(QWidget *parent) :
    BaseSettingsWidget{"java", parent}, _ui{new Ui::JavaSettingsWidget}, _progressTimer{new QTimer(this)} {
    auto *form = new QWidget(this);
    setupForm(_ui, form);
    _layout->addWidget(form);

    // Add icons to buttons
    xicon = Icons::getIcon("xmark");
    plus = Icons::getIcon("circle-plus");
    minus = Icons::getIcon("trash-can", QColorConstants::Svg::indianred);
    download = Icons::getIcon("download");

    _ui->addInstallationButton->setIcon(plus);
    _ui->removeInstallationButton->setIcon(minus);
    _ui->refreshButton->setIcon(Icons::getIcon("rotate"));
    _ui->downloadJavaButton->setIcon(download);

    // Populate Java repository list
    auto javaRepoVersions = core::JavaRepo::getJavaRepoMatchingOS();
    for (auto javaRepoVersion : javaRepoVersions) {
        auto jrpPointer = std::make_shared<core::JavaRepo>(std::move(javaRepoVersion));

        QVariant q;
        q.setValue(jrpPointer);

        _ui->javaDownloadList->addItem(QString::fromStdString(jrpPointer->getFullVersion() + " (" + jrpPointer->getVendor() + ")"), q);
    }

    if (!core::Betacraft::online) {
        _ui->downloadJavaButton->setDisabled(true);
        _ui->javaDownloadList->setDisabled(true);
    }

    const auto starDelegate = new DefaultStarDelegate(_ui->javaTreeView);
    _ui->javaTreeView->setItemDelegateForColumn(0, starDelegate);

    this->populateJavaTreeView();

    connect(_ui->downloadJavaButton, SIGNAL(clicked(bool)), this, SLOT(onJavaInstallClicked()));
    connect(starDelegate, SIGNAL(defaultRequested(QModelIndex)), this, SLOT(onSetAsDefault(QModelIndex)));
    connect(_ui->removeInstallationButton, SIGNAL(clicked(bool)), this, SLOT(onRemoveButtonClicked()));
    connect(_ui->addInstallationButton, SIGNAL(clicked(bool)), this, SLOT(onAddButtonClicked()));
    connect(_ui->refreshButton, SIGNAL(clicked(bool)), this, SLOT(onRefreshButtonClicked()));
    connect(&_watcher, &QFutureWatcher<std::string>::finished, this, &JavaSettingsWidget::onDownloadFinished);
    connect(_progressTimer, SIGNAL(timeout()), this, SLOT(onDownloadProgressTick()));
    connect(_ui->javaTreeView->selectionModel(), &QItemSelectionModel::currentRowChanged, this, &JavaSettingsWidget::onCurrentRowChanged);
    connect(_ui->javaTreeView, SIGNAL(doubleClicked(QModelIndex)), this, SLOT(onSetAsDefault(QModelIndex)));
}

JavaSettingsWidget::~JavaSettingsWidget() {
    delete _ui;
}

void JavaSettingsWidget::populateJavaTreeView() const {
    _ui->javaTreeView->populate();

    _ui->removeInstallationButton->setDisabled(true);
}

void JavaSettingsWidget::onCurrentRowChanged(const QModelIndex &to, const QModelIndex &from) const {
    _ui->removeInstallationButton->setDisabled(!to.isValid());
}

void JavaSettingsWidget::onJavaInstallClicked() {
    if (!_watcher.isFinished()) {
        core::JavaRepo::downloadCanceled.store(true);
        _watcher.cancel();
        return;
    }
    _ui->downloadJavaButton->setDisabled(true);

    auto java = _ui->javaDownloadList->currentData(Qt::UserRole).value<std::shared_ptr<core::JavaRepo>>();

    const QFuture<std::string> future = QtConcurrent::run([=]() { return java->download(); });
    _watcher.setFuture(future);

    _ui->progressBar->setVisible(true);
    _progressTimer->start(100); // refresh every 0.1s

    _ui->downloadJavaButton->setText(translate("installations.actions.cancel"));
    _ui->downloadJavaButton->setIcon(xicon);
    _ui->downloadJavaButton->setDisabled(false);
}

void JavaSettingsWidget::onDownloadFinished() const {
    if (!_watcher.isCanceled()) {
        const auto pathToJava = _watcher.future().result();

        if (!pathToJava.empty()) {
            const auto java = core::JavaList::add(pathToJava);
            if (java != nullptr) {
                core::JavaList::setDefaultIfUnset(*java);
            }
            core::JavaList::update();

            populateJavaTreeView();
        }
    }

    core::JavaRepo::downloadCanceled.store(false);

    _ui->downloadJavaButton->setText(translate("installations.actions.download"));
    _ui->downloadJavaButton->setIcon(download);

    // if (_downloadRecommendedJava) {
    //     _downloadRecommendedJava = false;

    //     int rowCount = _javaTreeView->model()->rowCount() - 1;

    //     QModelIndex index = _javaTreeItemModel->item(rowCount, 1)->index();
    //     _javaTreeView->setCurrentIndex(index);

    //     onSetAsDefaultClicked();
    // }

    _ui->progressBar->setVisible(false);
    _progressTimer->stop();
}

void JavaSettingsWidget::onSetAsDefault(const QModelIndex &index) const {
    const auto canBeDefault = _ui->javaTreeView->_model->item(index.row(), 0)->data(DefaultStarDelegate::CanBeDefaultRole).toBool();
    if (!canBeDefault) {
        return;
    }

    const QString path = _ui->javaTreeView->_model->item(index.row(), 5)->data(Qt::UserRole).toString();

    const auto java = core::JavaList::getByPath(path.toStdString());
    if (java == nullptr) {
        return;
    }

    core::JavaList::setDefault(static_cast<core::JavaDefault>(java->getMajorVersion()), *java);
    core::JavaList::update();

    const auto model = _ui->javaTreeView->_model;
    for (int i = 0; i < model->rowCount(); i++) {
        if (model->item(i, 1)->data(Qt::DisplayRole).toInt() != java->getMajorVersion()) {
            continue;
        }

        const auto icon = (i == index.row())
            ? QVariant(DefaultStarDelegate::defaultIcon())
            : QVariant();
        model->item(i, 0)->setData(icon, Qt::DecorationRole);
    }
}

void JavaSettingsWidget::onAddButtonClicked() {
    const QString title(translate("installations.add_title"));
    QString path = QFileDialog::getOpenFileName(this, title, "", _javaExecName);

    if (!path.isNull()) {
        if (path.endsWith(QString(".plugin"))) {
            path.append("/Contents/Home/bin/java");
        }

        core::JavaList::add(path.toStdString());
        core::JavaList::update();
        populateJavaTreeView();
    }
}

void JavaSettingsWidget::onRemoveButtonClicked() const {
    const int row = _ui->javaTreeView->currentIndex().row();

    if (row > -1) {
        const QString path = _ui->javaTreeView->_model->item(row, 5)->data(Qt::UserRole).toString();
        core::JavaList::remove(path.toStdString());
        core::JavaList::update();
        populateJavaTreeView();
    }
}

void JavaSettingsWidget::onRefreshButtonClicked() const {
    QApplication::setOverrideCursor(Qt::WaitCursor);
    core::JavaList::refresh(true);
    core::JavaList::update();
    QApplication::restoreOverrideCursor();

    populateJavaTreeView();
}

void JavaSettingsWidget::onDownloadProgressTick() const {
    QString progressString(translate("installations.status.downloading"));

    // >0 - downloading, 0 - extracting, -1 - no action
    const auto bytesTotal = core::JavaRepo::bytesTotal.load();
    const auto bytesDownloaded = core::JavaRepo::bytesDownloaded.load();

    if (bytesTotal >= 0) {
        _ui->progressBar->setRange(0, static_cast<int>(bytesTotal));
        _ui->progressBar->setValue(static_cast<int>(bytesDownloaded));

        if (bytesTotal == 0) {
            _ui->progressBar->setFormat(translate("installations.status.extracting"));
            return;
        }

        const QLocale locale = this->locale();
        const QString progressMB = locale.formattedDataSize(bytesDownloaded);
        const QString totalMB = locale.formattedDataSize(bytesTotal);

        progressString += " - " + progressMB;
        progressString += " / " + totalMB;
    }

    _ui->progressBar->setFormat(progressString);
}
