#include "MarkdownViewer.hpp"

#include <QAbstractTextDocumentLayout>
#include <QDesktopServices>
#include <QFontMetricsF>
#include <QPainter>
#include <QScrollBar>
#include <QSet>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextDocumentFragment>
#include <QTextLine>
#include <QTextList>
#include <QTextListFormat>
#include <QVector>

#include "../theme/icons/Icons.hpp"

MarkdownViewer::MarkdownViewer(QWidget *parent) : QTextBrowser(parent) {
    setReadOnly(true);
    setOpenLinks(false);
    setFrameShape(QFrame::NoFrame);
    viewport()->setCursor(Qt::ArrowCursor);

    QFont baseFont = font();
    baseFont.setPixelSize(14);
    setFont(baseFont);

    document()->setDefaultFont(baseFont);
    document()->setDocumentMargin(22);
    document()->setIndentWidth(28);

    connect(this, &QTextBrowser::anchorClicked, this, &MarkdownViewer::onAnchorClicked);
}

void MarkdownViewer::onAnchorClicked(const QUrl &url) {
    const QString scheme = url.scheme().toLower();
    if (scheme == QStringLiteral("http") || scheme == QStringLiteral("https")) {
        QDesktopServices::openUrl(url);
    }
}

void MarkdownViewer::setMarkdownContent(const QString &markdown) {
    loadSegmentedMarkdown(markdown);
    applyStyle();

    QTextCursor start(document());
    start.movePosition(QTextCursor::Start);
    setTextCursor(start);
    verticalScrollBar()->setValue(0);
    viewport()->update();
}

bool MarkdownViewer::isCodeBlock(const QTextBlock &block) {
    const QTextBlockFormat fmt = block.blockFormat();
    return fmt.hasProperty(QTextFormat::BlockCodeFence) || fmt.hasProperty(QTextFormat::BlockCodeLanguage);
}

int MarkdownViewer::listDepth(const QTextBlock &block) {
    QTextList *list = block.textList();
    if (!list) {
        return 0;
    }

    return qMax(1, list->format().indent());
}

MarkdownViewer::AlertType MarkdownViewer::matchAlert(const QString &text, int *markerLength) {
    struct Entry {
        const char *tag;
        AlertType type;
    };

    static constexpr Entry entries[] = {
        {"[!NOTE]", AlertType::Note},
        {"[!TIP]", AlertType::Tip},
        {"[!IMPORTANT]", AlertType::Important},
        {"[!WARNING]", AlertType::Warning},
        {"[!CAUTION]", AlertType::Caution},
    };

    for (const auto &entry : entries) {
        const QString tag = QString::fromLatin1(entry.tag);
        if (!text.startsWith(tag, Qt::CaseInsensitive)) {
            continue;
        }

        const int len = tag.length();
        if (text.length() == len || text[len].isSpace() || text[len] == QChar::LineSeparator) {
            if (markerLength) {
                *markerLength = len;
            }
            return entry.type;
        }
    }

    return AlertType::None;
}

QString MarkdownViewer::alertTitle(AlertType type) {
    switch (type) {
        case AlertType::Note:
            return QStringLiteral("Note");
        case AlertType::Tip:
            return QStringLiteral("Tip");
        case AlertType::Important:
            return QStringLiteral("Important");
        case AlertType::Warning:
            return QStringLiteral("Warning");
        case AlertType::Caution:
            return QStringLiteral("Caution");
        default:
            return {};
    }
}

QString MarkdownViewer::alertIcon(AlertType type) {
    switch (type) {
        case AlertType::Note:
        case AlertType::Important:
            return QStringLiteral("circle-info");
        case AlertType::Tip:
            return QStringLiteral("star");
        case AlertType::Warning:
        case AlertType::Caution:
            return QStringLiteral("triangle-exclamation");
        default:
            return {};
    }
}

QColor MarkdownViewer::alertColor(AlertType type, bool dark) {
    switch (type) {
        case AlertType::Note:
            return dark ? QColor(0x44, 0x93, 0xF8) : QColor(0x09, 0x69, 0xDA);
        case AlertType::Tip:
            return dark ? QColor(0x3F, 0xB9, 0x50) : QColor(0x1A, 0x7F, 0x37);
        case AlertType::Important:
            return dark ? QColor(0xAB, 0x7D, 0xF8) : QColor(0x82, 0x50, 0xDF);
        case AlertType::Warning:
            return dark ? QColor(0xD2, 0x99, 0x22) : QColor(0x9A, 0x67, 0x00);
        case AlertType::Caution:
            return dark ? QColor(0xF8, 0x51, 0x49) : QColor(0xCF, 0x22, 0x2E);
        default:
            return {};
    }
}

