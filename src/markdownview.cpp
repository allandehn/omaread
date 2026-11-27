#include "markdownview.h"

#include <QAbstractTextDocumentLayout>
#include <QApplication>
#include <QClipboard>
#include <QEasingCurve>
#include <QEvent>
#include <QKeyEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QResizeEvent>
#include <QScrollBar>
#include <QStyle>
#include <QStyleOptionSlider>
#include <QSvgRenderer>
#include <QTextBlock>
#include <QTextFrame>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

namespace {

void renderSvgIcon(QPainter &p, const QRectF &targetRect, const QString &svg)
{
    QSvgRenderer renderer(svg.toUtf8());
    renderer.render(&p, targetRect);
}

QString copyPagesSvg(const QColor &stroke)
{
    return QStringLiteral(
               "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 16 16' fill='none' "
               "stroke='%1' stroke-width='1.45' stroke-linecap='round' stroke-linejoin='round'>"
               "<rect x='5.5' y='5.5' width='8' height='8' rx='1.5'/>"
               "<path d='M3.5 10.5H3a1.5 1.5 0 0 1-1.5-1.5V3A1.5 1.5 0 0 1 3 1.5h6A1.5 1.5 0 0 1 10.5 3v.5'/>"
               "</svg>")
        .arg(stroke.name());
}

QString copiedCheckSvg(const QColor &stroke)
{
    return QStringLiteral(
               "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 16 16' fill='none' "
               "stroke='%1' stroke-width='1.85' stroke-linecap='round' stroke-linejoin='round'>"
               "<path d='M3.2 8.5L6.5 11.8L12.8 4.8'/>"
               "</svg>")
        .arg(stroke.name());
}

} // namespace

FadingScrollBar::FadingScrollBar(QWidget *parent)
    : QScrollBar(Qt::Vertical, parent)
{
    setAutoFillBackground(false);

    connect(&m_fadeAnim, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) {
        m_opacity = v.toReal();
        update();
    });

    m_holdTimer.setSingleShot(true);
    connect(&m_holdTimer, &QTimer::timeout, this, &FadingScrollBar::startFadeOut);
}

void FadingScrollBar::setColors(const QColor &thumb, const QColor &hover, int radius)
{
    m_thumbColor = thumb;
    m_hoverColor = hover;
    m_radius = radius;
    if (m_opacity > 0.005)
        update();
}

void FadingScrollBar::reveal()
{
    if (maximum() <= minimum()) {
        hideImmediately();
        return;
    }

    m_holdTimer.stop();

    if (m_opacity < 1.0 && !(m_fadeAnim.state() == QAbstractAnimation::Running && m_targetOpacity >= 1.0)) {
        m_targetOpacity = 1.0;
        m_fadeAnim.stop();
        m_fadeAnim.setEasingCurve(QEasingCurve::OutCubic);
        m_fadeAnim.setDuration(std::max(30, static_cast<int>(std::lround(kFadeInMs * (1.0 - m_opacity)))));
        m_fadeAnim.setStartValue(m_opacity);
        m_fadeAnim.setEndValue(1.0);
        m_fadeAnim.start();
    }

    if (!m_hovered && !m_dragging)
        m_holdTimer.start(kHoldMs);
}

void FadingScrollBar::startFadeOut()
{
    if (m_hovered || m_dragging || m_opacity <= 0.0)
        return;
    if (m_fadeAnim.state() == QAbstractAnimation::Running && m_targetOpacity <= 0.0)
        return;

    m_targetOpacity = 0.0;
    m_fadeAnim.stop();
    m_fadeAnim.setEasingCurve(QEasingCurve::InOutCubic);
    m_fadeAnim.setDuration(std::max(40, static_cast<int>(std::lround(kFadeOutMs * m_opacity))));
    m_fadeAnim.setStartValue(m_opacity);
    m_fadeAnim.setEndValue(0.0);
    m_fadeAnim.start();
}

void FadingScrollBar::hideImmediately()
{
    m_holdTimer.stop();
    m_fadeAnim.stop();
    m_targetOpacity = 0.0;
    if (m_opacity != 0.0) {
        m_opacity = 0.0;
        update();
    }
}

void FadingScrollBar::enterEvent(QEnterEvent *event)
{
    m_hovered = true;
    reveal();
    update();
    QScrollBar::enterEvent(event);
}

void FadingScrollBar::leaveEvent(QEvent *event)
{
    m_hovered = false;
    update();
    if (!m_dragging && m_opacity > 0.0)
        m_holdTimer.start(kHoldMs);
    QScrollBar::leaveEvent(event);
}

void FadingScrollBar::mousePressEvent(QMouseEvent *event)
{
    m_dragging = true;
    reveal();
    QScrollBar::mousePressEvent(event);
}

void FadingScrollBar::mouseReleaseEvent(QMouseEvent *event)
{
    m_dragging = false;
    if (!m_hovered && m_opacity > 0.0)
        m_holdTimer.start(kHoldMs);
    QScrollBar::mouseReleaseEvent(event);
}

void FadingScrollBar::sliderChange(SliderChange change)
{
    QScrollBar::sliderChange(change);
    if (change == SliderRangeChange && maximum() <= minimum())
        hideImmediately();
}

