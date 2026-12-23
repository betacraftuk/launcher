#pragma once

#include <QDialog>
#include <QFuture>
#include <QStandardItemModel>
#include <QStringList>
#include <QVector>
#include <vector>

#include "onboarding/Migration.hpp"

namespace Ui {
class OnboardingWidget;
class OnboardingMigrationGroup;
}

class AccountSettingsWidget;
class CheckableHeaderView;
class FlatButtonGroup;
class QPushButton;
class QTreeView;

class OnboardingWidget final : public QDialog {
    Q_OBJECT
public:
    explicit OnboardingWidget(QWidget *parent = nullptr);
    ~OnboardingWidget() override;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void onBackClicked();
    void onNextClicked();
    void onLanguageSelectionChanged(const QModelIndex &current);
    void onAutoUpdateToggled(bool checked);
    void onCrashReportsToggled(bool checked);
    void onSectionToggled();
    void onAddPathClicked();
    void onRemovePathClicked();
    void onPathSelectionChanged();
    void onMoveToggled(bool checked);

private:
    struct MigrationPage {
        core::PreviousLauncherMigration migration;
        QWidget *page = nullptr;
        Ui::OnboardingMigrationGroup *ui = nullptr;
        QStandardItemModel *instanceModel = nullptr;
        QStandardItemModel *accountModel = nullptr;
        CheckableHeaderView *instanceHeader = nullptr;
        CheckableHeaderView *accountHeader = nullptr;
        FlatButtonGroup *pathButtons = nullptr;
        QPushButton *addPathButton = nullptr;
        QPushButton *removePathButton = nullptr;
    };

    enum ItemRole { IdRole = Qt::UserRole, PathRole, LocationRole, RefreshTokenRole };

    void buildLanguagePage();
    void buildPreferencesPage();
    void addMigrationPage(core::MigrationSource source);
    void refreshMigrationPage(MigrationPage &page);
    void refreshTexts();
    void updatePage();
    void runMigrations(bool accounts);
    void runInstanceMigrations(const std::vector<core::MigrationPlan> &plans);
    void showMigrationIssues(const QStringList &failed, const QStringList &incomplete);
    void runAccountMigrations(const std::vector<core::MigrationPlan> &plans);
    static void waitForFuture(const QFuture<void> &future);
    static void populateItemModel(QStandardItemModel *model,
        const std::vector<core::MigrationItem> &items,
        const std::string &titleKey,
        const std::string &columnKey,
        std::string core::MigrationItem::*column);
    static std::vector<core::MigrationItem> collectItems(QStandardItemModel *model);
    static void fitColumns(QTreeView *view);

    Ui::OnboardingWidget *_ui;
    QStandardItemModel *_languageModel;
    AccountSettingsWidget *_accountsWidget = nullptr;
    QVector<MigrationPage> _migrationPages;
};
