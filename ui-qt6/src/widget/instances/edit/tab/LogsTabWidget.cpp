#include "LogsTabWidget.hpp"

#include <QClipboard>
#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfoList>
#include <QFont>
#include <QLocale>
#include <QRegularExpression>
#include <QScrollBar>
#include <QSyntaxHighlighter>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextStream>
#include <algorithm>

#include "../../../../game/GameRunner.hpp"
#include "../../../../i18n/i18n.hpp"
#include "../../../../theme/icons/Icons.hpp"
#include "ui_LogsTabWidget.h"

void LogsSyntaxHighlighter::setColorEnabled(const bool enabled) {
    if (_colorEnabled == enabled) {
        return;
    }

    _colorEnabled = enabled;
    rehighlight();
}

void LogsSyntaxHighlighter::setCompactTimeEnabled(const bool enabled) {
    if (_compactTimeEnabled == enabled) {
        return;
    }

    _compactTimeEnabled = enabled;
    rehighlight();
}

void LogsSyntaxHighlighter::highlightBlock(const QString &text) {
    if (!_colorEnabled) {
        if (!_compactTimeEnabled) {
            return;
        }
    } else {
        const auto severityColor = LogsTabWidget::getLogSeverityColor(text);
        if (!severityColor.isEmpty()) {
            QTextCharFormat lineFormat;
            lineFormat.setForeground(QColor(severityColor));
            setFormat(0, text.length(), lineFormat);
        }

        static const QRegularExpression tagRegex(R"(\[(?:[^\]\s]+|[^\]]*/(?:INFO|WARN|ERROR))\])");
        auto matches = tagRegex.globalMatch(text);
        while (matches.hasNext()) {
            const QRegularExpressionMatch match = matches.next();
            QTextCharFormat tagFormat;
            tagFormat.setForeground(QColor(0x57d3d8));
            setFormat(match.capturedStart(), match.capturedLength(), tagFormat);
        }
    }

    if (!_compactTimeEnabled) {
        return;
    }

    static const QRegularExpression compactTimeRegex(R"(^\d{2}:\d{2}(?: \d{2}/\d{2}(?:/\d{4})?)?)");
    const QRegularExpressionMatch match = compactTimeRegex.match(text);
    if (!match.hasMatch()) {
        return;
    }

    QTextCharFormat timeFormat;
    auto dimmedTime = QColor(0x8a8a8a);
    dimmedTime.setAlpha(190);
    timeFormat.setForeground(dimmedTime);
    setFormat(match.capturedStart(), match.capturedLength(), timeFormat);
}

LogsTabWidget::LogsTabWidget(QWidget *parent, const std::shared_ptr<core::Instance> &instance) :
    BaseInstanceWidget("edit.tab.logs", parent), _ui(new Ui::LogsTabWidget), _tooltipController(new Tooltip::Controller(this)),
    _instance(instance), _copyButton(new FlatButton("copy", this)), _refreshTimer(new QTimer(this)) {
    auto *form = new QWidget(this);
    setupForm(_ui, form);
    _layout->addWidget(form);

    _logTextPalette = _ui->logText->palette();
    _logHighlighter = new LogsSyntaxHighlighter(_ui->logText->document());

    populateLogsBox();

    _ui->optionsLayout->addWidget(_copyButton);

    _tooltipController->addLeftOfButton(_copyButton, translate("actions.copy"));
    connect(_ui->logsBox, SIGNAL(currentIndexChanged(int)), this, SLOT(onRefreshClicked()));
    connect(_copyButton, SIGNAL(clicked(bool)), this, SLOT(onCopyClicked()));
    connect(_ui->wrapCheckbox, SIGNAL(toggled(bool)), this, SLOT(onWrapToggled(bool)));
    connect(_ui->colorCheckbox, SIGNAL(toggled(bool)), this, SLOT(onColorToggled(bool)));
    connect(_ui->compactTimeCheckbox, SIGNAL(toggled(bool)), this, SLOT(onCompactTimeToggled(bool)));
    connect(_refreshTimer, SIGNAL(timeout()), this, SLOT(onRefreshClicked()));

    _refreshTimer->start(1000);
    loadSelectedLog();
}