void FadingScrollBar::paintEvent(QPaintEvent *)
{
    if (m_opacity <= 0.005 || maximum() <= minimum())
        return;

    QStyleOptionSlider opt;
    initStyleOption(&opt);
    const QRect handle = style()->subControlRect(QStyle::CC_ScrollBar, &opt, QStyle::SC_ScrollBarSlider, this);
    if (!handle.isValid() || handle.height() <= 0)
        return;

    QColor c = (m_hovered || m_dragging) ? m_hoverColor : m_thumbColor;
    if (!c.isValid())
        return;
    c.setAlphaF(c.alphaF() * std::clamp(m_opacity, 0.0, 1.0));

    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    p.setBrush(c);

    const qreal thumbWidth = std::min<qreal>(6.0, std::max<qreal>(2.0, width() - 2.0));
    const qreal left = std::max<qreal>(0.0, width() - thumbWidth - 2.0);
    const QRectF thumb(left, handle.top(), thumbWidth, handle.height());
    const qreal r = std::min<qreal>(std::min(3, m_radius), thumbWidth / 2.0);
    if (r > 0.0)
        p.drawRoundedRect(thumb, r, r);
    else
        p.drawRect(thumb);
}

MarkdownView::MarkdownView(QWidget *parent)
    : QTextBrowser(parent),
      m_renderer(&m_highlighter),
      m_palette(Theme::defaultPalette())
{
    setReadOnly(true);
    setOpenLinks(false);
    setOpenExternalLinks(false);
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);

    m_scrollBar = new FadingScrollBar(this);
    setVerticalScrollBar(m_scrollBar);

    setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::LinksAccessibleByMouse);
    setTabChangesFocus(false);
    setMouseTracking(true);
    viewport()->setMouseTracking(true);
    viewport()->setAutoFillBackground(false);
    viewport()->installEventFilter(this);

    m_scrollAnim.setDuration(110);
    m_scrollAnim.setEasingCurve(QEasingCurve::OutCubic);
    connect(&m_scrollAnim, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) {
        verticalScrollBar()->setValue(v.toInt());
    });

    // Repaint custom code cards, blockquote bars, and heading dividers cleanly
    // whenever scroll position changes so nothing smears from bit-blitting.
    connect(verticalScrollBar(), &QScrollBar::valueChanged, this, [this] {
        viewport()->update();
        if (!m_suppressScrollReveal && m_scrollBar)
            m_scrollBar->reveal();
    });

    connect(this, &QTextBrowser::anchorClicked, this, &MarkdownView::handleAnchorClick);
    connect(this, qOverload<const QUrl &>(&QTextBrowser::highlighted), this, [this](const QUrl &url) {
        const QString s = url.toString();
        if (s != m_lastHoveredLink) {
            m_lastHoveredLink = s;
            emit linkHoveredUrl(s);
        }
    });

    m_copyResetTimer.setSingleShot(true);
    m_copyResetTimer.setInterval(1200);
    connect(&m_copyResetTimer, &QTimer::timeout, this, [this] {
        m_copiedCodeFrame = -1;
        if (viewport())
            viewport()->update();
    });

    m_copyTipDelayTimer.setSingleShot(true);
    m_copyTipDelayTimer.setInterval(kTooltipDelayMs);
    connect(&m_copyTipDelayTimer, &QTimer::timeout, this, [this] {
        if (m_hoveredCopyFrame >= 0 && m_hoveredCopyFrame != m_copiedCodeFrame) {
            m_copyTipFrame = m_hoveredCopyFrame;
            startCopyTipFade(1.0);
        }
    });

    m_copyTipWarmTimer.setSingleShot(true);
    m_copyTipWarmTimer.setInterval(kTooltipWarmMs);

    connect(&m_copyTipFadeAnim, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) {
        m_copyTipOpacity = v.toReal();
        if (viewport())
            viewport()->update();
    });
    connect(&m_copyTipFadeAnim, &QVariantAnimation::finished, this, [this] {
        if (m_copyTipTargetOpacity <= 0.0 && m_copyTipOpacity <= 0.005) {
            m_copyTipFrame = -1;
            if (viewport())
                viewport()->update();
        }
    });

    if (qApp)
        qApp->installEventFilter(this);

    applyPaletteToWidget();
    updateViewportMargins();
}

MarkdownView::~MarkdownView()
{
    if (qApp)
        qApp->removeEventFilter(this);
}

int MarkdownView::effectiveColumnWidth() const
{
    return kBaseColumnWidth;
}

int MarkdownView::sideMarginForWidth(int totalWidth) const
{
    const int minPad = totalWidth < 520 ? 20 : 36;
    const int col = effectiveColumnWidth();
    if (totalWidth <= col + minPad * 2)
        return minPad;
    return (totalWidth - col) / 2;
}

void MarkdownView::updateViewportMargins()
{
    const int side = sideMarginForWidth(width());
    setViewportMargins(side, 0, side, 0);
}

void MarkdownView::applyPaletteToWidget()
{
    QPalette pal = palette();
    pal.setColor(QPalette::Window, m_palette.background);
    pal.setColor(QPalette::Base, Qt::transparent);
    pal.setColor(QPalette::Text, m_palette.foreground);
    pal.setColor(QPalette::Highlight, m_palette.selection);
    pal.setColor(QPalette::HighlightedText, m_palette.brightForeground);
    setPalette(pal);
    viewport()->setPalette(pal);

    updateScrollbarStyle();
    viewport()->update();
}

void MarkdownView::updateScrollbarStyle()
{
    setStyleSheet(QStringLiteral(
        "QTextBrowser { background: transparent; border: none; }"
        "QScrollBar:vertical {"
        "  background: transparent;"
        "  width: 10px;"
        "  margin: 4px 0px 4px 0px;"
        "}"
        "QScrollBar::handle:vertical {"
        "  min-height: 28px;"
        "}"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical,"
        "QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical {"
        "  background: transparent;"
        "  height: 0px;"
        "}"));
    if (m_scrollBar)
        m_scrollBar->setColors(m_palette.muted, m_palette.darkForeground, m_radius);
}

void MarkdownView::setThemeState(const ThemePalette &palette, int radius)
{
    const bool paletteChanged = (palette != m_palette);
    const bool radiusChanged = (radius != m_radius);
    m_palette = palette;
    m_radius = radius;

    if (!paletteChanged && !radiusChanged)
        return;

    applyPaletteToWidget();
    if (paletteChanged && !m_markdown.isEmpty())
        rebuildDocument(true, -1);
    else
        viewport()->update();
}

