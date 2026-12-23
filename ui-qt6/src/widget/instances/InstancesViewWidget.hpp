#pragma once
#include <QDataStream>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QTreeWidget>

#include "../FlatButton.hpp"
#include "../TabWidget.hpp"
#include "../Tooltip.hpp"
#include "importer/InstanceImport.hpp"
#include "instance/Instance.hpp"
#include "instance/InstanceGroup.hpp"

QDataStream &operator<<(QDataStream &out, const core::Instance &inst);
QDataStream &operator>>(QDataStream &in, core::Instance &inst);
QDataStream &operator<<(QDataStream &out, const core::InstanceGroup &grp);
QDataStream &operator>>(QDataStream &in, core::InstanceGroup &grp);

Q_DECLARE_METATYPE(core::Instance)
Q_DECLARE_METATYPE(core::InstanceGroup)

class InstanceItemDelegate final : public QStyledItemDelegate {
public:
    enum Status { Idle, Running, Launching, Crashed };

    static constexpr int StatusRole = Qt::UserRole + 1;
    static constexpr int ProgressRole = Qt::UserRole + 2;

    InstanceItemDelegate(QWidget *overlay, QObject *parent);

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;

private:
    QWidget *_overlay;

    [[nodiscard]] static Status status(const QModelIndex &index, const QWidget *view, int &progress);
    [[nodiscard]] static QColor statusColor(Status status);
    [[nodiscard]] int trailingRight(const QStyleOptionViewItem &option, int right) const;
    [[nodiscard]] static QIcon badgedIcon(const QStyleOptionViewItem &option, qreal ratio, Status status);
};

class InstanceListWidget final : public QTreeWidget {
    Q_OBJECT

    [[nodiscard]] static QStringList localFiles(const QDropEvent *event);

protected:
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dropEvent(QDropEvent *event) override;

signals:
    void signal_filesDropped(const QStringList &paths);
    void signal_itemsMoved();

public:
    using QTreeWidget::QTreeWidget;
    [[nodiscard]] DropIndicatorPosition indicatorPosition() const { return dropIndicatorPosition(); }
};

namespace Ui {
class InstancesViewWidget;
}

class InstancesViewWidget final : public TabWidget {
    Q_OBJECT

    std::string _selectedInstance;

    Ui::InstancesViewWidget *_ui = nullptr;

    QString _joinServerAddress;
    QString _joinRequiredVersion;
    QString _joinRequiredPVN;
    bool _joinMode = false;

    QString _pickServerAddress;
    QString _pickRequiredVersion;
    QString _pickRequiredPVN;
    bool _pickMode = false;

    Tooltip::Controller *_tooltipController;

    FlatButtonGroup *_buttonContainer;
    QPushButton *_addButton;
    QPushButton *_addGroupButton;
    QPushButton *_importButton;
    QPushButton *_openFolderButton;
    QPushButton *_editButton;
    QPushButton *_removeButton;

    QTimer *_launchAnimationTimer;

    void addToListView(const core::Instance &instance, const std::string &selected);
    [[nodiscard]] QIcon groupIcon(bool expanded) const;
    void addGroupToListView(const core::InstanceGroup &instanceGroup, const std::string &selected);

    void openEditMenu(const core::Instance &instanceData) const;

    bool eventFilter(QObject *source, QEvent *event) override;
    bool onMenuRequested(const QObject *source, QEvent *event);
    bool onInstanceMoved(const QObject *source, QEvent *event);

    bool onAddGroupClicked(const QAction *action);
    bool onImportClicked(const QAction *action);
    void onImportFinished(const core::ImportResult &result);
    bool onRenameGroupClicked(const QAction *action) const;
    bool onOpenFolderClicked(const QAction *action) const;
    void openInstanceFolder(const QTreeWidgetItem *item) const;
    bool onRenameInstanceClicked(const QAction *action) const;
    bool showRenameGroupDialog(QTreeWidgetItem *item) const;
    bool onEditClicked(const QAction *action);
    bool onRemoveInstanceClicked(const QAction *action);
    void showRemoveInstanceDialog(QTreeWidgetItem *item);
    bool onRemoveGroupClicked(const QAction *action) const;
    bool showRemoveGroupDialog(QTreeWidgetItem *item) const;

    void setActivated() override;

    [[nodiscard]] static QString translate(const std::string &key);

private slots:
    void showAddGroupDialog();
    void showImportDialog();
    void importInstances(QStringList files);
    void onListClicked();
    void onItemExpanded(QTreeWidgetItem *item);
    void onItemCollapsed(QTreeWidgetItem *item);
    void onJoinCancelClicked();
    void onAddButtonClicked();
    void onOpenFolderButtonClicked();
    void onEditButtonClicked();
    void onRemoveButtonClicked();
    void onItemClickedClearCrashed(QTreeWidgetItem *item);
    void onScrollRangeChanged();
    void updateButtonContainerPosition();
    void menuTrigger(QAction *action);
    void flushInstancesToDisk();
    void onInstanceAdded();
    void onInstanceClicked();
    void onGameStarted(const std::string &instancePath);
signals:
    void signal_instanceSelected();
    void signal_groupSelected(const std::string &uid);
    void signal_joinModeTriggered(const std::string &address);
    void signal_joinModeCanceled();
    void signal_instancePickedForServer(QString serverAddress, QString instancePath);
    void signal_pickModeCanceled();

public:
    explicit InstancesViewWidget(QWidget *parent = nullptr);
    ~InstancesViewWidget() override;
    void populate();
    void updateRunningIndicators();

    void resizeEvent(QResizeEvent *event) override;
    void changeEvent(QEvent *event) override;
    void enterJoinMode(const QString &serverAddress, const QString &requiredVersion, const QString &requiredPVN);
    void exitJoinMode();
    bool isInJoinMode() { return _joinMode; }
    void enterPickMode(const QString &serverAddress, const QString &requiredVersion, const QString &requiredPVN);
    void exitPickMode();

private:
    void onQuit() override;
};
