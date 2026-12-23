#pragma once
#include <QFutureWatcher>
#include <QTimer>

#include "BaseSettingsWidget.hpp"

namespace Ui {
class JavaSettingsWidget;
}

class JavaSettingsWidget final : public BaseSettingsWidget {
    Q_OBJECT
public:
    explicit JavaSettingsWidget(QWidget *parent = nullptr);
    ~JavaSettingsWidget() override;

    void populateJavaTreeView() const;
private slots:
    void onCurrentRowChanged(const QModelIndex &from, const QModelIndex &to) const;
    void onJavaInstallClicked();
    void onSetAsDefault(const QModelIndex &index) const;
    void onAddButtonClicked();
    void onRemoveButtonClicked() const;
    void onRefreshButtonClicked() const;
    void onDownloadFinished() const;
    void onDownloadProgressTick() const;

private:
    Ui::JavaSettingsWidget *_ui;

    QFutureWatcher<std::string> _watcher;
    QTimer *_progressTimer;
};