void MarkdownViewer::styleAlertSegment(QTextDocument &doc, AlertType type) {
    QTextCursor cursor(&doc);
    cursor.beginEditBlock();

    QTextBlock first = doc.begin();
    if (first.isValid()) {
        const QString text = first.text();
        int markerLen = 0;

        if (matchAlert(text, &markerLen) == type) {
            int endOffset = markerLen;
            while (endOffset < text.length() && (text[endOffset] == ' ' || text[endOffset] == '\t' || text[endOffset] == QChar::LineSeparator)) {
                ++endOffset;
            }

            const bool hasBodyInSameBlock = (endOffset < text.length());

            cursor.setPosition(first.position());
            cursor.setPosition(first.position() + endOffset, QTextCursor::KeepAnchor);
            cursor.insertText(alertTitle(type));

            QTextBlockFormat titleFmt = first.blockFormat();
            titleFmt.setProperty(QTextFormat::BlockQuoteLevel, 1);
            titleFmt.setProperty(AlertTypeProperty, static_cast<int>(type));
            titleFmt.setProperty(AlertTitleProperty, true);
            cursor.setBlockFormat(titleFmt);

            if (hasBodyInSameBlock) {
                QTextBlockFormat bodyFmt = first.blockFormat();
                bodyFmt.setProperty(QTextFormat::BlockQuoteLevel, 1);
                bodyFmt.setProperty(AlertTypeProperty, static_cast<int>(type));
                bodyFmt.setProperty(AlertTitleProperty, false);
                cursor.insertBlock(bodyFmt);
            }
        }
    }

    QTextBlock block = doc.begin();
    while (block.isValid()) {
        QTextBlockFormat fmt = block.blockFormat();
        if (!fmt.boolProperty(AlertTitleProperty)) {
            const int quoteLevel = fmt.intProperty(QTextFormat::BlockQuoteLevel);
            if (quoteLevel < 1) {
                fmt.setProperty(QTextFormat::BlockQuoteLevel, 1);
            }

            if (fmt.intProperty(QTextFormat::BlockQuoteLevel) == 1) {
                fmt.setProperty(AlertTypeProperty, static_cast<int>(type));
            } else {
                fmt.clearProperty(AlertTypeProperty);
            }

            cursor.setPosition(block.position());
            cursor.setBlockFormat(fmt);
        }

        block = block.next();
    }

    cursor.endEditBlock();
}

void MarkdownViewer::loadSegmentedMarkdown(const QString &markdown) {
    struct Segment {
        QString text;
        AlertType alert = AlertType::None;
    };

    const QStringList lines = markdown.split('\n');
    QVector<Segment> segments;
    QStringList current;
    bool inFence = false;
    QChar fenceChar;
    int fenceLen = 0;
    bool inQuote = false;
    AlertType currentQuoteAlert = AlertType::None;

    const auto flushSegment = [&]() {
        if (current.isEmpty()) {
            return;
        }

        const QString joined = current.join('\n');
        if (!joined.trimmed().isEmpty()) {
            segments.push_back({joined, inQuote ? currentQuoteAlert : AlertType::None});
        }

        current.clear();
    };

    for (const QString &rawLine : lines) {
        const QString trimmed = rawLine.trimmed();

        if (!inQuote && (trimmed.startsWith(QStringLiteral("```")) || trimmed.startsWith(QStringLiteral("~~~")))) {
            const QChar ch = trimmed[0];
            int count = 0;
            while (count < trimmed.length() && trimmed[count] == ch) {
                ++count;
            }

            if (!inFence) {
                inFence = true;
                fenceChar = ch;
                fenceLen = count;
            } else if (ch == fenceChar && count >= fenceLen) {
                inFence = false;
            }
        }

        const bool isQuoteLine = !inFence && trimmed.startsWith('>');

        if (isQuoteLine && !inQuote) {
            flushSegment();
            inQuote = true;

            QString content = trimmed.mid(1);
            if (content.startsWith(' ')) {
                content = content.mid(1);
            }

            currentQuoteAlert = matchAlert(content, nullptr);
            current.append(rawLine);
            continue;
        }

        if (!isQuoteLine && inQuote) {
            flushSegment();
            inQuote = false;
            currentQuoteAlert = AlertType::None;
        }

        current.append(rawLine);
    }

    flushSegment();

    if (segments.size() <= 1 && (segments.isEmpty() || segments[0].alert == AlertType::None)) {
        document()->setMarkdown(markdown, QTextDocument::MarkdownDialectGitHub);
        return;
    }

    document()->clear();
    QTextCursor dest(document());
    dest.beginEditBlock();

    for (int i = 0; i < segments.size(); ++i) {
        QTextDocument temp;
        temp.setDefaultFont(document()->defaultFont());
        temp.setMarkdown(segments[i].text, QTextDocument::MarkdownDialectGitHub);

        if (segments[i].alert != AlertType::None) {
            styleAlertSegment(temp, segments[i].alert);
        }

        if (i > 0) {
            dest.insertBlock(temp.begin().blockFormat());
        } else {
            dest.setBlockFormat(temp.begin().blockFormat());
        }

        dest.insertFragment(QTextDocumentFragment(&temp));
    }

    dest.endEditBlock();
}

