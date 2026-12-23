#include "OnboardingWidget.hpp"

#include <QApplication>
#include <QFileDialog>
#include <QEvent>
#include <QEventLoop>
#include <QFutureWatcher>
#include <QHeaderView>
#include <QProgressBar>
#include <QProgressDialog>
#include <QStandardPaths>
#include <QStyleOptionButton>
#include <algorithm>
#include <qtconcurrentrun.h>

#include "../../i18n/UiTranslator.hpp"
#include "../../i18n/i18n.hpp"
#include "../../theme/icons/Icons.hpp"
#include "../../util/Path.hpp"
#include "../BottomWidget.hpp"
#include "../CheckableHeaderView.hpp"
#include "../FlatButton.hpp"
#include "../MessageDialog.hpp"
#include "../Tooltip.hpp"
#include "../settings/AccountRefreshDialog.hpp"
#include "../settings/AccountSettingsWidget.hpp"
#include "Settings.hpp"
#include "account/AccountList.hpp"
#include "ui_OnboardingMigrationGroup.h"
#include "ui_OnboardingWidget.h"

OnboardingWidget::OnboardingWidget(QWidget *parent) :
    QDialog(parent), _ui(new Ui::OnboardingWidget), _languageModel(new QStandardItemModel(this)) {
    UiTranslator::setup(_ui, this, "onboarding.");
    _ui->backButton->setIcon(Icons::getIcon("chevron-left", palette().text().color(), 0.75));

    buildLanguagePage();
    buildPreferencesPage();
    addMigrationPage(core::MigrationSource::LauncherV1);
    addMigrationPage(core::MigrationSource::LauncherV2_2023);
    addMigrationPage(core::MigrationSource::MultiMcPrism);

    auto *tooltips = new Tooltip::Controller(this);
    tooltips->addAboveArea(this, [this](const QPoint &globalPos, QString *text, QRect *targetRect) {
        for (const auto &page : _migrationPages) {
            for (QPushButton *button : {page.addPathButton, page.removePathButton}) {
                const QRect rect = button->rect().translated(button->mapToGlobal(QPoint(0, 0)));
                if (!button->isVisible() || !rect.contains(globalPos)) {
                    continue;
                }

                *text = i18n::translate(
                    button == page.addPathButton
                        ? "onboarding.migration.actions.add_installation"
                        : "onboarding.migration.actions.remove_installation"
                );
                *targetRect = rect;
                return true;
            }
        }
        return false;
    });

    connect(_ui->backButton, SIGNAL(clicked(bool)), this, SLOT(onBackClicked()));
    connect(_ui->nextButton, SIGNAL(clicked(bool)), this, SLOT(onNextClicked()));
    connect(_ui->languageTree->selectionModel(),
        SIGNAL(currentChanged(QModelIndex, QModelIndex)),
        this,
        SLOT(onLanguageSelectionChanged(QModelIndex)));

    refreshTexts();
}

OnboardingWidget::~OnboardingWidget() {
    for (const MigrationPage &page : _migrationPages) {
        delete page.ui;
    }

    delete _ui;
}

void OnboardingWidget::buildLanguagePage() {
    int selectedRow = 0;
    const auto langs = i18n::getLangMap();
    for (const auto &lang : langs.items()) {
        const auto code = QString::fromStdString(lang.key());
        auto *nameItem = new QStandardItem(QString::fromStdString(lang.value().get<std::string>()));
        nameItem->setData(code, Qt::UserRole);

        if (lang.key() == i18n::getLang()) {
            selectedRow = _languageModel->rowCount();
        }
        _languageModel->appendRow({nameItem, new QStandardItem(code)});
    }

    _ui->languageTree->setModel(_languageModel);
    _ui->languageTree->setCurrentIndex(_languageModel->index(selectedRow, 0));
}

void OnboardingWidget::buildPreferencesPage() {
    const auto settings = core::Settings::get();
    _ui->autoUpdateCheck->setChecked(settings->autoUpdate);
    _ui->crashReportsCheck->setChecked(settings->crashReports);

    QStyleOptionButton option;
    option.initFrom(_ui->autoUpdateCheck);
    option.rect = QRect(QPoint(0, 0), _ui->autoUpdateCheck->sizeHint());
    const int indent = style()->subElementRect(QStyle::SE_CheckBoxContents, &option, _ui->autoUpdateCheck).left();
    for (QLabel *description : {_ui->autoUpdateDescription, _ui->crashReportsDescription}) {
        QPalette mutedPalette = description->palette();
        mutedPalette.setColor(QPalette::WindowText, mutedPalette.color(QPalette::PlaceholderText));
        description->setPalette(mutedPalette);
        description->setContentsMargins(indent, 0, 0, 0);
    }

    connect(_ui->autoUpdateCheck, SIGNAL(toggled(bool)), this, SLOT(onAutoUpdateToggled(bool)));
    connect(_ui->crashReportsCheck, SIGNAL(toggled(bool)), this, SLOT(onCrashReportsToggled(bool)));
}