void MarkdownView::setCopyHoverStrings(const QString &copyText, const QString &copyRawMarkdown)
{
    m_copyTextTooltip = copyText;
    m_copyRawTooltip = copyRawMarkdown;
    if (m_hoveredCopyFrame >= 0 && viewport())
        viewport()->update();
}

QString MarkdownView::activeCopyHoverText() const
{
    if (m_copyTipFrame < 0 || m_copyTipOpacity <= 0.01 || m_copiedCodeFrame == m_copyTipFrame)
        return {};
    return m_shiftHeld ? m_copyRawTooltip : m_copyTextTooltip;
}

void MarkdownView::setMarkdownContent(const QString &markdown, const QString &baseDirectory,
                                      bool preserveScroll, int targetScrollY)
{
    m_markdown = markdown;
    m_baseDirectory = baseDirectory;
    rebuildDocument(preserveScroll, targetScrollY);
}

void MarkdownView::rebuildDocument(bool preserveScroll, int targetScrollY)
{
    const int prevScroll = currentScrollY();
    m_hoveredCopyFrame = -1;
    m_copiedCodeFrame = -1;
    m_pressedCopyButton = false;
    m_copyResetTimer.stop();
    resetCopyTooltipImmediately();

    MarkdownRenderOptions opts;
    opts.baseDirectory = m_baseDirectory;
    opts.zoomFactor = m_zoomFactor;
    opts.maxImageWidth = std::max(240, effectiveColumnWidth() - 16);
    opts.hardSoftBreaks = m_hardSoftBreaks;

    RenderedDocument rendered = m_renderer.render(m_markdown, m_palette, opts);
    m_frames = std::move(rendered.frames);
    m_headingAnchors = std::move(rendered.headingAnchors);
    m_footnoteAnchors = std::move(rendered.footnoteAnchors);

    // Transfer QTextDocument ownership safely; Qt deletes its own default
    // document inside setDocument(), so track oldDoc with QPointer.
    m_suppressScrollReveal = true;
    QPointer<QTextDocument> oldDoc(document());
    QTextDocument *newDoc = rendered.document.release();
    newDoc->setParent(this);
    setDocument(newDoc);
    if (oldDoc && oldDoc->parent() == this)
        oldDoc->deleteLater();

    if (!m_searchQuery.isEmpty())
        updateSearchHighlights();

    if (targetScrollY >= 0) {
        setScrollY(targetScrollY);
    } else if (preserveScroll) {
        setScrollY(prevScroll);
    } else {
        setScrollY(0);
    }
    m_suppressScrollReveal = false;
    if (!preserveScroll && targetScrollY <= 0 && m_scrollBar)
        m_scrollBar->hideImmediately();

    viewport()->update();
}

int MarkdownView::currentScrollY() const
{
    return verticalScrollBar()->value();
}

qreal MarkdownView::scrollBarOpacity() const
{
    return m_scrollBar ? m_scrollBar->opacity() : 0.0;
}

void MarkdownView::setScrollY(int y)
{
    m_scrollAnim.stop();
    const int clamped = std::clamp(y, verticalScrollBar()->minimum(), verticalScrollBar()->maximum());
    verticalScrollBar()->setValue(clamped);
}

void MarkdownView::smoothScrollTo(int targetY)
{
    const int clamped = std::clamp(targetY, verticalScrollBar()->minimum(), verticalScrollBar()->maximum());
    const int start = verticalScrollBar()->value();
    if (start == clamped)
        return;
    m_scrollAnim.stop();
    m_scrollAnim.setStartValue(start);
    m_scrollAnim.setEndValue(clamped);
    m_scrollAnim.start();
}

void MarkdownView::scrollLines(int lines)
{
    const int step = std::max(24, static_cast<int>(std::lround(42.0 * m_zoomFactor)));
    smoothScrollTo(verticalScrollBar()->value() + lines * step);
}

void MarkdownView::scrollPages(int pages)
{
    const int step = std::max(120, viewport()->height() - 64);
    smoothScrollTo(verticalScrollBar()->value() + pages * step);
}

void MarkdownView::scrollToTopSmooth()
{
    smoothScrollTo(verticalScrollBar()->minimum());
}

void MarkdownView::scrollToBottomSmooth()
{
    smoothScrollTo(verticalScrollBar()->maximum());
}

void MarkdownView::setHardSoftBreaks(bool enabled)
{
    if (m_hardSoftBreaks == enabled)
        return;
    m_hardSoftBreaks = enabled;
    if (!m_markdown.isEmpty())
        rebuildDocument(true, -1);
}

void MarkdownView::zoomIn()
{
    const double next = std::min(2.5, std::round((m_zoomFactor + 0.1) * 10.0) / 10.0);
    if (qFuzzyCompare(next, m_zoomFactor))
        return;
    m_zoomFactor = next;
    rebuildDocument(true, -1);
    emit zoomFactorChanged(m_zoomFactor);
}

void MarkdownView::zoomOut()
{
    const double next = std::max(0.6, std::round((m_zoomFactor - 0.1) * 10.0) / 10.0);
    if (qFuzzyCompare(next, m_zoomFactor))
        return;
    m_zoomFactor = next;
    rebuildDocument(true, -1);
    emit zoomFactorChanged(m_zoomFactor);
}

void MarkdownView::resetZoom()
{
    if (qFuzzyCompare(m_zoomFactor, 1.0))
        return;
    m_zoomFactor = 1.0;
    rebuildDocument(true, -1);
    emit zoomFactorChanged(m_zoomFactor);
}

