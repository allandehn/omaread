#pragma once

#include "markdown.h"
#include "theme.h"

#include <QRect>
#include <QScrollBar>
#include <QTextBrowser>
#include <QTimer>
#include <QVariantAnimation>
#include <QVector>

class FadingScrollBar : public QScrollBar {
    Q_OBJECT

public:
    static constexpr int kFadeInMs = 140;
    static constexpr int kHoldMs = 1000;
    static constexpr int kFadeOutMs = 360;

    explicit FadingScrollBar(QWidget *parent = nullptr);

    void setColors(const QColor &thumb, const QColor &hover, int radius);
    void reveal();
    void hideImmediately();
    qreal opacity() const { return m_opacity; }

protected:
    void paintEvent(QPaintEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void sliderChange(SliderChange change) override;

private:
    void startFadeOut();

    QColor m_thumbColor;
    QColor m_hoverColor;
    int m_radius = 0;
    qreal m_opacity = 0.0;
    qreal m_targetOpacity = 0.0;
    bool m_hovered = false;
    bool m_dragging = false;
    QVariantAnimation m_fadeAnim;
    QTimer m_holdTimer;
};

class MarkdownView : public QTextBrowser {
    Q_OBJECT

public:
    static constexpr int kBaseColumnWidth = 760;
    static constexpr int kTooltipDelayMs = 400;
    static constexpr int kTooltipWarmMs = 400;
    static constexpr int kTooltipFadeInMs = 130;
    static constexpr int kTooltipFadeOutMs = 110;

    explicit MarkdownView(QWidget *parent = nullptr);
    ~MarkdownView() override;

    void setMarkdownContent(const QString &markdown, const QString &baseDirectory,
                            bool preserveScroll = false, int targetScrollY = -1);
    void setThemeState(const ThemePalette &palette, int radius);
    void setCopyHoverStrings(const QString &copyText, const QString &copyRawMarkdown);

    double zoomFactor() const { return m_zoomFactor; }
    void zoomIn();
    void zoomOut();
    void resetZoom();

    bool hardSoftBreaks() const { return m_hardSoftBreaks; }
    void setHardSoftBreaks(bool enabled);

    int effectiveColumnWidth() const;
    int sideMarginForWidth(int totalWidth) const;
    int currentScrollY() const;
    void setScrollY(int y);
    qreal scrollBarOpacity() const;
    bool isShiftHeld() const { return m_shiftHeld; }
    QRect copyButtonViewportRect(int codeBlockIndex) const;
    QString activeCopyHoverText() const;
    qreal copyHoverOpacity() const { return m_copyTipOpacity; }

    void scrollLines(int lines);
    void scrollPages(int pages);
    void scrollToTopSmooth();
    void scrollToBottomSmooth();
    bool handleWheelEvent(QWheelEvent *event);

    void setSearchQuery(const QString &query);
    void findNext();
    void findPrevious();
    void clearSearch();
    int matchCount() const { return m_matches.size(); }
    int currentMatchIndex() const { return m_currentMatch; }

    QString cleanSelectedText() const;

signals:
    void linkHoveredUrl(const QString &url);
    void linkActivatedUrl(const QUrl &url);
    void searchMatchesChanged(int currentOneBased, int totalCount);
    void codeCopied(bool rawMarkdown);
    void zoomFactorChanged(double factor);
    void navigateBackRequested();
    void navigateForwardRequested();

protected:
    bool event(QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void leaveEvent(QEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;
    QMimeData *createMimeDataFromSelection() const override;

private:
    void rebuildDocument(bool preserveScroll, int targetScrollY);
    void updateViewportMargins();
    void updateScrollbarStyle();
    void applyPaletteToWidget();
    void smoothScrollTo(int targetY);
    void updateSearchHighlights();
    void scrollToCurrentMatch();
    QRectF codeFrameDocRect(const DecoratedFrame &df) const;
    QRectF copyButtonDocRect(const QRectF &frameRect) const;
    int copyButtonIndexAt(const QPoint &viewportPos) const;
    void setShiftHeld(bool held);
    void updateCopyHoverState(int nextHover);
    void startCopyTipFade(qreal targetOpacity);
    void resetCopyTooltipImmediately();
    void triggerCopyForFrame(int frameIndex, bool rawMarkdown);
    void handleAnchorClick(const QUrl &url);
    QMouseEvent remapMarginMouseEvent(const QMouseEvent *event) const;

    CodeHighlighter m_highlighter;
    MarkdownRenderer m_renderer;
    ThemePalette m_palette;
    int m_radius = 0;
    double m_zoomFactor = 1.0;
    bool m_hardSoftBreaks = true;

    QString m_markdown;
    QString m_baseDirectory;
    QVector<DecoratedFrame> m_frames;
    QHash<QString, int> m_headingAnchors;
    QHash<QString, int> m_footnoteAnchors;

    QString m_searchQuery;
    QVector<QTextCursor> m_matches;
    int m_currentMatch = -1;

    QVariantAnimation m_scrollAnim;
    FadingScrollBar *m_scrollBar = nullptr;
    bool m_suppressScrollReveal = false;

    QTimer m_copyResetTimer;
    QTimer m_copyTipDelayTimer;
    QTimer m_copyTipWarmTimer;
    QVariantAnimation m_copyTipFadeAnim;
    qreal m_copyTipOpacity = 0.0;
    qreal m_copyTipTargetOpacity = 0.0;
    int m_hoveredCopyFrame = -1;
    int m_copyTipFrame = -1;
    int m_copiedCodeFrame = -1;
    bool m_shiftHeld = false;
    bool m_pressedCopyButton = false;
    QString m_copyTextTooltip = QStringLiteral("Copy text");
    QString m_copyRawTooltip = QStringLiteral("Copy raw Markdown");
    QString m_lastHoveredLink;
};