void MarkdownViewer::applyStyle() {
    const QColor baseText = palette().color(QPalette::Text);
    const bool dark = baseText.lightness() > 128;
    const QColor inlineCodeBg = dark ? QColor(110, 118, 129, 95) : QColor(175, 184, 193, 60);

    const QFont baseFont = document()->defaultFont();
    const int basePx = baseFont.pixelSize() > 0 ? baseFont.pixelSize() : 14;

    QFont monoFont(QStringLiteral("JetBrains Mono NL"));
    monoFont.setStyleHint(QFont::Monospace);

    QTextCursor cursor(document());
    cursor.beginEditBlock();

    QSet<QTextList *> customMarkerLists;
    QSet<QTextList *> styledLists;
    QTextBlock block = document()->begin();

    while (block.isValid()) {
        QTextBlockFormat blockFmt = block.blockFormat();
        const int heading = blockFmt.headingLevel();
        const bool codeBlock = isCodeBlock(block);
        const int quoteLevel = blockFmt.intProperty(QTextFormat::BlockQuoteLevel);
        const auto marker = blockFmt.marker();
        QTextList *list = block.textList();
        const bool isFirst = (block == document()->begin());
        const QTextBlock prev = block.previous();
        const QTextBlock next = block.next();

        int blockPx = basePx;
        QFont::Weight blockWeight = QFont::Normal;

        blockFmt.clearProperty(BulletDepthProperty);

        if (quoteLevel > 0) {
            const auto alert = static_cast<AlertType>(blockFmt.intProperty(AlertTypeProperty));
            const bool isAlertTitle = blockFmt.boolProperty(AlertTitleProperty);

            if (alert != AlertType::None && isAlertTitle) {
                blockWeight = QFont::DemiBold;
                blockFmt.setLeftMargin(16 * quoteLevel + 22);
                blockFmt.setTopMargin(0);
                blockFmt.setBottomMargin(4);
                blockFmt.setLineHeight(135, QTextBlockFormat::ProportionalHeight);
            } else {
                blockFmt.setLeftMargin(16 * quoteLevel);
                blockFmt.setTopMargin(0);
                blockFmt.setBottomMargin(10);
                blockFmt.setLineHeight(145, QTextBlockFormat::ProportionalHeight);
            }
        } else {
            blockFmt.setLeftMargin(0);
            blockFmt.setTopMargin(0);
            blockFmt.setBottomMargin(10);
            blockFmt.setLineHeight(145, QTextBlockFormat::ProportionalHeight);
        }

        if (heading > 0) {
            blockWeight = QFont::DemiBold;

            switch (heading) {
                case 1:
                    blockPx = basePx * 2;
                    blockFmt.setTopMargin(isFirst || quoteLevel > 0 ? 0 : 24);
                    blockFmt.setBottomMargin(16);
                    break;
                case 2:
                    blockPx = qRound(basePx * 1.45);
                    blockFmt.setTopMargin(isFirst || quoteLevel > 0 ? 0 : 22);
                    blockFmt.setBottomMargin(14);
                    break;
                case 3:
                    blockPx = qRound(basePx * 1.2);
                    blockFmt.setTopMargin(isFirst || quoteLevel > 0 ? 0 : 18);
                    blockFmt.setBottomMargin(8);
                    break;
                case 4:
                    blockPx = basePx;
                    blockFmt.setTopMargin(isFirst || quoteLevel > 0 ? 0 : 14);
                    blockFmt.setBottomMargin(6);
                    break;
                case 5:
                    blockPx = qMax(11, qRound(basePx * 0.9));
                    blockFmt.setTopMargin(isFirst || quoteLevel > 0 ? 0 : 12);
                    blockFmt.setBottomMargin(4);
                    break;
                default:
                    blockPx = qMax(11, qRound(basePx * 0.85));
                    blockFmt.setTopMargin(isFirst || quoteLevel > 0 ? 0 : 12);
                    blockFmt.setBottomMargin(4);
                    break;
            }

            blockFmt.setLineHeight(125, QTextBlockFormat::ProportionalHeight);
        } else if (codeBlock) {
            const bool startsRun = !prev.isValid() || !isCodeBlock(prev);
            const bool endsRun = !next.isValid() || !isCodeBlock(next);

            blockPx = qMax(11, basePx - 1);
            blockFmt.setLeftMargin((quoteLevel > 0 ? 16 * quoteLevel : 0) + 14);
            blockFmt.setRightMargin(14);
            blockFmt.setTopMargin(startsRun ? 10 : 0);
            blockFmt.setBottomMargin(endsRun ? 12 : 0);
            blockFmt.setLineHeight(140, QTextBlockFormat::ProportionalHeight);
        } else if (list) {
            const int depth = listDepth(block);
            const bool nextIsList = next.isValid() && next.textList() != nullptr;

            blockFmt.setTopMargin(0);
            blockFmt.setBottomMargin(nextIsList ? 4 : 10);
            blockFmt.setLineHeight(145, QTextBlockFormat::ProportionalHeight);

            if (!styledLists.contains(list)) {
                styledLists.insert(list);
                QTextListFormat listFmt = list->format();
                const auto style = listFmt.style();

                if (style == QTextListFormat::ListDisc || style == QTextListFormat::ListCircle || style == QTextListFormat::ListSquare) {
                    customMarkerLists.insert(list);
                    listFmt.setStyle(QTextListFormat::ListStyleUndefined);
                }

                listFmt.setIndent(depth);
                list->setFormat(listFmt);
            }

            if (customMarkerLists.contains(list) && marker == QTextBlockFormat::MarkerType::NoMarker) {
                blockFmt.setProperty(BulletDepthProperty, depth);
            }
        }

        cursor.setPosition(block.position());
        cursor.setBlockFormat(blockFmt);

        for (auto it = block.begin(); !it.atEnd(); ++it) {
            const QTextFragment fragment = it.fragment();
            if (!fragment.isValid()) {
                continue;
            }

            QTextCharFormat charFmt = fragment.charFormat();
            const bool isInlineCode = !codeBlock && charFmt.fontFixedPitch();
            const bool wasStrike = charFmt.fontStrikeOut();
            const bool wasItalic = charFmt.fontItalic();
            const auto existingWeight = static_cast<QFont::Weight>(charFmt.fontWeight());
            const auto finalWeight = (existingWeight > QFont::Normal)
                ? existingWeight
                : blockWeight;

            if (codeBlock || isInlineCode) {
                charFmt.setFontFamilies({monoFont.family()});
                QFont f = charFmt.font();
                f.setPixelSize(isInlineCode ? qMax(11, blockPx - 1) : blockPx);
                f.setWeight(finalWeight);
                f.setItalic(wasItalic);
                f.setStrikeOut(wasStrike);
                charFmt.setFont(f);

                if (isInlineCode) {
                    charFmt.setBackground(inlineCodeBg);
                }
            } else {
                charFmt.setFontFamilies(baseFont.families().isEmpty() ? QStringList{baseFont.family()} : baseFont.families());
                QFont f = charFmt.font();
                f.setPixelSize(blockPx);
                f.setWeight(finalWeight);
                f.setItalic(wasItalic);
                f.setStrikeOut(wasStrike);
                charFmt.setFont(f);
            }

            if (quoteLevel > 0 && blockFmt.boolProperty(AlertTitleProperty)) {
                const auto alert = static_cast<AlertType>(blockFmt.intProperty(AlertTypeProperty));
                charFmt.setForeground(alertColor(alert, dark));
            }

            cursor.setPosition(fragment.position());
            cursor.setPosition(fragment.position() + fragment.length(), QTextCursor::KeepAnchor);
            cursor.setCharFormat(charFmt);
        }

        block = block.next();
    }

    cursor.endEditBlock();
}