void MarkdownView::setSearchQuery(const QString &query)
{
    m_searchQuery = query;
    updateSearchHighlights();
    if (!m_matches.isEmpty())
        scrollToCurrentMatch();
}

void MarkdownView::clearSearch()
{
    m_searchQuery.clear();
    m_matches.clear();
    m_currentMatch = -1;
    setExtraSelections({});
    emit searchMatchesChanged(0, 0);
}

void MarkdownView::updateSearchHighlights()
{
    m_matches.clear();
    m_currentMatch = -1;

    if (m_searchQuery.isEmpty() || !document()) {
        setExtraSelections({});
        emit searchMatchesChanged(0, 0);
        return;
    }

    QTextCursor scan(document());
    while (true) {
        scan = document()->find(m_searchQuery, scan);
        if (scan.isNull())
            break;
        m_matches.append(scan);
        if (m_matches.size() >= 2000)
            break;
    }

    if (m_matches.isEmpty()) {
        setExtraSelections({});
        emit searchMatchesChanged(0, 0);
        return;
    }

    // Start at the first match visible at or below the current viewport top.
    const int topY = verticalScrollBar()->value();
    m_currentMatch = 0;
    for (int i = 0; i < m_matches.size(); ++i) {
        const QRect r = cursorRect(m_matches.at(i));
        if (r.top() + topY >= topY) {
            m_currentMatch = i;
            break;
        }
    }

    QList<QTextEdit::ExtraSelection> selections;
    selections.reserve(m_matches.size());
    for (int i = 0; i < m_matches.size(); ++i) {
        QTextEdit::ExtraSelection sel;
        sel.cursor = m_matches.at(i);
        if (i == m_currentMatch) {
            sel.format.setBackground(m_palette.accent);
            sel.format.setForeground(m_palette.accentForeground);
        } else {
            sel.format.setBackground(m_palette.searchMatchBackground);
        }
        selections.append(sel);
    }
    setExtraSelections(selections);
    emit searchMatchesChanged(m_currentMatch + 1, m_matches.size());
}

void MarkdownView::findNext()
{
    if (m_matches.isEmpty())
        return;
    m_currentMatch = (m_currentMatch + 1) % m_matches.size();

    QList<QTextEdit::ExtraSelection> selections;
    selections.reserve(m_matches.size());
    for (int i = 0; i < m_matches.size(); ++i) {
        QTextEdit::ExtraSelection sel;
        sel.cursor = m_matches.at(i);
        if (i == m_currentMatch) {
            sel.format.setBackground(m_palette.accent);
            sel.format.setForeground(m_palette.accentForeground);
        } else {
            sel.format.setBackground(m_palette.searchMatchBackground);
        }
        selections.append(sel);
    }
    setExtraSelections(selections);
    scrollToCurrentMatch();
    emit searchMatchesChanged(m_currentMatch + 1, m_matches.size());
}

void MarkdownView::findPrevious()
{
    if (m_matches.isEmpty())
        return;
    m_currentMatch = (m_currentMatch - 1 + m_matches.size()) % m_matches.size();

    QList<QTextEdit::ExtraSelection> selections;
    selections.reserve(m_matches.size());
    for (int i = 0; i < m_matches.size(); ++i) {
        QTextEdit::ExtraSelection sel;
        sel.cursor = m_matches.at(i);
        if (i == m_currentMatch) {
            sel.format.setBackground(m_palette.accent);
            sel.format.setForeground(m_palette.accentForeground);
        } else {
            sel.format.setBackground(m_palette.searchMatchBackground);
        }
        selections.append(sel);
    }
    setExtraSelections(selections);
    scrollToCurrentMatch();
    emit searchMatchesChanged(m_currentMatch + 1, m_matches.size());
}

void MarkdownView::scrollToCurrentMatch()
{
    if (m_currentMatch < 0 || m_currentMatch >= m_matches.size())
        return;
    QTextCursor c = m_matches.at(m_currentMatch);
    const QRect r = cursorRect(c);
    const int target = verticalScrollBar()->value() + r.top() - viewport()->height() / 3;
    smoothScrollTo(target);
}

QString MarkdownView::cleanSelectedText() const
{
    QString text = textCursor().selectedText();
    text.replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
    text.replace(QChar::LineSeparator, QLatin1Char('\n'));
    text.replace(QChar(0x00A0), QLatin1Char(' '));
    return text;
}

QMimeData *MarkdownView::createMimeDataFromSelection() const
{
    auto *mime = new QMimeData();
    mime->setText(cleanSelectedText());
    return mime;
}

void MarkdownView::handleAnchorClick(const QUrl &url)
{
    const QString raw = url.toString();
    if (raw.startsWith(QLatin1String("#fn:"))) {
        const QString label = raw.mid(4);
        if (m_footnoteAnchors.contains(label)) {
            QTextCursor c(document());
            c.setPosition(m_footnoteAnchors.value(label));
            const QRect r = cursorRect(c);
            smoothScrollTo(verticalScrollBar()->value() + r.top() - 80);
        }
        return;
    }
    if (raw.startsWith(QLatin1Char('#'))) {
        const QString slug = MarkdownRenderer::slugifyHeading(raw.mid(1));
        if (m_headingAnchors.contains(slug)) {
            QTextCursor c(document());
            c.setPosition(m_headingAnchors.value(slug));
            const QRect r = cursorRect(c);
            smoothScrollTo(verticalScrollBar()->value() + r.top() - 48);
        }
        return;
    }
    emit linkActivatedUrl(url);
}

void MarkdownView::resizeEvent(QResizeEvent *event)
{
    updateViewportMargins();
    QTextBrowser::resizeEvent(event);
}