void OnboardingWidget::addMigrationPage(core::MigrationSource source) {
    MigrationPage page{core::PreviousLauncherMigration(source)};
    page.page = new QWidget(_ui->launcherTabs);
    page.ui = new Ui::OnboardingMigrationGroup;
    UiTranslator::setup(page.ui, page.page, "onboarding.");
    page.instanceModel = new QStandardItemModel(page.page);
    page.accountModel = new QStandardItemModel(page.page);
    page.instanceHeader = new CheckableHeaderView(page.ui->instanceTree);
    page.accountHeader = new CheckableHeaderView(page.ui->accountTree);
    page.ui->instanceTree->setHeader(page.instanceHeader);
    page.ui->accountTree->setHeader(page.accountHeader);
    page.ui->instanceTree->setModel(page.instanceModel);
    page.ui->accountTree->setModel(page.accountModel);
    page.ui->moveCheck->setIcon(Icons::getIcon("trash-can"));
    page.ui->emptyIcon->setPixmap(Icons::getIcon("circle-question").pixmap(28, 28));

    page.pathButtons = new FlatButtonGroup(page.ui->pathTree, Qt::Horizontal);
    page.addPathButton = new FlatButton("plus", page.pathButtons);
    page.removePathButton = new FlatButton("trash-can", QColorConstants::Svg::indianred, page.pathButtons);
    page.removePathButton->setEnabled(false);
    page.pathButtons->addButton(page.addPathButton);
    page.pathButtons->addButton(page.removePathButton);
    page.ui->pathTree->installEventFilter(this);

    connect(page.instanceHeader, SIGNAL(toggled(bool)), this, SLOT(onSectionToggled()));
    connect(page.accountHeader, SIGNAL(toggled(bool)), this, SLOT(onSectionToggled()));
    connect(page.addPathButton, SIGNAL(clicked(bool)), this, SLOT(onAddPathClicked()));
    connect(page.removePathButton, SIGNAL(clicked(bool)), this, SLOT(onRemovePathClicked()));
    connect(page.ui->pathTree, SIGNAL(itemSelectionChanged()), this, SLOT(onPathSelectionChanged()));
    connect(page.ui->moveCheck, SIGNAL(toggled(bool)), this, SLOT(onMoveToggled(bool)));

    _ui->launcherTabs->addTab(page.page, QString::fromStdString(page.migration.sourceName()));
    _migrationPages.push_back(page);
}

void OnboardingWidget::refreshMigrationPage(MigrationPage &page) {
    page.ui->pathTree->clear();
    for (const auto &location : page.migration.locations()) {
        const auto path = QString::fromStdString(location);
        const std::string status = page.migration.isInstallation(location) ? "found" : "missing";
        auto *item = new QTreeWidgetItem(page.ui->pathTree, {formatPath(path), i18n::translate("onboarding.migration.status." + status)});
        item->setData(0, Qt::UserRole, path);
        item->setIcon(0, Icons::getIcon("folder-open"));
    }

    populateItemModel(page.instanceModel,
        page.migration.discoverInstances(),
        "onboarding.migration.options.instances",
        "onboarding.migration.column.version",
        &core::MigrationItem::version);
    populateItemModel(page.accountModel,
        page.migration.discoverMicrosoftAccounts(),
        "onboarding.migration.options.microsoft_accounts",
        "onboarding.migration.column.uuid",
        &core::MigrationItem::path);

    const bool hasInstances = page.instanceModel->rowCount() > 0;
    const bool hasAccounts = page.accountModel->rowCount() > 0;
    page.ui->instanceTree->setVisible(hasInstances);
    page.ui->accountTree->setVisible(hasAccounts);
    page.ui->moveCheck->setVisible(hasInstances);
    page.ui->emptyState->setVisible(!hasInstances && !hasAccounts);
    const std::string emptyKey = std::string("onboarding.migration.empty.") + (page.migration.isAvailable() ? "nothing" : "missing");
    page.ui->emptyTitle->setText(i18n::translate(emptyKey + ".title"));
    page.ui->emptyDescription->setText(i18n::translate(emptyKey + ".description"));

    fitColumns(page.ui->pathTree);
    fitColumns(page.ui->instanceTree);
    fitColumns(page.ui->accountTree);
}

