#pragma once
#include <QIcon>
#include <QProxyStyle>
#include <QStyleOption>

class QAbstractItemView;

class LauncherStyle final : public QProxyStyle {
public:
    static constexpr int itemViewIconPadding = 3;

    explicit LauncherStyle(const QString &baseStyleName = QStringLiteral("Fusion"));

    QString baseStyleName() const;
    static bool isWindows11Active();

    QRect itemViewTextRect(const QStyleOptionViewItem &item, const QWidget *widget) const;
    static QColor itemViewSelectedTextColor(const QStyleOptionViewItem &item);
    static QColor itemViewDimmedTextColor(const QStyleOptionViewItem &item);

    using QProxyStyle::polish;
    void polish(QPalette &palette) override;
    void polish(QWidget *widget) override;

    QSize sizeFromContents(ContentsType type, const QStyleOption *option, const QSize &size, const QWidget *widget) const override;
    int pixelMetric(PixelMetric metric, const QStyleOption *option, const QWidget *widget) const override;
    QRect subControlRect(ComplexControl control, const QStyleOptionComplex *option, SubControl subControl, const QWidget *widget) const override;
    QRect subElementRect(SubElement element, const QStyleOption *option, const QWidget *widget) const override;

    void drawControl(ControlElement element, const QStyleOption *option, QPainter *painter, const QWidget *widget) const override;
    void drawPrimitive(PrimitiveElement element, const QStyleOption *option, QPainter *painter, const QWidget *widget) const override;

private:
    struct BaseStyle {
        QString name;
        QStyle *style;
    };

    struct IconLabel {
        QIcon icon;
        QSize iconSize;
        QRect contents;
        QIcon::Mode mode = QIcon::Normal;
        QIcon::State state = QIcon::Off;
        int textSpacing = 0;
        bool alignLeft = false;
    };

    static constexpr int elementPadding = 1;
    static constexpr int iconTextSpacing = 6;

    explicit LauncherStyle(const BaseStyle &baseStyle);
    static BaseStyle createBaseStyle(const QString &baseStyleName);
    static const LauncherStyle *active();

    bool isBaseStyle(const QString &name) const;
    bool isWindowsVista() const;
    bool isWindows11() const;
    bool usesFusionTweaks() const;
    bool usesWindowsTweaks() const;
    bool usesLayoutTweaks() const;

    static const QAbstractItemView *itemViewOf(const QWidget *widget);
    static bool isItemView(const QWidget *widget);
    static bool hasLeadingIcon(const QStyleOptionViewItem &item);
    static bool hasCompactIconPadding(const QWidget *widget);
    bool hasSubtleItemViewSelection(const QWidget *widget) const;

    QSize pushButtonSize(const QStyleOption *option, const QSize &contents, const QSize &baseSize, const QWidget *widget) const;
    QSize itemViewItemSize(const QStyleOption *option, const QSize &baseSize, const QWidget *widget) const;
    QSize iconSizeOr(const QSize &iconSize, PixelMetric fallback, const QStyleOption *option, const QWidget *widget) const;
    int pushButtonHorizontalPadding(const QStyleOption *option, const QWidget *widget) const;
    int headerLabelShift(const QStyleOption *option, const QWidget *widget) const;
    int itemViewRowHeight(const QFont &font, const QWidget *widget) const;
    QRect itemViewIconSlotRect(const QStyleOptionViewItem &item, const QWidget *widget) const;
    QRect itemViewIconRect(const QStyleOptionViewItem &item, const QWidget *widget) const;

    bool drawCheckLabel(ControlElement element, const QStyleOption *option, QPainter *painter, const QWidget *widget) const;
    bool drawPushButtonLabel(const QStyleOption *option, QPainter *painter, const QWidget *widget) const;
    bool drawTabBarTabLabel(const QStyleOption *option, QPainter *painter, const QWidget *widget) const;
    bool drawComboBoxLabel(const QStyleOption *option, QPainter *painter, const QWidget *widget) const;
    bool drawHeaderLabel(const QStyleOption *option, QPainter *painter, const QWidget *widget) const;
    bool drawSeparator(const QStyleOption *option, QPainter *painter) const;
    bool drawFusionItemViewItem(const QStyleOption *option, QPainter *painter, const QWidget *widget) const;
    bool drawWindowsItemViewItem(const QStyleOption *option, QPainter *painter, const QWidget *widget) const;
    template<typename Option>
    void drawIconLabel(ControlElement element, const IconLabel &label, const Option &option, QPalette::ColorRole textRole, QPainter *painter, const QWidget *widget) const;

    void drawAppColoredIndicator(PrimitiveElement element, const QStyleOption *option, QPainter *painter, const QWidget *widget) const;
    void drawCenteredTickCheckBox(const QStyleOption *option, QPainter *painter, const QWidget *widget) const;
    void drawScaledBranchIndicator(qreal scale, const QStyleOption *option, QPainter *painter, const QWidget *widget) const;
    static qreal branchIndicatorScale(const QWidget *widget);
    static bool drawSubtleGroupBoxFrame(const QStyleOption *option, QPainter *painter);

    QString _baseStyleName;
};