QRectF MarkdownView::codeFrameDocRect(const DecoratedFrame &df) const
{
    if (!document() || !df.frame)
        return {};
    const QTextFrameFormat ff = df.frame->frameFormat();
    QRectF r = document()->documentLayout()->frameBoundingRect(df.frame);
    r.adjust(0.0, ff.topMargin(), 0.0, -ff.bottomMargin());
    r.setLeft(0.0);
    r.setRight(viewport()->width() - 1.0);
    return r;
}

QRectF MarkdownView::copyButtonDocRect(const QRectF &frameRect) const
{
    constexpr qreal kButtonW = 26.0;
    constexpr qreal kButtonH = 22.0;
    return QRectF(frameRect.right() - kButtonW - 8.0, frameRect.top() + 7.0, kButtonW, kButtonH);
}

QRect MarkdownView::copyButtonViewportRect(int codeBlockIndex) const
{
    if (codeBlockIndex < 0)
        return {};
    int seen = 0;
    for (const auto &df : m_frames) {
        if (df.kind != DecoratedFrame::Kind::CodeBlock)
            continue;
        if (seen == codeBlockIndex) {
            const QRectF r = codeFrameDocRect(df);
            if (!r.isValid())
                return {};
            const qreal scrollX = horizontalScrollBar()->value();
            const qreal scrollY = verticalScrollBar()->value();
            return copyButtonDocRect(r).translated(-scrollX, -scrollY).toAlignedRect();
        }
        ++seen;
    }
    return {};
}

int MarkdownView::copyButtonIndexAt(const QPoint &viewportPos) const
{
    if (!document())
        return -1;
    const QPointF docPos = QPointF(viewportPos)
                         + QPointF(horizontalScrollBar()->value(), verticalScrollBar()->value());
    for (int i = 0; i < m_frames.size(); ++i) {
        const auto &df = m_frames.at(i);
        if (df.kind != DecoratedFrame::Kind::CodeBlock || !df.frame)
            continue;
        const QRectF frameRect = codeFrameDocRect(df);
        if (!frameRect.isValid())
            continue;
        if (copyButtonDocRect(frameRect).contains(docPos))
            return i;
    }
    return -1;
}

void MarkdownView::setShiftHeld(bool held)
{
    if (m_shiftHeld == held)
        return;
    m_shiftHeld = held;
    if (viewport())
        viewport()->update();
}

void MarkdownView::startCopyTipFade(qreal targetOpacity)
{
    if (targetOpacity >= 1.0) {
        m_copyTipWarmTimer.stop();
        if (m_copyTipOpacity >= 0.999)
            return;
        if (m_copyTipFadeAnim.state() == QAbstractAnimation::Running && m_copyTipTargetOpacity >= 1.0)
            return;
        m_copyTipTargetOpacity = 1.0;
        m_copyTipFadeAnim.stop();
        m_copyTipFadeAnim.setEasingCurve(QEasingCurve::OutCubic);
        m_copyTipFadeAnim.setDuration(
            std::max(25, static_cast<int>(std::lround(kTooltipFadeInMs * (1.0 - m_copyTipOpacity)))));
        m_copyTipFadeAnim.setStartValue(m_copyTipOpacity);
        m_copyTipFadeAnim.setEndValue(1.0);
        m_copyTipFadeAnim.start();
    } else {
        if (m_copyTipOpacity <= 0.005) {
            m_copyTipOpacity = 0.0;
            m_copyTipFrame = -1;
            return;
        }
        if (m_copyTipFadeAnim.state() == QAbstractAnimation::Running && m_copyTipTargetOpacity <= 0.0)
            return;
        m_copyTipTargetOpacity = 0.0;
        m_copyTipFadeAnim.stop();
        m_copyTipFadeAnim.setEasingCurve(QEasingCurve::InOutCubic);
        m_copyTipFadeAnim.setDuration(
            std::max(25, static_cast<int>(std::lround(kTooltipFadeOutMs * m_copyTipOpacity))));
        m_copyTipFadeAnim.setStartValue(m_copyTipOpacity);
        m_copyTipFadeAnim.setEndValue(0.0);
        m_copyTipFadeAnim.start();
    }
}

void MarkdownView::resetCopyTooltipImmediately()
{
    m_copyTipDelayTimer.stop();
    m_copyTipWarmTimer.stop();
    m_copyTipFadeAnim.stop();
    m_copyTipTargetOpacity = 0.0;
    m_copyTipOpacity = 0.0;
    m_copyTipFrame = -1;
}

void MarkdownView::updateCopyHoverState(int nextHover)
{
    if (nextHover >= 0 && nextHover != m_copiedCodeFrame) {
        m_copyTipFrame = nextHover;
        if (m_copyTipOpacity > 0.01 || m_copyTipWarmTimer.isActive()) {
            m_copyTipDelayTimer.stop();
            startCopyTipFade(1.0);
        } else if (!m_copyTipDelayTimer.isActive()) {
            m_copyTipDelayTimer.start(kTooltipDelayMs);
        }
    } else {
        m_copyTipDelayTimer.stop();
        if (m_copyTipOpacity > 0.01
            || (m_copyTipFadeAnim.state() == QAbstractAnimation::Running && m_copyTipTargetOpacity > 0.0)) {
            m_copyTipWarmTimer.start(kTooltipWarmMs);
            startCopyTipFade(0.0);
        } else {
            m_copyTipFrame = -1;
        }
    }
}

void MarkdownView::triggerCopyForFrame(int frameIndex, bool rawMarkdown)
{
    if (frameIndex < 0 || frameIndex >= m_frames.size())
        return;
    const auto &df = m_frames.at(frameIndex);
    if (df.kind != DecoratedFrame::Kind::CodeBlock)
        return;

    const QString text = rawMarkdown ? df.rawMarkdown : df.rawCode;
    QApplication::clipboard()->setText(text);
    m_copiedCodeFrame = frameIndex;
    resetCopyTooltipImmediately();
    m_copyResetTimer.start();
    if (viewport())
        viewport()->update();
    emit codeCopied(rawMarkdown);
}