void MarkdownViewer::paintEvent(QPaintEvent *event) {
    const QColor textColor = palette().color(QPalette::Text);
    const bool dark = textColor.lightness() > 128;
    const QColor dividerColor = dark ? QColor(255, 255, 255, 42) : QColor(0, 0, 0, 38);
    const QColor codeBlockBg = dark ? QColor(22, 27, 34, 210) : QColor(246, 248, 250);
    const QColor codeBlockBorder = dark ? QColor(255, 255, 255, 38) : QColor(208, 215, 222);
    const QColor blockquoteBar = dark ? QColor(255, 255, 255, 72) : QColor(208, 215, 222);
    const QColor checkboxBorder = dark ? QColor(255, 255, 255, 110) : QColor(0, 0, 0, 95);
    const QColor checkboxFill = dark ? QColor(0x44, 0x93, 0xF8) : QColor(0x09, 0x69, 0xDA);

    const int scrollX = horizontalScrollBar()->value();
    const int scrollY = verticalScrollBar()->value();
    const qreal docMargin = document()->documentMargin();
    const qreal contentLeft = docMargin;
    const qreal contentRight = viewport()->width() - docMargin;
    const auto *layout = document()->documentLayout();

    {
        QPainter painter(viewport());
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.translate(-scrollX, -scrollY);

        QTextBlock block = document()->begin();
        while (block.isValid()) {
            if (isCodeBlock(block)) {
                const int quoteLevel = block.blockFormat().intProperty(QTextFormat::BlockQuoteLevel);
                const qreal left = contentLeft + (quoteLevel > 0 ? 16 * quoteLevel : 0);
                QRectF runRect = layout->blockBoundingRect(block);
                QTextBlock next = block.next();
                while (next.isValid() && isCodeBlock(next)) {
                    runRect = runRect.united(layout->blockBoundingRect(next));
                    next = next.next();
                }

                const qreal boxRight = qMax(contentRight, runRect.right() + 14.0);
                const QRectF bgRect(left, runRect.top() - 6, boxRight - left, runRect.height() + 12);
                painter.setBrush(codeBlockBg);
                painter.setPen(QPen(codeBlockBorder, 1.0));
                painter.drawRoundedRect(bgRect, 6.0, 6.0);

                block = next;
                continue;
            }

            block = block.next();
        }
    }

    QTextBrowser::paintEvent(event);

    {
        QPainter painter(viewport());
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.translate(-scrollX, -scrollY);

        QTextBlock block = document()->begin();
        while (block.isValid()) {
            const QTextBlockFormat fmt = block.blockFormat();
            const int heading = fmt.headingLevel();
            const int quoteLevel = fmt.intProperty(QTextFormat::BlockQuoteLevel);
            const int bulletDepth = fmt.intProperty(BulletDepthProperty);
            const auto marker = fmt.marker();

            if (heading == 1 || heading == 2) {
                const QRectF rect = layout->blockBoundingRect(block);
                const qreal y = qRound(rect.bottom() + 4) + 0.5;
                const qreal lineLeft = contentLeft + fmt.leftMargin();
                painter.setPen(QPen(dividerColor, 1.0));
                painter.drawLine(QPointF(lineLeft, y), QPointF(contentRight, y));
            }

            if (quoteLevel > 0) {
                const QRectF rect = layout->blockBoundingRect(block);
                const auto alert = static_cast<AlertType>(fmt.intProperty(AlertTypeProperty));
                const QColor barColor = (alert != AlertType::None)
                    ? alertColor(alert, dark)
                    : blockquoteBar;

                const QTextBlock prev = block.previous();
                const bool sameAsPrev = prev.isValid()
                    && prev.blockFormat().intProperty(QTextFormat::BlockQuoteLevel) == quoteLevel
                    && static_cast<AlertType>(prev.blockFormat().intProperty(AlertTypeProperty)) == alert
                    && !fmt.boolProperty(AlertTitleProperty);

                qreal top = rect.top();
                if (sameAsPrev) {
                    top = layout->blockBoundingRect(prev).bottom();
                }

                painter.setPen(Qt::NoPen);
                painter.setBrush(barColor);
                for (int level = 1; level <= quoteLevel; ++level) {
                    const qreal x = contentLeft + (level - 1) * 16.0;
                    painter.drawRect(QRectF(x, top, 3.0, rect.bottom() - top));
                }

                if (alert != AlertType::None && fmt.boolProperty(AlertTitleProperty) && block.layout() && block.layout()->lineCount() > 0) {
                    const QTextLine line = block.layout()->lineAt(0);
                    const qreal baselineY = rect.top() + line.y() + line.ascent();

                    QFont titleFont = block.charFormat().font();
                    if (auto it = block.begin(); !it.atEnd()) {
                        titleFont = it.fragment().charFormat().font();
                    }

                    const QFontMetricsF fm(titleFont);
                    const qreal centerY = baselineY - fm.capHeight() * 0.48;
                    const qreal iconSize = 14.0;
                    const qreal iconX = contentLeft + (quoteLevel - 1) * 16.0 + 16.0;
                    const QPixmap pix = Icons::getIcon(alertIcon(alert), barColor).pixmap(qRound(iconSize), qRound(iconSize));
                    painter.drawPixmap(QPointF(iconX, centerY - iconSize * 0.5), pix);
                }
            }

            if (bulletDepth > 0 && block.layout() && block.layout()->lineCount() > 0) {
                const QRectF rect = layout->blockBoundingRect(block);
                const QTextLine line = block.layout()->lineAt(0);
                const qreal baselineY = rect.top() + line.y() + line.ascent();

                QFont blockFont = block.charFormat().font();
                if (auto it = block.begin(); !it.atEnd()) {
                    blockFont = it.fragment().charFormat().font();
                }

                const QFontMetricsF fm(blockFont);
                const qreal centerY = baselineY - fm.capHeight() * 0.42;
                const qreal textLeft = contentLeft + fmt.leftMargin() + bulletDepth * document()->indentWidth();
                const qreal dotX = textLeft - 11.0;

                if (bulletDepth == 1) {
                    painter.setPen(Qt::NoPen);
                    painter.setBrush(textColor);
                    painter.drawEllipse(QPointF(dotX, centerY), 2.3, 2.3);
                } else if (bulletDepth == 2) {
                    painter.setPen(QPen(textColor, 1.2));
                    painter.setBrush(Qt::NoBrush);
                    painter.drawEllipse(QPointF(dotX, centerY), 2.3, 2.3);
                } else {
                    painter.setPen(Qt::NoPen);
                    painter.setBrush(textColor);
                    painter.drawRect(QRectF(dotX - 2.0, centerY - 2.0, 4.0, 4.0));
                }
            } else if ((marker == QTextBlockFormat::MarkerType::Unchecked || marker == QTextBlockFormat::MarkerType::Checked) && block.textList() && block.layout() && block.layout()->lineCount() > 0) {
                const QRectF rect = layout->blockBoundingRect(block);
                const QTextLine line = block.layout()->lineAt(0);
                const qreal baselineY = rect.top() + line.y() + line.ascent();

                QFont blockFont = block.charFormat().font();
                if (auto it = block.begin(); !it.atEnd()) {
                    blockFont = it.fragment().charFormat().font();
                }

                const QFontMetricsF fm(blockFont);
                const qreal centerY = baselineY - fm.capHeight() * 0.45;
                const int depth = listDepth(block);
                const qreal textLeft = contentLeft + fmt.leftMargin() + depth * document()->indentWidth();
                const qreal size = 12.0;
                const QRectF box(textLeft - size - 7.0, centerY - size * 0.5, size, size);

                if (marker == QTextBlockFormat::MarkerType::Checked) {
                    painter.setPen(Qt::NoPen);
                    painter.setBrush(checkboxFill);
                    painter.drawRoundedRect(box, 2.5, 2.5);

                    painter.setPen(QPen(Qt::white, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                    painter.drawLine(QPointF(box.left() + 2.8, box.center().y() + 0.2), QPointF(box.left() + 5.0, box.bottom() - 3.0));
                    painter.drawLine(QPointF(box.left() + 5.0, box.bottom() - 3.0), QPointF(box.right() - 2.6, box.top() + 3.2));
                } else {
                    painter.setPen(QPen(checkboxBorder, 1.2));
                    painter.setBrush(Qt::NoBrush);
                    painter.drawRoundedRect(box, 2.5, 2.5);
                }
            }

            block = block.next();
        }
    }
}