LogsTabWidget::~LogsTabWidget() {
    delete _ui;
}

void LogsTabWidget::populateLogsBox() const {
    if (_instance == nullptr) {
        return;
    }

    _ui->logsBox->addItem(Icons::getIcon("rotate"), translate("current"), "current");

    const QDir instanceDir(QString::fromStdString(_instance->getDirectory()));
    const auto addLogsFromDir = [this, &instanceDir](const QDir &dir) {
        const QFileInfoList logFiles = dir.entryInfoList({"*.log"}, QDir::Files, QDir::Name);
        for (const QFileInfo &logFile : logFiles) {
            _ui->logsBox->addItem(instanceDir.relativeFilePath(logFile.absoluteFilePath()), logFile.absoluteFilePath());
        }
    };

    addLogsFromDir(instanceDir);

    if (const QDir logsDir(instanceDir.filePath("logs")); logsDir.exists()) {
        addLogsFromDir(logsDir);
    }
}

void LogsTabWidget::loadSelectedLog() const {
    const QString data = _ui->logsBox->currentData().toString();
    if (data.isEmpty()) {
        _ui->logText->clear();
        _ui->logText->setProperty("logsText", QString());
        return;
    }

    QScrollBar *scrollBar = _ui->logText->verticalScrollBar();
    const int oldValue = scrollBar->value();
    const bool wasAtBottom = oldValue >= scrollBar->maximum() - 1;

    if (data == "current") {
        if (_instance != nullptr && GameRunner::isInstanceRunning(_instance->getPath())) {
            _ui->logText->setPalette(_logTextPalette);
            const QString logText = GameRunner::getInstanceLiveLog(_instance->getPath());
            setLogContent(_ui->logText, logText, _ui->compactTimeCheckbox->isChecked());
        } else if (_instance != nullptr && !GameRunner::getInstanceLiveLog(_instance->getPath()).isEmpty()) {
            _ui->logText->setPalette(_logTextPalette);
            const QString logText = GameRunner::getInstanceLiveLog(_instance->getPath());
            setLogContent(_ui->logText, logText, _ui->compactTimeCheckbox->isChecked());
        } else {
            QPalette palette = _logTextPalette;
            palette.setColor(QPalette::Text, _logTextPalette.color(QPalette::Disabled, QPalette::Text));
            _ui->logText->setPalette(palette);
            _ui->logText->setPlainText(translate("not_running"));
            _ui->logText->setProperty("logsText", QString());
        }
    } else {
        QFile file(data);
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            _ui->logText->clear();
            _ui->logText->setProperty("logsText", QString());
            return;
        }

        QTextStream stream(&file);
        _ui->logText->setPalette(_logTextPalette);
        const QString logText = stream.readAll();
        setLogContent(_ui->logText, logText, _ui->compactTimeCheckbox->isChecked());
    }

    if (wasAtBottom) {
        scrollBar->setValue(scrollBar->maximum());
    } else {
        scrollBar->setValue(oldValue);
    }
}

void LogsTabWidget::onRefreshClicked() const {
    loadSelectedLog();
}

void LogsTabWidget::onCopyClicked() const {
    const QString originalText = _ui->logText->property("logsText").toString();
    QApplication::clipboard()->setText(originalText.isEmpty() ? _ui->logText->toPlainText() : originalText);
}

void LogsTabWidget::onWrapToggled(const bool checked) const {
    _ui->logText->setLineWrapMode(checked ? QTextEdit::WidgetWidth : QTextEdit::NoWrap);
    loadSelectedLog();
}

void LogsTabWidget::onColorToggled(const bool checked) const {
    _logHighlighter->setColorEnabled(checked);
}

void LogsTabWidget::onCompactTimeToggled(const bool checked) const {
    _logHighlighter->setCompactTimeEnabled(checked);
    if (!checked) {
        _tooltipController->hideAll();
    }
    setLogContent(_ui->logText, _ui->logText->property("logsText").toString(), checked);
}

