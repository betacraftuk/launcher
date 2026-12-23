#pragma once
#include <QStandardItemModel>
#include <QStyledItemDelegate>
#include <QTreeView>
#include <string>

#include "BaseInstanceWidget.hpp"
#include "instance/Instance.hpp"

namespace Ui {
class VersionSelectionWidget;
}

class VersionSelectionWidget final : public BaseInstanceWidget {
    Q_OBJECT
public:
    class VersionDelegate final : public QStyledItemDelegate {
    public:
        using QStyledItemDelegate::QStyledItemDelegate;
        void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
        QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;

    private:
        static QString suffixText(const QModelIndex &index);
        static int buildIndent(const QStyleOptionViewItem &option, const QModelIndex &index);
    };

    explicit VersionSelectionWidget(QWidget *parent = nullptr);
    ~VersionSelectionWidget() override;
    void setSelectedVersionId(const std::string &versionId);
    void filterByPVN(const std::string &pvn);
    void populateVersionList();
    void applyChanges(const std::shared_ptr<core::Instance> &instance);
    [[nodiscard]] QString currentVersionId() const;

private:
    enum VersionDataRole {
        VersionPhaseRole = Qt::UserRole + 10,
        VersionPvnRole,
        VersionIdRole,
        VersionSuffixRole,
        VersionNamesRole,
    };

    static constexpr int LatestColumn = 0;
    static constexpr int VersionColumn = 1;
    static constexpr int TypeColumn = 2;
    static constexpr int ReleaseDateColumn = 3;
    inline static const QString RecommendedVersionId = QStringLiteral("b1.7.3");

    void applyFilters(bool preferSelectedVersion = false);
    bool filterPhase(const QString &phase) const;
    bool filterType(const QString &type) const;
    bool filterSearch(const QStringList &names) const;
    bool isIndexVisible(const QModelIndex &index) const;
    void keyPressEvent(QKeyEvent *e) override;
signals:
    void signal_versionSelected(QString);
    void signal_versionSearched();
public slots:
    void onCurrentRowChanged(const QModelIndex &to, const QModelIndex &from);
    void onFilterChanged();
    void onReReleasesToggled(bool checked);

public:
    QStandardItemModel *_versionItemModel;
    QTreeView *_versionTreeView;

private:
    Ui::VersionSelectionWidget *_ui;

    std::string _selectedVersionId;
    std::string _pvnFilter;
    bool _populatingVersionList = false;
};
