#pragma once

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QHBoxLayout>
#include <QLabel>
#include <QPalette>
#include <QString>
#include <QSyntaxHighlighter>
#include <QTextBrowser>
#include <QTimer>

#include "../../../FlatButton.hpp"
#include "../../../Tooltip.hpp"
#include "../../BaseInstanceWidget.hpp"
#include "instance/Instance.hpp"

class LogsSyntaxHighlighter final : public QSyntaxHighlighter {
public:
    explicit LogsSyntaxHighlighter(QTextDocument *parent) : QSyntaxHighlighter(parent) {}
    void setColorEnabled(bool enabled);
    void setCompactTimeEnabled(bool enabled);

protected:
    void highlightBlock(const QString &text) override;

private:
    bool _colorEnabled = true;
    bool _compactTimeEnabled = true;
};

namespace Ui {
class LogsTabWidget;
}

class LogsTabWidget final : public BaseInstanceWidget {
    Q_OBJECT
public:
    explicit LogsTabWidget(QWidget *parent = nullptr, const std::shared_ptr<core::Instance> &instance = nullptr);
    ~LogsTabWidget() override;

private:
    friend class LogsSyntaxHighlighter;

    Ui::LogsTabWidget *_ui;

    Tooltip::Controller *_tooltipController;

    std::shared_ptr<core::Instance> _instance;

    FlatButton *_copyButton;

    QTimer *_refreshTimer;
    QPalette _logTextPalette;
    LogsSyntaxHighlighter *_logHighlighter;

    static QString getLogSeverityColor(const QString &line);
    static QString getJavaLoggerText(const QString &text);
    static QString getCompactLogText(const QString &rawText);
    static void setLogContent(QTextBrowser *logText, const QString &text, bool compactTimeEnabled);

    void populateLogsBox() const;
    void loadSelectedLog() const;
private slots:
    void onRefreshClicked() const;
    void onCopyClicked() const;
    void onWrapToggled(bool checked) const;
    void onColorToggled(bool checked) const;
    void onCompactTimeToggled(bool checked) const;
};