QString LogsTabWidget::getLogSeverityColor(const QString &line) {
    if (line.startsWith("[Launcher]")) {
        return "#6bffc8";
    }
    if (line.contains("error", Qt::CaseInsensitive) || line.contains("severe", Qt::CaseInsensitive) ||
        line.contains("fatal", Qt::CaseInsensitive) || line.contains("Exception", Qt::CaseSensitive) || line.startsWith("\tat ")) {
        return "#ff6b6b";
    }
    if (line.contains("warn", Qt::CaseInsensitive)) {
        return "#f7b955";
    }
    if (line.contains("debug", Qt::CaseInsensitive) || line.contains("trace", Qt::CaseInsensitive) ||
        line.contains("fine", Qt::CaseInsensitive)) {
        return "#9e6bff";
    }
    return {};
}

QString LogsTabWidget::getJavaLoggerText(const QString &text) {
    static const QRegularExpression javaLoggerRegex(
        R"(^([A-Z][a-z]{2} \d{1,2}, \d{4} \d{1,2}:\d{2}:\d{2} [AP]M) (\S+)(?: \S+)?\r?\n(SEVERE|WARNING|INFO|CONFIG|FINE|FINER|FINEST): )",
        QRegularExpression::MultilineOption
    );
    QString result;
    int offset = 0;

    auto matches = javaLoggerRegex.globalMatch(text);
    while (matches.hasNext()) {
        const auto match = matches.next();
        const QDateTime dateTime = QLocale::c().toDateTime(match.captured(1), "MMM d, yyyy h:mm:ss AP");
        if (!dateTime.isValid()) {
            continue;
        }

        const QString source = match.captured(2);
        result += text.mid(offset, match.capturedStart() - offset);
        result += dateTime.toString("yyyy-MM-dd HH:mm:ss") + " [" + source.mid(source.lastIndexOf('.') + 1) + "/" + match.captured(3) + "] ";
        offset = match.capturedEnd();
    }
    result += text.mid(offset);
    return result;
}

QString LogsTabWidget::getCompactLogText(const QString &rawText) {
    const QString text = getJavaLoggerText(rawText);
    static const QRegularExpression timestampRegex(R"(^(\[(\d{2}):(\d{2})(?::\d{2})?\]|(\d{4})-(\d{2})-(\d{2})[ T](\d{2}):(\d{2})(?::\d{2})?))", QRegularExpression::MultilineOption);
    const QDate today = QDate::currentDate();
    QString result;
    int offset = 0;

    auto matches = timestampRegex.globalMatch(text);
    while (matches.hasNext()) {
        const auto match = matches.next();
        result += text.mid(offset, match.capturedStart() - offset);
        if (!match.captured(2).isEmpty()) {
            result += match.captured(2) + ":" + match.captured(3);
        } else {
            const QDate date(match.captured(4).toInt(), match.captured(5).toInt(), match.captured(6).toInt());
            result += match.captured(7) + ":" + match.captured(8);
            if (date.isValid() && date != today) {
                result += " " + date.toString(date.year() == today.year() ? "dd/MM" : "dd/MM/yyyy");
            }
        }
        offset = match.capturedEnd();
    }
    result += text.mid(offset);
    return result;
}

void LogsTabWidget::setLogContent(QTextBrowser *logText, const QString &text, const bool compactTimeEnabled) {
    const QString previousText = logText->property("logsText").toString();
    const QString compactTimeDate = QDate::currentDate().toString(Qt::ISODate);
    if (previousText == text && logText->property("compactTimeEnabled").toBool() == compactTimeEnabled &&
        logText->property("compactTimeDate").toString() == compactTimeDate) {
        return;
    }

    const QTextCursor currentCursor = logText->textCursor();
    const int anchor = currentCursor.anchor();
    const int position = currentCursor.position();

    logText->setPlainText(compactTimeEnabled ? getCompactLogText(text) : text);
    logText->setProperty("logsText", text);
    logText->setProperty("compactTimeEnabled", compactTimeEnabled);
    logText->setProperty("compactTimeDate", compactTimeDate);

    QTextCursor restoredCursor = logText->textCursor();
    const int maxPosition = logText->document()->characterCount() - 1;
    restoredCursor.setPosition(std::min(anchor, maxPosition));
    restoredCursor.setPosition(std::min(position, maxPosition), anchor == position ? QTextCursor::MoveAnchor : QTextCursor::KeepAnchor);
    logText->setTextCursor(restoredCursor);
}