void OnboardingWidget::onSectionToggled() {
    const auto *header = qobject_cast<CheckableHeaderView *>(sender());
    for (const MigrationPage &page : _migrationPages) {
        if (header != page.instanceHeader && header != page.accountHeader) {
            continue;
        }

        const QStandardItemModel *model = header == page.instanceHeader ? page.instanceModel : page.accountModel;
        for (int row = 0; row < model->rowCount(); ++row) {
            model->item(row, 0)->setCheckState(header->isChecked() ? Qt::Checked : Qt::Unchecked);
        }
    }
}

void OnboardingWidget::onAddPathClicked() {
    MigrationPage &page = _migrationPages[_ui->launcherTabs->currentIndex()];
    const QString path = QFileDialog::getOpenFileName(this,
        i18n::translate("onboarding.migration.add_installation_picker_title").arg(QString::fromStdString(page.migration.sourceName())),
        QStandardPaths::writableLocation(QStandardPaths::DesktopLocation),
        QString::fromStdString(page.migration.filter()));

    if (path.isNull()) {
        return;
    }

    if (!page.migration.isAvailable()) {
        page.migration.clearLocations();
    }

    page.migration.addLocation(path.toStdString());
    refreshMigrationPage(page);
}

void OnboardingWidget::onRemovePathClicked() {
    MigrationPage &page = _migrationPages[_ui->launcherTabs->currentIndex()];
    const auto selected = page.ui->pathTree->selectedItems();
    if (selected.isEmpty()) {
        return;
    }

    page.migration.removeLocation(selected.first()->data(0, Qt::UserRole).toString().toStdString());
    refreshMigrationPage(page);
}

void OnboardingWidget::onPathSelectionChanged() {
    for (const MigrationPage &page : _migrationPages) {
        page.removePathButton->setEnabled(!page.ui->pathTree->selectedItems().isEmpty());
    }
}

bool OnboardingWidget::eventFilter(QObject *watched, QEvent *event) {
    if (event->type() == QEvent::Resize) {
        for (const MigrationPage &page : _migrationPages) {
            if (watched == page.ui->pathTree) {
                page.pathButtons->move(page.ui->pathTree->width() - page.pathButtons->width() - 8,
                    page.ui->pathTree->height() - page.pathButtons->height() - 8);
            }
        }
    }

    return QDialog::eventFilter(watched, event);
}

void OnboardingWidget::fitColumns(QTreeView *view) {
    QHeaderView *header = view->header();
    header->setSectionResizeMode(0, QHeaderView::Stretch);
    header->setSectionResizeMode(1, QHeaderView::Fixed);
    view->resizeColumnToContents(1);
    header->resizeSection(1, header->sectionSize(1) + 24);
}

void OnboardingWidget::refreshTexts() {
    UiTranslator::retranslate(_ui, this, "onboarding.");
    _languageModel->setHorizontalHeaderLabels(
        {i18n::translate("onboarding.language.column.name"), i18n::translate("onboarding.language.column.code")});
    fitColumns(_ui->languageTree);

    for (MigrationPage &page : _migrationPages) {
        UiTranslator::retranslate(page.ui, page.page, "onboarding.");
        refreshMigrationPage(page);
    }

    updatePage();
}

void OnboardingWidget::updatePage() {
    const QWidget *current = _ui->pages->currentWidget();
    const auto key = "onboarding." + current->property("pageKey").toString().toStdString();

    QStringList steps;
    for (int i = 0; i < _ui->pages->count(); ++i) {
        const auto title = i18n::translate("onboarding." + _ui->pages->widget(i)->property("pageKey").toString().toStdString() + ".title");
        steps << (i == _ui->pages->currentIndex() ? "<b>" + title + "</b>" : title);
    }

    _ui->stepsLabel->setText(steps.join(" › "));
    _ui->pageIcon->setPixmap(Icons::getIcon(current->property("iconName").toString()).pixmap(22, 22));
    _ui->pageTitle->setText(i18n::translate(key + ".title"));
    _ui->pageDescription->setText(i18n::translate(key + ".description"));
    _ui->backButton->setEnabled(current != _ui->languagePage);
    _ui->nextButton->setText(current == _ui->accountsPage
            ? i18n::translate("onboarding.actions.finish")
            : i18n::translate("onboarding.actions.next"));
    _ui->nextButton->setIcon(Icons::getIcon(current == _ui->accountsPage ? "check" : "chevron-right", palette().text().color(), 0.75));
}

