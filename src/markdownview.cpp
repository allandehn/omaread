#include "markdownview.h"

#include <QAbstractTextDocumentLayout>
#include <QApplication>
#include <QClipboard>
#include <QEasingCurve>
#include <QEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QResizeEvent>
#include <QScrollBar>
#include <QStyle>
#include <QStyleOptionSlider>
#include <QTextBlock>
#include <QTextFrame>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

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
        if (m_hoveredCodeFrame >= 0)
            updateHoverCopyButton(viewport()->mapFromGlobal(QCursor::pos()));
    });

    connect(this, &QTextBrowser::anchorClicked, this, &MarkdownView::handleAnchorClick);
    connect(this, qOverload<const QUrl &>(&QTextBrowser::highlighted), this, [this](const QUrl &url) {
        const QString s = url.toString();
        if (s != m_lastHoveredLink) {
            m_lastHoveredLink = s;
            emit linkHoveredUrl(s);
        }
    });

    m_copyButton = new QPushButton(m_copyLabel, viewport());
    m_copyButton->setCursor(Qt::PointingHandCursor);
    m_copyButton->setFocusPolicy(Qt::NoFocus);
    m_copyButton->hide();
    connect(m_copyButton, &QPushButton::clicked, this, [this] {
        if (m_hoveredCodeFrame >= 0 && m_hoveredCodeFrame < m_frames.size()) {
            const auto &df = m_frames.at(m_hoveredCodeFrame);
            if (df.kind == DecoratedFrame::Kind::CodeBlock) {
                QApplication::clipboard()->setText(df.rawCode);
                m_copyButton->setText(m_copiedLabel);
                m_copyButton->adjustSize();
                m_copyResetTimer.start();
                emit codeCopied();
            }
        }
    });
    m_copyResetTimer.setSingleShot(true);
    m_copyResetTimer.setInterval(1200);
    connect(&m_copyResetTimer, &QTimer::timeout, this, [this] {
        m_copyButton->setText(m_copyLabel);
        m_copyButton->adjustSize();
        updateHoverCopyButton(viewport()->mapFromGlobal(QCursor::pos()));
    });

    applyPaletteToWidget();
    updateViewportMargins();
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

    const int pillRadius = std::min(4, m_radius);
    m_copyButton->setStyleSheet(
        QStringLiteral(
            "QPushButton {"
            "  background-color: %1;"
            "  color: %2;"
            "  border: 1px solid %3;"
            "  border-radius: %4px;"
            "  padding: 2px 8px;"
            "  font-size: 11px;"
            "}"
            "QPushButton:hover {"
            "  border-color: %5;"
            "  color: %6;"
            "}")
            .arg(m_palette.overlayBackground.name(QColor::HexArgb),
                 m_palette.darkForeground.name(),
                 m_palette.border.name(),
                 QString::number(pillRadius),
                 m_palette.accent.name(),
                 m_palette.brightForeground.name()));
    m_copyButton->adjustSize();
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

void MarkdownView::setUiStrings(const QString &copyLabel, const QString &copiedLabel)
{
    m_copyLabel = copyLabel;
    m_copiedLabel = copiedLabel;
    if (!m_copyResetTimer.isActive()) {
        m_copyButton->setText(m_copyLabel);
        m_copyButton->adjustSize();
    }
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
    m_hoveredCodeFrame = -1;
    m_copyButton->hide();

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
}

void MarkdownView::zoomOut()
{
    const double next = std::max(0.6, std::round((m_zoomFactor - 0.1) * 10.0) / 10.0);
    if (qFuzzyCompare(next, m_zoomFactor))
        return;
    m_zoomFactor = next;
    rebuildDocument(true, -1);
}

