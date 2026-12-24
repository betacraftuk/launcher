#pragma once
#include <QFutureWatcher>
#include <QLabel>
#include <QWidget>

#include "MarkdownViewer.hpp"
#include "TabWidget.hpp"

class ChangelogWidget final : public TabWidget {
    Q_OBJECT

public:
    explicit ChangelogWidget(QWidget *parent = nullptr);
    void loadChangelog(const std::string &url);

private:
    MarkdownViewer *_changelog;
    QLabel *_loadingLabel;
    bool _changelogLoaded;
    QFutureWatcher<QString> _watcher;

    void fetchChangelog(const std::string &url);
    void onChangelogFetched(const QString &content);
};