void OnboardingWidget::onBackClicked() {
    if (_ui->pages->currentWidget() == _ui->migrationsPage && _ui->launcherTabs->currentIndex() > 0) {
        _ui->launcherTabs->setCurrentIndex(_ui->launcherTabs->currentIndex() - 1);
        return;
    }

    _ui->pages->setCurrentIndex(_ui->pages->currentIndex() - 1);
    updatePage();
}

void OnboardingWidget::onNextClicked() {
    const QWidget *current = _ui->pages->currentWidget();
    if (current == _ui->accountsPage) {
        runMigrations(false);
        accept();
        return;
    }

    if (current == _ui->migrationsPage) {
        if (_ui->launcherTabs->currentIndex() < _ui->launcherTabs->count() - 1) {
            _ui->launcherTabs->setCurrentIndex(_ui->launcherTabs->currentIndex() + 1);
            return;
        }

        runMigrations(true);

        delete _accountsWidget;
        _accountsWidget = new AccountSettingsWidget(_ui->accountsPage);
        _accountsWidget->setActivated();
        _ui->accountsLayout->addWidget(_accountsWidget);
    }

    _ui->pages->setCurrentIndex(_ui->pages->currentIndex() + 1);
    updatePage();
}

void OnboardingWidget::onLanguageSelectionChanged(const QModelIndex &current) {
    if (!current.isValid()) {
        return;
    }

    const auto lang = _languageModel->item(current.row(), 0)->data(Qt::UserRole).toString().toStdString();
    if (lang == i18n::getLang()) {
        return;
    }

    i18n::setLang(lang);
    refreshTexts();
}

void OnboardingWidget::onAutoUpdateToggled(const bool checked) {
    const auto settings = core::Settings::get();
    settings->autoUpdate = checked;
    settings->save();
}

void OnboardingWidget::onCrashReportsToggled(const bool checked) {
    const auto settings = core::Settings::get();
    settings->crashReports = checked;
    settings->save();
}

void OnboardingWidget::runMigrations(bool accounts) {
    std::vector<core::MigrationPlan> plans;
    for (const MigrationPage &page : _migrationPages) {
        if (!page.migration.isAvailable()) {
            continue;
        }

        core::MigrationPlan plan;
        plan.source = page.migration.source();
        plan.transferMode = page.ui->moveCheck->isChecked() ? core::InstanceTransferMode::Move : core::InstanceTransferMode::Copy;
        if (accounts) {
            plan.microsoftAccounts = collectItems(page.accountModel);
        } else {
            plan.instances = collectItems(page.instanceModel);
        }

        const auto selected = [](const core::MigrationItem &item) { return item.selected; };
        if (std::any_of(plan.instances.begin(), plan.instances.end(), selected)
            || std::any_of(plan.microsoftAccounts.begin(), plan.microsoftAccounts.end(), selected)) {
            plans.push_back(plan);
        }
    }

    if (plans.empty()) {
        return;
    }

    if (accounts) {
        runAccountMigrations(plans);
    } else {
        runInstanceMigrations(plans);
    }
}

void OnboardingWidget::runInstanceMigrations(const std::vector<core::MigrationPlan> &plans) {
    QProgressDialog progress(i18n::translate("onboarding.progress.title"), QString(), 0, 1, this);
    progress.setWindowModality(Qt::ApplicationModal);
    progress.setCancelButton(nullptr);
    progress.setAutoClose(false);
    progress.setAutoReset(false);
    progress.setMinimumDuration(0);
    auto *bar = new QProgressBar;
    bar->setRange(0, 1);
    progress.setBar(bar);
    progress.show();

    QProgressDialog *dialog = &progress;
    QStringList failed;
    QStringList incomplete;
    waitForFuture(QtConcurrent::run([plans, dialog, bar, &failed, &incomplete] {
        int planIndex = 0;
        for (const core::MigrationPlan &plan : plans) {
            ++planIndex;
            core::PreviousLauncherMigration migration(plan.source);
            migration.migrate(plan, [dialog, bar, planIndex, &failed, &incomplete, totalPlans = plans.size()](const core::MigrationProgress &state) {
                if (state.fail) {
                    failed << QString::fromStdString(state.name);
                } else if (state.incomplete) {
                    incomplete << QString::fromStdString(state.name);
                }

                QMetaObject::invokeMethod(
                    dialog,
                    [dialog, bar, planIndex, totalPlans, state] {
                        const int total = std::max(1, state.total);
                        bar->setMaximum(static_cast<int>(totalPlans) * total);
                        bar->setValue((planIndex - 1) * total + state.current);
                        dialog->setLabelText(QString::fromStdString(state.message));
                    },
                    Qt::QueuedConnection);
            });
        }
    }));

    progress.hide();
    showMigrationIssues(failed, incomplete);
}