void MarkdownView::resetZoom()
{
    if (qFuzzyCompare(m_zoomFactor, 1.0))
        return;
    m_zoomFactor = 1.0;
    rebuildDocument(true, -1);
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

void MarkdownView::paintEvent(QPaintEvent *event)
{
    QPainter p(viewport());
    p.fillRect(event->rect(), m_palette.background);

    if (document()) {
        p.save();
        p.setRenderHint(QPainter::Antialiasing, true);

        const qreal scrollX = horizontalScrollBar()->value();
        const qreal scrollY = verticalScrollBar()->value();
        p.translate(-scrollX, -scrollY);

        const QRectF visibleDocRect = QRectF(event->rect()).translated(scrollX, scrollY).adjusted(-8, -8, 8, 8);
        auto *layout = document()->documentLayout();
        const int cardRadius = std::min(6, m_radius);

        for (int i = 0; i < m_frames.size(); ++i) {
            const auto &df = m_frames.at(i);
            if (!df.frame)
                continue;
            const QTextFrameFormat ff = df.frame->frameFormat();
            QRectF r = layout->frameBoundingRect(df.frame);
            r.adjust(0.0, ff.topMargin(), 0.0, -ff.bottomMargin());
            if (!r.isValid() || !r.intersects(visibleDocRect))
                continue;

            // Clamp width to viewport width so cards stay neatly aligned.
            r.setLeft(0.0);
            r.setRight(viewport()->width() - 1.0);

            if (df.kind == DecoratedFrame::Kind::CodeBlock) {
                p.setPen(QPen(m_palette.border, 1.0));
                p.setBrush(m_palette.codeBackground);
                if (cardRadius > 0)
                    p.drawRoundedRect(r.adjusted(0.5, 0.5, -0.5, -0.5), cardRadius, cardRadius);
                else
                    p.drawRect(r.adjusted(0.5, 0.5, -0.5, -0.5));

                if (!df.language.isEmpty() && m_hoveredCodeFrame != i) {
                    QFont langFont = font();
                    langFont.setPointSizeF(9.0);
                    langFont.setWeight(QFont::Medium);
                    p.setFont(langFont);
                    const QFontMetrics fm(langFont);
                    const int tw = fm.horizontalAdvance(df.language);
                    const QRectF pillRect(r.right() - tw - 22.0, r.top() + 8.0, tw + 12.0, 18.0);
                    p.setPen(Qt::NoPen);
                    p.setBrush(m_palette.codeBackground);
                    p.drawRect(pillRect);
                    p.setPen(m_palette.darkForeground);
                    p.drawText(pillRect, Qt::AlignCenter, df.language);
                }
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
}

void MarkdownView::updateHoverCopyButton(const QPoint &viewportPos)
{
    if (!document() || (QApplication::mouseButtons() != Qt::NoButton)) {
        if (m_copyButton->isVisible())
            m_copyButton->hide();
        return;
    }

    const qreal scrollX = horizontalScrollBar()->value();
    const qreal scrollY = verticalScrollBar()->value();
    const QPointF docPos = QPointF(viewportPos) + QPointF(scrollX, scrollY);
    auto *layout = document()->documentLayout();

    int matchedIndex = -1;
    QRectF matchedViewportRect;
    for (int i = 0; i < m_frames.size(); ++i) {
        const auto &df = m_frames.at(i);
        if (df.kind != DecoratedFrame::Kind::CodeBlock || !df.frame)
            continue;
        const QTextFrameFormat ff = df.frame->frameFormat();
        QRectF r = layout->frameBoundingRect(df.frame);
        r.adjust(0.0, ff.topMargin(), 0.0, -ff.bottomMargin());
        r.setLeft(0.0);
        r.setRight(viewport()->width() - 1.0);
        if (r.contains(docPos)) {
            matchedIndex = i;
            matchedViewportRect = r.translated(-scrollX, -scrollY);
            break;
        }
    }

    if (matchedIndex < 0) {
        m_hoveredCodeFrame = -1;
        m_copyButton->hide();
        return;
    }

    if (matchedIndex != m_hoveredCodeFrame) {
        m_hoveredCodeFrame = matchedIndex;
        m_copyResetTimer.stop();
        m_copyButton->setText(m_copyLabel);
        m_copyButton->adjustSize();
    }

    const int btnW = m_copyButton->width();
    const int btnH = m_copyButton->height();
    const int x = std::max(8, static_cast<int>(matchedViewportRect.right()) - btnW - 8);
    const int minY = std::max(6, static_cast<int>(matchedViewportRect.top()) + 6);
    const int maxY = std::max(minY, static_cast<int>(matchedViewportRect.bottom()) - btnH - 6);
    const int y = std::clamp(6, minY, maxY);

    m_copyButton->move(x, y);
    if (!m_copyButton->isVisible())
        m_copyButton->show();
}

bool MarkdownView::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == viewport()) {
        if (event->type() == QEvent::Wheel) {
            auto *we = static_cast<QWheelEvent *>(event);
            if (we->modifiers() & Qt::ControlModifier)
                return handleWheelEvent(we);
        } else if (event->type() == QEvent::MouseMove) {
            auto *me = static_cast<QMouseEvent *>(event);
            updateHoverCopyButton(me->position().toPoint());
        } else if (event->type() == QEvent::Leave) {
            m_hoveredCodeFrame = -1;
            m_copyButton->hide();
            if (!m_lastHoveredLink.isEmpty()) {
                m_lastHoveredLink.clear();
                emit linkHoveredUrl(QString());
            }
        }
    }
    return QTextBrowser::eventFilter(watched, event);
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
    m_hoveredCodeFrame = -1;
    m_copyButton->hide();
    if (!m_lastHoveredLink.isEmpty()) {
        m_lastHoveredLink.clear();
        emit linkHoveredUrl(QString());
    }
    QTextBrowser::leaveEvent(event);
}
