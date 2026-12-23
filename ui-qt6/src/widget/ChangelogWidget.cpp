#include "ChangelogWidget.hpp"

#include <QStackedLayout>
#include <QVBoxLayout>
#include <qtconcurrentrun.h>

#include "../i18n/i18n.hpp"
#include "network/Http.hpp"

ChangelogWidget::ChangelogWidget(QWidget *parent) :
    TabWidget(parent), _changelog{new QTextEdit(this)}, _loadingLabel{new QLabel(i18n::translate("status.loading"), this)},
    _changelogLoaded{false} {
    _changelog->setReadOnly(true);
    _changelog->setStyleSheet(".QTextEdit { background-image: url(':/assets/stone.png'); color: #e0d0d0; font-size: 15px; }");
    _changelog->viewport()->setCursor(Qt::ArrowCursor);

    _loadingLabel->setAlignment(Qt::AlignCenter);
    _loadingLabel->setStyleSheet("color: #e0d0d0; font-size: 18px; background: transparent;");

    auto *stackedLayout = new QStackedLayout();
    stackedLayout->addWidget(_changelog);
    stackedLayout->addWidget(_loadingLabel);
    stackedLayout->setStackingMode(QStackedLayout::StackAll);

    _loadingLabel->raise();

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->setSpacing(4);
    layout->addLayout(stackedLayout);
    setLayout(layout);

    connect(&_watcher, &QFutureWatcher<QString>::finished, this, [this]() { onChangelogFetched(_watcher.result()); });
}

void ChangelogWidget::loadChangelog(const std::string &url) {
    if (!_changelogLoaded) {
        fetchChangelog(url);
    }
}

void ChangelogWidget::fetchChangelog(const std::string &url) {
    if (_watcher.isRunning()) {
        return;
    }

    _loadingLabel->setText(i18n::translate("status.loading"));
    _loadingLabel->setVisible(true);

    const QFuture<QString> future = QtConcurrent::run([url] {
        const core::Http::Result result = core::Http::get(url);
        return result.ok() ? QString::fromStdString(result.body) : QString();
    });
    _watcher.setFuture(future);
}

void ChangelogWidget::onChangelogFetched(const QString &content) {
    if (content.isNull()) {
        _loadingLabel->setText(i18n::translate("status.changelog_failed"));
        return;
    }

    _changelog->setMarkdown(content);
    _loadingLabel->setVisible(false);
    _changelogLoaded = true;
}