void MarkdownView::paintEvent(QPaintEvent *event)
{
    QPainter p(viewport());
    p.fillRect(event->rect(), m_palette.background);

    const qreal scrollX = horizontalScrollBar()->value();
    const qreal scrollY = verticalScrollBar()->value();
    const QRectF visibleDocRect = QRectF(event->rect()).translated(scrollX, scrollY).adjusted(-8, -8, 8, 8);
    const int cardRadius = std::min(6, m_radius);

    if (document()) {
        p.save();
        p.setRenderHint(QPainter::Antialiasing, true);
        p.translate(-scrollX, -scrollY);

        auto *layout = document()->documentLayout();

        for (int i = 0; i < m_frames.size(); ++i) {
            const auto &df = m_frames.at(i);
            if (!df.frame)
                continue;
            QRectF r = codeFrameDocRect(df);
            if (!r.isValid() || !r.intersects(visibleDocRect))
                continue;

            if (df.kind == DecoratedFrame::Kind::CodeBlock) {
                p.setPen(QPen(m_palette.border, 1.0));
                p.setBrush(m_palette.codeBackground);
                if (cardRadius > 0)
                    p.drawRoundedRect(r.adjusted(0.5, 0.5, -0.5, -0.5), cardRadius, cardRadius);
                else
                    p.drawRect(r.adjusted(0.5, 0.5, -0.5, -0.5));
            } else {
                const QColor tint = (df.kind == DecoratedFrame::Kind::Admonition)
                                        ? Theme::blend(m_palette.background, df.barColor, 0.06)
                                        : m_palette.blockquoteBackground;
                p.setPen(Qt::NoPen);
                p.setBrush(tint);
                if (cardRadius > 0)
                    p.drawRoundedRect(r, cardRadius, cardRadius);
                else
                    p.drawRect(r);

                p.setBrush(df.barColor);
                p.drawRect(QRectF(r.left(), r.top(), 3.0, r.height()));
            }
        }

        // Paint horizontal rules and subtle h1/h2 dividers.
        for (QTextBlock blk = document()->begin(); blk.isValid(); blk = blk.next()) {
            const int role = blk.blockFormat().intProperty(BlockRoleProperty);
            if (role == static_cast<int>(MarkdownBlockRole::Normal))
                continue;
            const QRectF br = layout->blockBoundingRect(blk);
            if (!br.intersects(visibleDocRect))
                continue;

            if (role == static_cast<int>(MarkdownBlockRole::HorizontalRule)) {
                p.setPen(QPen(m_palette.border, 1.0));
                const qreal y = std::round(br.center().y()) + 0.5;
                p.drawLine(QPointF(0.0, y), QPointF(viewport()->width(), y));
            } else if (role == static_cast<int>(MarkdownBlockRole::HeadingDivider)) {
                p.setPen(QPen(Theme::blend(m_palette.background, m_palette.border, 0.65), 1.0));
                const qreal y = std::round(br.bottom() - 3.0) + 0.5;
                p.drawLine(QPointF(0.0, y), QPointF(viewport()->width(), y));
            }
        }

        p.restore();
    }

    p.end();
    QTextBrowser::paintEvent(event);

    // Paint the always-visible copy icon and optional language label above code
    // text so long first lines never draw over the controls.
    if (!document())
        return;

    QPainter overlay(viewport());
    overlay.setRenderHint(QPainter::Antialiasing, true);
    overlay.translate(-scrollX, -scrollY);

    const int btnRadius = std::min(4, m_radius);
    QRectF tipAnchorDocRect;
    for (int i = 0; i < m_frames.size(); ++i) {
        const auto &df = m_frames.at(i);
        if (df.kind != DecoratedFrame::Kind::CodeBlock || !df.frame)
            continue;
        const QRectF r = codeFrameDocRect(df);
        if (!r.isValid() || !r.intersects(visibleDocRect))
            continue;

        const QRectF copyRect = copyButtonDocRect(r);
        QRectF langRect;
        if (!df.language.isEmpty()) {
            QFont langFont = font();
            langFont.setPointSizeF(9.0);
            langFont.setWeight(QFont::Medium);
            const QFontMetricsF fm(langFont);
            const qreal lw = std::ceil(fm.horizontalAdvance(df.language)) + 8.0;
            langRect = QRectF(copyRect.left() - 6.0 - lw, copyRect.top(), lw, copyRect.height());
        }

        const QRectF stripRect = (df.language.isEmpty() ? copyRect : langRect.united(copyRect))
                                     .adjusted(-4.0, 0.0, 2.0, 0.0)
                                     .intersected(r.adjusted(2.0, 2.0, -2.0, -2.0));
        overlay.setPen(Qt::NoPen);
        overlay.setBrush(m_palette.codeBackground);
        overlay.drawRect(stripRect);

        if (!df.language.isEmpty()) {
            QFont langFont = font();
            langFont.setPointSizeF(9.0);
            langFont.setWeight(QFont::Medium);
            overlay.setFont(langFont);
            overlay.setPen(m_palette.darkForeground);
            overlay.drawText(langRect, Qt::AlignCenter, df.language);
        }

        const bool isCopied = (m_copiedCodeFrame == i);
        const bool isHovered = (m_hoveredCopyFrame == i);
        const QRectF btnDraw = copyRect.adjusted(0.5, 0.5, -0.5, -0.5);

        if (m_copyTipFrame == i && !isCopied && m_copyTipOpacity > 0.005)
            tipAnchorDocRect = copyRect;

        if (isCopied) {
            overlay.setBrush(Theme::blend(m_palette.codeBackground, m_palette.green, 0.16));
            overlay.setPen(QPen(m_palette.green, 1.0));
            overlay.drawRoundedRect(btnDraw, btnRadius, btnRadius);
            const QRectF iconRect(copyRect.center().x() - 7.0, copyRect.center().y() - 7.0, 14.0, 14.0);
            renderSvgIcon(overlay, iconRect, copiedCheckSvg(m_palette.green));
        } else if (m_shiftHeld) {
            overlay.setBrush(Theme::blend(m_palette.codeBackground, m_palette.orange, isHovered ? 0.26 : 0.14));
            overlay.setPen(QPen(isHovered ? m_palette.orange
                                          : Theme::blend(m_palette.border, m_palette.orange, 0.55),
                                1.0));
            overlay.drawRoundedRect(btnDraw, btnRadius, btnRadius);
            QFont mdFont = font();
            mdFont.setPointSizeF(9.0);
            mdFont.setWeight(QFont::Bold);
            overlay.setFont(mdFont);
            overlay.setPen(m_palette.orange);
            overlay.drawText(copyRect, Qt::AlignCenter, QStringLiteral("md"));
        } else {
            if (isHovered) {
                overlay.setBrush(m_palette.overlayBackground);
                overlay.setPen(QPen(m_palette.accent, 1.0));
                overlay.drawRoundedRect(btnDraw, btnRadius, btnRadius);
            }
            const QColor iconColor = isHovered
                                         ? m_palette.brightForeground
                                         : Theme::blend(m_palette.codeBackground, m_palette.darkForeground, 0.78);
            const QRectF iconRect(copyRect.center().x() - 7.0, copyRect.center().y() - 7.0, 14.0, 14.0);
            renderSvgIcon(overlay, iconRect, copyPagesSvg(iconColor));
        }
    }

    if (tipAnchorDocRect.isValid() && m_copyTipOpacity > 0.005) {
        const QString tip = m_shiftHeld ? m_copyRawTooltip : m_copyTextTooltip;
        QFont tipFont(MarkdownRenderer::resolvedSansFontFamily());
        tipFont.setPointSizeF(9.5);
        tipFont.setWeight(QFont::Medium);
        const QFontMetricsF fm(tipFont);
        const qreal tipW = std::ceil(fm.horizontalAdvance(tip)) + 20.0;
        const qreal tipH = 24.0;

        qreal tipX = tipAnchorDocRect.right() - tipW;
        tipX = std::clamp(tipX,
                          scrollX + 6.0,
                          std::max(scrollX + 6.0, scrollX + viewport()->width() - 6.0 - tipW));

        qreal tipY = tipAnchorDocRect.top() - tipH - 6.0;
        if (tipY < scrollY + 6.0)
            tipY = tipAnchorDocRect.bottom() + 6.0;

        const qreal alpha = std::clamp(m_copyTipOpacity, 0.0, 1.0);
        QColor bg = m_palette.tooltipBackground;
        QColor border = m_shiftHeld ? m_palette.orange : m_palette.tooltipBorder;
        QColor fg = m_shiftHeld ? m_palette.orange : m_palette.tooltipForeground;
        bg.setAlphaF(bg.alphaF() * alpha);
        border.setAlphaF(border.alphaF() * alpha);
        fg.setAlphaF(fg.alphaF() * alpha);

        const QRectF tipRect(tipX, tipY, tipW, tipH);
        const int tipRadius = std::min(6, m_radius);
        overlay.setBrush(bg);
        overlay.setPen(QPen(border, 1.0));
        if (tipRadius > 0)
            overlay.drawRoundedRect(tipRect.adjusted(0.5, 0.5, -0.5, -0.5), tipRadius, tipRadius);
        else
            overlay.drawRect(tipRect.adjusted(0.5, 0.5, -0.5, -0.5));
        overlay.setFont(tipFont);
        overlay.setPen(fg);
        overlay.drawText(tipRect, Qt::AlignCenter, tip);
    }
}

