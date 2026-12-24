#pragma once

#include <QTextBrowser>
#include <QUrl>

class MarkdownViewer : public QTextBrowser {
    Q_OBJECT

public:
    explicit MarkdownViewer(QWidget *parent = nullptr);

    void setMarkdownContent(const QString &markdown);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    enum class AlertType {
        None = 0,
        Note,
        Tip,
        Important,
        Warning,
        Caution,
    };

    static constexpr int BulletDepthProperty = QTextFormat::UserProperty + 1;
    static constexpr int AlertTypeProperty = QTextFormat::UserProperty + 2;
    static constexpr int AlertTitleProperty = QTextFormat::UserProperty + 3;

    void onAnchorClicked(const QUrl &url);
    void loadSegmentedMarkdown(const QString &markdown);
    void applyStyle();
    void styleAlertSegment(QTextDocument &doc, AlertType type);
    static bool isCodeBlock(const QTextBlock &block);
    static int listDepth(const QTextBlock &block);
    static AlertType matchAlert(const QString &text, int *markerLength);
    static QString alertTitle(AlertType type);
    static QString alertIcon(AlertType type);
    static QColor alertColor(AlertType type, bool dark);
};