void OnboardingWidget::showMigrationIssues(const QStringList &failed, const QStringList &incomplete) {
    QStringList notes;
    if (!failed.isEmpty()) {
        notes << i18n::translate("onboarding.migration.issues.failed").arg(failed.join("\n"));
    }

    if (!incomplete.isEmpty()) {
        notes << i18n::translate("onboarding.migration.issues.incomplete").arg(incomplete.join("\n"));
    }

    if (!notes.isEmpty()) {
        MessageDialog::warning(this, i18n::translate("onboarding.migration.issues.title"), notes.join("\n\n"));
    }
}

void OnboardingWidget::runAccountMigrations(const std::vector<core::MigrationPlan> &plans) {
    int count = 0;
    for (const core::MigrationPlan &plan : plans) {
        for (const core::MigrationItem &account : plan.microsoftAccounts) {
            if (account.selected && core::AccountList::get(account.path) == nullptr) {
                ++count;
            }
        }
    }

    AccountRefreshDialog refreshDialog(this);
    if (count > 0) {
        refreshDialog.show();
    }

    AccountRefreshDialog *dialog = &refreshDialog;
    waitForFuture(QtConcurrent::run([plans, dialog, count] {
        int index = 0;
        std::string currentId;
        for (const core::MigrationPlan &plan : plans) {
            core::PreviousLauncherMigration migration(plan.source);
            migration.migrate(
                plan,
                [](const core::MigrationProgress &) {},
                [dialog, count, &index, &currentId](const core::MigrationItem &account, core::MicrosoftAuth::Stage stage) {
                    if (account.id != currentId) {
                        currentId = account.id;
                        ++index;
                    }

                    QMetaObject::invokeMethod(
                        dialog,
                        [dialog, account, stage, index, count] {
                            dialog->setAccount(account.path, account.name, index, count);
                            dialog->setStage(stage);
                        },
                        Qt::QueuedConnection);
                });
        }
    }));

    refreshDialog.finish();
}

void OnboardingWidget::waitForFuture(const QFuture<void> &future) {
    QFutureWatcher<void> watcher;
    QEventLoop loop;
    connect(&watcher, SIGNAL(finished()), &loop, SLOT(quit()));
    watcher.setFuture(future);
    loop.exec();
}

void OnboardingWidget::populateItemModel(QStandardItemModel *model,
    const std::vector<core::MigrationItem> &items,
    const std::string &titleKey,
    const std::string &columnKey,
    std::string core::MigrationItem::*column) {
    model->clear();
    model->setHorizontalHeaderLabels({i18n::translate(titleKey), i18n::translate(columnKey)});

    auto monoFont = QFont("JetBrains Mono NL");
    monoFont.setStyleHint(QFont::Monospace);

    for (const auto &item : items) {
        auto *nameItem = new QStandardItem(QString::fromStdString(item.name));
        nameItem->setCheckable(true);
        nameItem->setCheckState(item.selected ? Qt::Checked : Qt::Unchecked);
        nameItem->setData(QString::fromStdString(item.id), IdRole);
        nameItem->setData(QString::fromStdString(item.path), PathRole);
        nameItem->setData(QString::fromStdString(item.location), LocationRole);
        nameItem->setData(QString::fromStdString(item.refreshToken), RefreshTokenRole);
        auto *columnItem = new QStandardItem(QString::fromStdString(item.*column));
        columnItem->setFont(monoFont);

        model->appendRow({nameItem, columnItem});
    }
}

std::vector<core::MigrationItem> OnboardingWidget::collectItems(QStandardItemModel *model) {
    std::vector<core::MigrationItem> items;
    for (int row = 0; row < model->rowCount(); ++row) {
        const QStandardItem *item = model->item(row, 0);
        items.emplace_back(item->data(IdRole).toString().toStdString(),
            item->text().toStdString(),
            item->data(PathRole).toString().toStdString(),
            item->data(RefreshTokenRole).toString().toStdString(),
            item->checkState() == Qt::Checked);
        items.back().location = item->data(LocationRole).toString().toStdString();
    }
    return items;
}

void OnboardingWidget::onMoveToggled(const bool checked) {
    auto *check = qobject_cast<QCheckBox *>(sender());
    QPalette palette = QGuiApplication::palette();
    if (checked) {
        palette.setColor(QPalette::WindowText, BottomWidget::killColor());
    }
    check->setPalette(palette);
    check->setIcon(checked ? Icons::getIcon("trash-can", BottomWidget::killColor()) : Icons::getIcon("trash-can"));
}