bool MarkdownView::eventFilter(QObject *watched, QEvent *event)
{
    // qApp event filter receives events with watched == target object.
    if (event->type() == QEvent::KeyPress || event->type() == QEvent::KeyRelease) {
        if (auto *w = qobject_cast<QWidget *>(watched); w && w->window() == window()) {
            const auto *ke = static_cast<QKeyEvent *>(event);
            if (ke->key() == Qt::Key_Shift)
                setShiftHeld(event->type() == QEvent::KeyPress);
            else
                setShiftHeld(ke->modifiers() & Qt::ShiftModifier);
        }
    } else if (event->type() == QEvent::ApplicationDeactivate
               || (event->type() == QEvent::WindowDeactivate && watched == window())) {
        setShiftHeld(false);
    }

    if (watched == viewport()) {
        if (event->type() == QEvent::Wheel) {
            auto *we = static_cast<QWheelEvent *>(event);
            if (we->modifiers() & Qt::ControlModifier)
                return handleWheelEvent(we);
        } else if (event->type() == QEvent::MouseMove) {
            auto *me = static_cast<QMouseEvent *>(event);
            setShiftHeld(me->modifiers() & Qt::ShiftModifier);
            if (me->buttons() == Qt::NoButton) {
                const int nextHover = copyButtonIndexAt(me->position().toPoint());
                if (nextHover != m_hoveredCopyFrame) {
                    const bool wasOverButton = (m_hoveredCopyFrame >= 0);
                    m_hoveredCopyFrame = nextHover;
                    updateCopyHoverState(m_hoveredCopyFrame);
                    if (m_hoveredCopyFrame >= 0)
                        viewport()->setCursor(Qt::PointingHandCursor);
                    else if (wasOverButton)
                        viewport()->setCursor(Qt::IBeamCursor);
                    viewport()->update();
                }
            }
        } else if (event->type() == QEvent::MouseButtonPress) {
            auto *me = static_cast<QMouseEvent *>(event);
            if (me->button() == Qt::BackButton) {
                emit navigateBackRequested();
                return true;
            }
            if (me->button() == Qt::ForwardButton) {
                emit navigateForwardRequested();
                return true;
            }
            if (me->button() == Qt::LeftButton) {
                const int idx = copyButtonIndexAt(me->position().toPoint());
                if (idx >= 0) {
                    m_pressedCopyButton = true;
                    const bool rawMd = m_shiftHeld || (me->modifiers() & Qt::ShiftModifier);
                    triggerCopyForFrame(idx, rawMd);
                    return true;
                }
            }
        } else if (event->type() == QEvent::MouseButtonRelease) {
            auto *me = static_cast<QMouseEvent *>(event);
            if (me->button() == Qt::LeftButton && m_pressedCopyButton) {
                m_pressedCopyButton = false;
                return true;
            }
        } else if (event->type() == QEvent::MouseButtonDblClick) {
            auto *me = static_cast<QMouseEvent *>(event);
            if (me->button() == Qt::LeftButton && copyButtonIndexAt(me->position().toPoint()) >= 0)
                return true;
        } else if (event->type() == QEvent::Leave) {
            if (m_hoveredCopyFrame >= 0) {
                m_hoveredCopyFrame = -1;
                updateCopyHoverState(-1);
                viewport()->setCursor(Qt::IBeamCursor);
                viewport()->update();
            } else {
                updateCopyHoverState(-1);
            }
            if (!m_lastHoveredLink.isEmpty()) {
                m_lastHoveredLink.clear();
                emit linkHoveredUrl(QString());
            }
        }
        return QTextBrowser::eventFilter(watched, event);
    }
    return false;
}

QMouseEvent MarkdownView::remapMarginMouseEvent(const QMouseEvent *event) const
{
    const QPoint vpPos = viewport()->mapFromParent(event->position().toPoint());
    const qreal clampedX = std::clamp<qreal>(vpPos.x(), 0.0, std::max(0, viewport()->width() - 1));
    const qreal clampedY = std::clamp<qreal>(vpPos.y(), 0.0, std::max(0, viewport()->height() - 1));
    return QMouseEvent(event->type(),
                       QPointF(clampedX, clampedY),
                       event->globalPosition(),
                       event->button(),
                       event->buttons(),
                       event->modifiers());
}

void MarkdownView::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::BackButton) {
        emit navigateBackRequested();
        event->accept();
        return;
    }
    if (event->button() == Qt::ForwardButton) {
        emit navigateForwardRequested();
        event->accept();
        return;
    }
    if (!viewport()->geometry().contains(event->position().toPoint())) {
        QMouseEvent mapped = remapMarginMouseEvent(event);
        QTextBrowser::mousePressEvent(&mapped);
        return;
    }
    QTextBrowser::mousePressEvent(event);
}

void MarkdownView::mouseMoveEvent(QMouseEvent *event)
{
    if (!viewport()->geometry().contains(event->position().toPoint())) {
        if (event->buttons() != Qt::NoButton) {
            QMouseEvent mapped = remapMarginMouseEvent(event);
            QTextBrowser::mouseMoveEvent(&mapped);
        }
        return;
    }
    QTextBrowser::mouseMoveEvent(event);
}

void MarkdownView::mouseReleaseEvent(QMouseEvent *event)
{
    if (!viewport()->geometry().contains(event->position().toPoint())) {
        QMouseEvent mapped = remapMarginMouseEvent(event);
        QTextBrowser::mouseReleaseEvent(&mapped);
        return;
    }
    QTextBrowser::mouseReleaseEvent(event);
}

void MarkdownView::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (!viewport()->geometry().contains(event->position().toPoint())) {
        QMouseEvent mapped = remapMarginMouseEvent(event);
        QTextBrowser::mouseDoubleClickEvent(&mapped);
        return;
    }
    QTextBrowser::mouseDoubleClickEvent(event);
}

bool MarkdownView::handleWheelEvent(QWheelEvent *event)
{
    m_scrollAnim.stop();
    if (event->modifiers() & Qt::ControlModifier) {
        if (event->angleDelta().y() > 0)
            zoomIn();
        else if (event->angleDelta().y() < 0)
            zoomOut();
        event->accept();
        return true;
    }

    QTextBrowser::wheelEvent(event);
    if ((event->angleDelta().y() != 0 || event->pixelDelta().y() != 0) && m_scrollBar)
        m_scrollBar->reveal();
    return true;
}

bool MarkdownView::event(QEvent *event)
{
    if (event->type() == QEvent::Wheel) {
        auto *we = static_cast<QWheelEvent *>(event);
        if ((we->modifiers() & Qt::ControlModifier)
            || !viewport()->geometry().contains(we->position().toPoint())) {
            return handleWheelEvent(we);
        }
    }
    return QTextBrowser::event(event);
}

void MarkdownView::wheelEvent(QWheelEvent *event)
{
    m_scrollAnim.stop();
    if ((event->modifiers() & Qt::ControlModifier)
        || !viewport()->geometry().contains(event->position().toPoint())) {
        handleWheelEvent(event);
        return;
    }
    QTextBrowser::wheelEvent(event);
    if ((event->angleDelta().y() != 0 || event->pixelDelta().y() != 0) && m_scrollBar)
        m_scrollBar->reveal();
}

void MarkdownView::leaveEvent(QEvent *event)
{
    if (m_hoveredCopyFrame >= 0) {
        m_hoveredCopyFrame = -1;
        if (viewport()) {
            viewport()->setCursor(Qt::IBeamCursor);
            viewport()->update();
        }
    }
    if (!m_lastHoveredLink.isEmpty()) {
        m_lastHoveredLink.clear();
        emit linkHoveredUrl(QString());
    }
    QTextBrowser::leaveEvent(event);
}
