#include "overlays.h"

#include "markdown.h"
#include "usage.h"

#include <QEvent>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QResizeEvent>
#include <QSvgRenderer>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace {

QIcon renderHelpSvgIcon(const QColor &stroke)
{
    const QByteArray svg = QStringLiteral(
        "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' "
        "stroke='%1' stroke-width='1.75' stroke-linecap='round' stroke-linejoin='round'>"
        "<circle cx='12' cy='12' r='9.5'/>"
        "<path d='M9.4 9.2a2.7 2.7 0 0 1 5.2.9c0 1.8-2.6 2.2-2.6 3.9'/>"
        "<circle cx='12' cy='17.3' r='0.8' fill='%1' stroke='none'/>"
        "</svg>")
                               .arg(stroke.name())
                               .toUtf8();

    QPixmap pixmap(40, 40);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    QSvgRenderer renderer(svg);
    renderer.render(&painter, QRectF(0, 0, 40, 40));
    pixmap.setDevicePixelRatio(2.0);
    return QIcon(pixmap);
}

QString qssFontFamily(const QString &family)
{
    QString escaped = family;
    escaped.replace(QLatin1Char('\''), QLatin1String("\\'"));
    return escaped;
}

} // namespace

FindPill::FindPill(QWidget *parent)
    : QFrame(parent),
      m_palette(Theme::defaultPalette())
{
    setObjectName(QStringLiteral("FindPill"));
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(10, 6, 8, 6);
    layout->setSpacing(6);

    m_input = new QLineEdit(this);
    m_input->setMinimumWidth(190);
    m_input->setMaximumWidth(260);
    m_input->setFrame(false);
    m_input->installEventFilter(this);

    m_countLabel = new QLabel(this);
    m_countLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_countLabel->setMinimumWidth(56);

    m_prevButton = new QPushButton(QStringLiteral("↑"), this);
    m_prevButton->setFixedSize(24, 24);
    m_prevButton->setCursor(Qt::PointingHandCursor);
    m_prevButton->setFocusPolicy(Qt::NoFocus);

    m_nextButton = new QPushButton(QStringLiteral("↓"), this);
    m_nextButton->setFixedSize(24, 24);
    m_nextButton->setCursor(Qt::PointingHandCursor);
    m_nextButton->setFocusPolicy(Qt::NoFocus);

    m_closeButton = new QPushButton(QStringLiteral("×"), this);
    m_closeButton->setFixedSize(24, 24);
    m_closeButton->setCursor(Qt::PointingHandCursor);
    m_closeButton->setFocusPolicy(Qt::NoFocus);

    layout->addWidget(m_input);
    layout->addWidget(m_countLabel);
    layout->addWidget(m_prevButton);
    layout->addWidget(m_nextButton);
    layout->addWidget(m_closeButton);

    connect(m_input, &QLineEdit::textChanged, this, &FindPill::queryChanged);
    connect(m_prevButton, &QPushButton::clicked, this, &FindPill::previousRequested);
    connect(m_nextButton, &QPushButton::clicked, this, &FindPill::nextRequested);
    connect(m_closeButton, &QPushButton::clicked, this, &FindPill::closeRequested);

    retranslate();
    applyTheme(m_palette, 0);
    hide();
}

void FindPill::retranslate()
{
    m_input->setPlaceholderText(tr("Find in document…"));
    m_prevButton->setToolTip(tr("Previous match"));
    m_nextButton->setToolTip(tr("Next match"));
    m_closeButton->setToolTip(tr("Close find"));
    updateMatchLabel();
}

void FindPill::openAndFocus()
{
    show();
    raise();
    m_input->setFocus(Qt::ShortcutFocusReason);
    m_input->selectAll();
    adjustSize();
}

bool FindPill::hasInputFocus() const
{
    return isVisible() && m_input->hasFocus();
}

void FindPill::setMatchState(int currentOneBased, int totalCount)
{
    m_current = currentOneBased;
    m_total = totalCount;
    updateMatchLabel();
    adjustSize();
}

void FindPill::updateMatchLabel()
{
    if (m_input->text().isEmpty()) {
        m_countLabel->clear();
        return;
    }
    if (m_total <= 0) {
        m_countLabel->setText(tr("No matches"));
        return;
    }
    m_countLabel->setText(tr("%1 of %2").arg(m_current).arg(m_total));
}

bool FindPill::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_input) {
        if (event->type() == QEvent::FocusIn)
            emit inputFocusChanged(true);
        else if (event->type() == QEvent::FocusOut)
            emit inputFocusChanged(false);
        else if (event->type() == QEvent::KeyPress) {
            auto *ke = static_cast<QKeyEvent *>(event);
            if (ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter) {
                if (ke->modifiers() & Qt::ShiftModifier)
                    emit previousRequested();
                else
                    emit nextRequested();
                return true;
            }
            if (ke->key() == Qt::Key_Escape) {
                emit closeRequested();
                return true;
            }
        }
    }
    return QFrame::eventFilter(watched, event);
}

void FindPill::applyTheme(const ThemePalette &palette, int radius)
{
    m_palette = palette;
    const int cardRadius = std::min(6, radius);
    const int btnRadius = std::min(4, radius);
    setStyleSheet(
        QStringLiteral(
            "#FindPill {"
            "  background-color: %1;"
            "  border: 1px solid %2;"
            "  border-radius: %3px;"
            "}"
            "#FindPill QLineEdit {"
            "  background: transparent;"
            "  color: %4;"
            "  selection-background-color: %5;"
            "  selection-color: %6;"
            "  font-size: 13px;"
            "}"
            "#FindPill QLabel {"
            "  color: %7;"
            "  font-size: 12px;"
            "}"
            "#FindPill QPushButton {"
            "  background: transparent;"
            "  color: %7;"
            "  border: none;"
            "  border-radius: %8px;"
            "  font-size: 13px;"
            "}"
            "#FindPill QPushButton:hover {"
            "  background-color: %9;"
            "  color: %6;"
            "}")
            .arg(palette.overlayBackground.name(QColor::HexArgb),
                 palette.overlayBorder.name(),
                 QString::number(cardRadius),
                 palette.foreground.name(),
                 palette.selection.name(),
                 palette.brightForeground.name(),
                 palette.darkForeground.name(),
                 QString::number(btnRadius),
                 palette.inlineCodeBackground.name()));
    adjustSize();
}

ShortcutsOverlay::ShortcutsOverlay(QWidget *parent)
    : QWidget(parent),
      m_palette(Theme::defaultPalette())
{
    auto *outer = new QVBoxLayout(this);
    outer->setAlignment(Qt::AlignCenter);
    outer->setContentsMargins(24, 24, 24, 24);

    m_card = new QFrame(this);
    m_card->setObjectName(QStringLiteral("ShortcutsCard"));
    m_card->setMaximumWidth(520);

    auto *cardLayout = new QVBoxLayout(m_card);
    cardLayout->setContentsMargins(24, 20, 24, 20);
    cardLayout->setSpacing(14);

    m_titleLabel = new QLabel(m_card);
    m_titleLabel->setObjectName(QStringLiteral("ShortcutsTitle"));
    cardLayout->addWidget(m_titleLabel);

    auto *grid = new QGridLayout();
    grid->setHorizontalSpacing(24);
    grid->setVerticalSpacing(8);

    static const char *kShortcutKeys[] = {
        "j / k  ·  ↓ / ↑",
        "Space / Shift+Space",
        "g / G  ·  Home / End",
        "/  ·  Ctrl+F",
        "Enter / Shift+Enter",
        "Ctrl+C",
        "Ctrl+Shift+C",
        "Ctrl+V",
        "Ctrl++ / - / 0",
        "Ctrl+O",
        "Alt+← / →",
        "?",
        "Esc",
        "q",
    };

    for (int i = 0; i < static_cast<int>(std::size(kShortcutKeys)); ++i) {
        auto *keyLbl = new QLabel(QString::fromUtf8(kShortcutKeys[i]), m_card);
        keyLbl->setObjectName(QStringLiteral("ShortcutKey"));
        auto *descLbl = new QLabel(m_card);
        descLbl->setObjectName(QStringLiteral("ShortcutDesc"));
        grid->addWidget(keyLbl, i, 0);
        grid->addWidget(descLbl, i, 1);
        m_rows.append(RowWidgets{keyLbl, descLbl});
    }

    cardLayout->addLayout(grid);
    outer->addWidget(m_card);

    retranslate();
    applyTheme(m_palette, 0);
    hide();
}

void ShortcutsOverlay::retranslate()
{
    m_titleLabel->setText(tr("Keyboard Shortcuts"));
    const QStringList descs = {
        tr("Scroll line down / up"),
        tr("Page down / up"),
        tr("Jump to top / bottom"),
        tr("Find in document"),
        tr("Next / previous match"),
        tr("Copy selection"),
        tr("Copy raw Markdown"),
        tr("Open path or Markdown from clipboard"),
        tr("Zoom in / out / reset"),
        tr("Open Markdown file"),
        tr("History back / forward"),
        tr("Toggle this help"),
        tr("Close overlay or quit"),
        tr("Quit"),
    };
    for (int i = 0; i < m_rows.size() && i < descs.size(); ++i)
        m_rows.at(i).descLabel->setText(descs.at(i));
    m_card->adjustSize();
}

void ShortcutsOverlay::setZoomFactor(double zoomFactor)
{
    if (qFuzzyCompare(m_zoomFactor, zoomFactor))
        return;
    m_zoomFactor = zoomFactor;
    applyTheme(m_palette, m_radius);
}

double ShortcutsOverlay::fontScale() const
{
    return std::clamp(m_zoomFactor, 0.85, 1.4);
}

QString ShortcutsOverlay::descriptionFontFamily() const
{
    return m_rows.isEmpty() ? QString() : m_rows.first().descLabel->font().family();
}

void ShortcutsOverlay::applyTheme(const ThemePalette &palette, int radius)
{
    m_palette = palette;
    m_radius = radius;
    const int cardRadius = std::min(6, radius);
    const int keyRadius = std::min(4, radius);
    const double scale = fontScale();
    const QString sansFamily = MarkdownRenderer::resolvedSansFontFamily();
    const QString monoFamily = MarkdownRenderer::resolvedMonoFontFamily();

    QFont titleFont(sansFamily);
    titleFont.setPointSizeF(13.5 * scale);
    titleFont.setWeight(QFont::DemiBold);
    m_titleLabel->setFont(titleFont);

    QFont keyFont(monoFamily);
    keyFont.setPointSizeF(10.5 * scale);

    QFont descFont(sansFamily);
    descFont.setPointSizeF(11.5 * scale);

    for (const RowWidgets &row : m_rows) {
        row.keyLabel->setFont(keyFont);
        row.descLabel->setFont(descFont);
    }

    m_card->setMaximumWidth(static_cast<int>(std::lround(560.0 * scale)));
    m_card->setStyleSheet(
        QStringLiteral(
            "#ShortcutsCard {"
            "  background-color: %1;"
            "  border: 1px solid %2;"
            "  border-radius: %3px;"
            "}"
            "#ShortcutsTitle {"
            "  color: %4;"
            "  font-family: '%5';"
            "  font-size: %6pt;"
            "  font-weight: 600;"
            "}"
            "#ShortcutKey {"
            "  background-color: %7;"
            "  color: %8;"
            "  border-radius: %9px;"
            "  padding: 2px 8px;"
            "  font-family: '%10';"
            "  font-size: %11pt;"
            "}"
            "#ShortcutDesc {"
            "  color: %12;"
            "  font-family: '%5';"
            "  font-size: %13pt;"
            "}")
            .arg(palette.overlayBackground.name(QColor::HexArgb),
                 palette.overlayBorder.name(),
                 QString::number(cardRadius),
                 palette.brightForeground.name(),
                 qssFontFamily(sansFamily),
                 QString::number(13.5 * scale, 'f', 1),
                 palette.inlineCodeBackground.name(),
                 palette.accent.name(),
                 QString::number(keyRadius),
                 qssFontFamily(monoFamily),
                 QString::number(10.5 * scale, 'f', 1),
                 palette.foreground.name(),
                 QString::number(11.5 * scale, 'f', 1)));
    m_card->adjustSize();
    update();
}

void ShortcutsOverlay::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    QColor scrim = m_palette.isDark ? QColor(0, 0, 0, 128) : QColor(0, 0, 0, 72);
    p.fillRect(rect(), scrim);
}

void ShortcutsOverlay::mousePressEvent(QMouseEvent *event)
{
    if (!m_card->geometry().contains(event->pos()))
        emit closeRequested();
    else
        QWidget::mousePressEvent(event);
}

NoticeOverlay::NoticeOverlay(QWidget *parent)
    : QWidget(parent),
      m_palette(Theme::defaultPalette())
{
    auto *outer = new QVBoxLayout(this);
    outer->setAlignment(Qt::AlignCenter);
    outer->setContentsMargins(24, 24, 24, 24);

    m_card = new QFrame(this);
    m_card->setObjectName(QStringLiteral("NoticeCard"));
    m_card->setMaximumWidth(460);

    auto *cardLayout = new QVBoxLayout(m_card);
    cardLayout->setContentsMargins(24, 20, 24, 18);
    cardLayout->setSpacing(12);

    m_titleLabel = new QLabel(m_card);
    m_titleLabel->setObjectName(QStringLiteral("NoticeTitle"));
    m_titleLabel->setWordWrap(true);
    cardLayout->addWidget(m_titleLabel);

    m_bodyLabel = new QLabel(m_card);
    m_bodyLabel->setObjectName(QStringLiteral("NoticeBody"));
    m_bodyLabel->setWordWrap(true);
    cardLayout->addWidget(m_bodyLabel);

    m_listLabel = new QLabel(m_card);
    m_listLabel->setObjectName(QStringLiteral("NoticeList"));
    m_listLabel->setWordWrap(true);
    m_listLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    cardLayout->addWidget(m_listLabel);

    auto *footer = new QHBoxLayout();
    footer->setContentsMargins(0, 4, 0, 0);
    footer->setSpacing(12);

    m_hintLabel = new QLabel(m_card);
    m_hintLabel->setObjectName(QStringLiteral("NoticeHint"));
    footer->addWidget(m_hintLabel);
    footer->addStretch();

    m_okButton = new QPushButton(m_card);
    m_okButton->setObjectName(QStringLiteral("NoticeOkButton"));
    m_okButton->setCursor(Qt::PointingHandCursor);
    m_okButton->setAutoDefault(true);
    m_okButton->setDefault(true);
    footer->addWidget(m_okButton);

    cardLayout->addLayout(footer);
    outer->addWidget(m_card);

    connect(m_okButton, &QPushButton::clicked, this, &NoticeOverlay::closeRequested);

    retranslate();
    applyTheme(m_palette, 0);
    hide();
}

QString NoticeOverlay::titleText() const
{
    return m_titleLabel->text();
}

double NoticeOverlay::fontScale() const
{
    return std::clamp(m_zoomFactor, 0.85, 1.4);
}

void NoticeOverlay::setZoomFactor(double zoomFactor)
{
    if (qFuzzyCompare(m_zoomFactor, zoomFactor))
        return;
    m_zoomFactor = zoomFactor;
    applyTheme(m_palette, m_radius);
}

void NoticeOverlay::showDropLimitNotice(int openedCount, int totalCount, const QStringList &skippedNames)
{
    m_openedCount = openedCount;
    m_totalCount = totalCount;
    m_skippedNames = skippedNames;
    refreshText();
    applyTheme(m_palette, m_radius);
    show();
    raise();
    m_okButton->setFocus();
}

void NoticeOverlay::retranslate()
{
    refreshText();
}

void NoticeOverlay::refreshText()
{
    m_hintLabel->setText(tr("Esc to dismiss"));
    m_okButton->setText(tr("OK"));

    if (m_totalCount <= 0) {
        m_titleLabel->clear();
        m_bodyLabel->clear();
        m_listLabel->clear();
        m_card->adjustSize();
        return;
    }

    m_titleLabel->setText(tr("Opened %1 of %2 files").arg(m_openedCount).arg(m_totalCount));
    m_bodyLabel->setText(tr("Up to %1 files can be opened at once. Not opened:").arg(m_openedCount));

    constexpr int kMaxListed = 6;
    QStringList lines;
    const int listed = std::min<int>(m_skippedNames.size(), kMaxListed);
    for (int i = 0; i < listed; ++i)
        lines.append(m_skippedNames.at(i));
    if (m_skippedNames.size() > kMaxListed)
        lines.append(tr("and %1 more").arg(m_skippedNames.size() - kMaxListed));

    m_listLabel->setText(lines.join(QLatin1Char('\n')));
    m_listLabel->setVisible(!lines.isEmpty());
    m_card->adjustSize();
}

void NoticeOverlay::applyTheme(const ThemePalette &palette, int radius)
{
    m_palette = palette;
    m_radius = radius;
    const int cardRadius = std::min(6, radius);
    const int btnRadius = std::min(4, radius);
    const double scale = fontScale();
    const QString sansFamily = MarkdownRenderer::resolvedSansFontFamily();
    const QString monoFamily = MarkdownRenderer::resolvedMonoFontFamily();

    QFont titleFont(sansFamily);
    titleFont.setPointSizeF(13.5 * scale);
    titleFont.setWeight(QFont::DemiBold);
    m_titleLabel->setFont(titleFont);

    QFont bodyFont(sansFamily);
    bodyFont.setPointSizeF(11.0 * scale);
    m_bodyLabel->setFont(bodyFont);

    QFont listFont(monoFamily);
    listFont.setPointSizeF(10.5 * scale);
    m_listLabel->setFont(listFont);

    QFont hintFont(sansFamily);
    hintFont.setPointSizeF(10.0 * scale);
    m_hintLabel->setFont(hintFont);

    QFont okFont(sansFamily);
    okFont.setPointSizeF(11.0 * scale);
    okFont.setWeight(QFont::DemiBold);
    m_okButton->setFont(okFont);

    QColor hoverBg = palette.inlineCodeBackground;
    hoverBg = palette.isDark ? hoverBg.lighter(120) : hoverBg.darker(106);

    m_card->setMaximumWidth(static_cast<int>(std::lround(460.0 * scale)));
    m_card->setStyleSheet(
        QStringLiteral(
            "#NoticeCard {"
            "  background-color: %1;"
            "  border: 1px solid %2;"
            "  border-radius: %3px;"
            "}"
            "#NoticeTitle {"
            "  color: %4;"
            "  font-family: '%5';"
            "  font-size: %6pt;"
            "  font-weight: 600;"
            "}"
            "#NoticeBody {"
            "  color: %7;"
            "  font-family: '%5';"
            "  font-size: %8pt;"
            "}"
            "#NoticeList {"
            "  background-color: %9;"
            "  color: %7;"
            "  border-radius: %10px;"
            "  padding: 8px 12px;"
            "  font-family: '%11';"
            "  font-size: %12pt;"
            "}"
            "#NoticeHint {"
            "  color: %13;"
            "  font-family: '%5';"
            "  font-size: %14pt;"
            "}"
            "#NoticeOkButton {"
            "  background-color: %9;"
            "  color: %15;"
            "  border: 1px solid %2;"
            "  border-radius: %10px;"
            "  padding: 6px 18px;"
            "  font-family: '%5';"
            "  font-size: %8pt;"
            "  font-weight: 600;"
            "}"
            "#NoticeOkButton:hover, #NoticeOkButton:focus {"
            "  background-color: %16;"
            "  border-color: %17;"
            "}")
            .arg(palette.overlayBackground.name(QColor::HexArgb),
                 palette.overlayBorder.name(),
                 QString::number(cardRadius),
                 palette.orange.name(),
                 qssFontFamily(sansFamily),
                 QString::number(13.5 * scale, 'f', 1),
                 palette.foreground.name(),
                 QString::number(11.0 * scale, 'f', 1),
                 palette.inlineCodeBackground.name(),
                 QString::number(btnRadius),
                 qssFontFamily(monoFamily),
                 QString::number(10.5 * scale, 'f', 1),
                 palette.darkForeground.name(),
                 QString::number(10.0 * scale, 'f', 1),
                 palette.brightForeground.name(),
                 hoverBg.name(),
                 palette.accent.name()));
    m_card->adjustSize();
    update();
}

void NoticeOverlay::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    QColor scrim = m_palette.isDark ? QColor(0, 0, 0, 128) : QColor(0, 0, 0, 72);
    p.fillRect(rect(), scrim);
}

void NoticeOverlay::mousePressEvent(QMouseEvent *event)
{
    if (!m_card->geometry().contains(event->pos()))
        emit closeRequested();
    else
        QWidget::mousePressEvent(event);
}

void NoticeOverlay::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape
        || event->key() == Qt::Key_Return
        || event->key() == Qt::Key_Enter) {
        emit closeRequested();
        event->accept();
        return;
    }
    QWidget::keyPressEvent(event);
}

LinkPreviewPill::LinkPreviewPill(QWidget *parent)
    : QLabel(parent)
{
    setObjectName(QStringLiteral("LinkPreviewPill"));
    setContentsMargins(10, 4, 10, 4);
    applyTheme(Theme::defaultPalette(), 0);
    hide();
}

void LinkPreviewPill::applyTheme(const ThemePalette &palette, int radius)
{
    const int pillRadius = std::min(4, radius);
    setStyleSheet(
        QStringLiteral(
            "#LinkPreviewPill {"
            "  background-color: %1;"
            "  color: %2;"
            "  border: 1px solid %3;"
            "  border-radius: %4px;"
            "  font-size: 12px;"
            "}")
            .arg(palette.overlayBackground.name(QColor::HexArgb),
                 palette.darkForeground.name(),
                 palette.border.name(),
                 QString::number(pillRadius)));
    adjustSize();
}

void LinkPreviewPill::showUrl(const QString &url, int maxWidth)
{
    if (url.isEmpty()) {
        hide();
        return;
    }
    const QString elided = fontMetrics().elidedText(url, Qt::ElideMiddle, std::max(120, maxWidth - 24));
    setText(elided);
    adjustSize();
    show();
    raise();
}

ToastPill::ToastPill(QWidget *parent)
    : QLabel(parent)
{
    setObjectName(QStringLiteral("ToastPill"));
    setContentsMargins(14, 6, 14, 6);
    setAlignment(Qt::AlignCenter);
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, &QWidget::hide);
    applyTheme(Theme::defaultPalette(), 0);
    hide();
}

void ToastPill::applyTheme(const ThemePalette &palette, int radius)
{
    const int pillRadius = std::min(6, radius);
    setStyleSheet(
        QStringLiteral(
            "#ToastPill {"
            "  background-color: %1;"
            "  color: %2;"
            "  border: 1px solid %3;"
            "  border-radius: %4px;"
            "  font-size: 12px;"
            "}")
            .arg(palette.overlayBackground.name(QColor::HexArgb),
                 palette.brightForeground.name(),
                 palette.accent.name(),
                 QString::number(pillRadius)));
    adjustSize();
}

void ToastPill::showMessage(const QString &text, int durationMs)
{
    setText(text);
    adjustSize();
    show();
    raise();
    m_timer.start(durationMs);
}

EmptyStateWidget::EmptyStateWidget(QWidget *parent)
    : QWidget(parent),
      m_palette(Theme::defaultPalette())
{
    auto *outerLayout = new QVBoxLayout(this);
    outerLayout->setAlignment(Qt::AlignCenter);
    outerLayout->setContentsMargins(32, 32, 32, 32);

    m_stackContainer = new QWidget(this);
    auto *stackLayout = new QVBoxLayout(m_stackContainer);
    stackLayout->setContentsMargins(0, 0, 0, 0);
    stackLayout->setSpacing(12);

    auto makeOptionCard = [this, stackLayout](const QString &objectName, bool clickable,
                                              bool interactive, QFrame *&cardOut, QLabel *&rowOut) {
        cardOut = new QFrame(m_stackContainer);
        cardOut->setObjectName(objectName);
        if (clickable)
            cardOut->setCursor(Qt::PointingHandCursor);
        if (interactive)
            cardOut->installEventFilter(this);

        auto *cardLayout = new QHBoxLayout(cardOut);
        cardLayout->setContentsMargins(18, 12, 18, 12);

        rowOut = new QLabel(cardOut);
        rowOut->setTextFormat(Qt::RichText);
        rowOut->setAlignment(Qt::AlignCenter);
        rowOut->setWordWrap(true);
        rowOut->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        cardLayout->addWidget(rowOut);

        stackLayout->addWidget(cardOut);
    };

    makeOptionCard(QStringLiteral("EmptyActionCard"), true, true, m_openCard, m_openRow);
    makeOptionCard(QStringLiteral("EmptyOptionCard"), false, false, m_dropCard, m_dropRow);
    makeOptionCard(QStringLiteral("EmptyActionCard"), true, true, m_pasteCard, m_pasteRow);
    makeOptionCard(QStringLiteral("EmptyCliCard"), false, true, m_cliCard, m_cliRow);
    outerLayout->addWidget(m_stackContainer);

    m_tooltip = new ThemedTooltip(this);

    m_helpButton = new QPushButton(this);
    m_helpButton->setObjectName(QStringLiteral("EmptyHelpButton"));
    m_helpButton->setFixedSize(34, 34);
    m_helpButton->setIconSize(QSize(20, 20));
    m_helpButton->setCursor(Qt::PointingHandCursor);
    m_helpButton->setFocusPolicy(Qt::NoFocus);
    m_helpButton->installEventFilter(this);
    connect(m_helpButton, &QPushButton::clicked, this, [this] {
        m_tooltip->hideImmediately();
        emit helpRequested();
    });

    retranslate();
    applyTheme(m_palette, 0);
    updateStackWidth();
    positionHelpButton();
}

ThemedTooltip::ThemedTooltip(QWidget *parent)
    : QWidget(parent),
      m_palette(Theme::defaultPalette())
{
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    setAutoFillBackground(false);

    m_delayTimer.setSingleShot(true);
    m_delayTimer.setInterval(kDelayMs);
    connect(&m_delayTimer, &QTimer::timeout, this, &ThemedTooltip::startFadeIn);

    m_warmTimer.setSingleShot(true);
    m_warmTimer.setInterval(kWarmMs);

    connect(&m_fadeAnim, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) {
        m_opacity = v.toReal();
        update();
    });
    connect(&m_fadeAnim, &QVariantAnimation::finished, this, [this] {
        if (m_targetOpacity <= 0.0 && m_opacity <= 0.005)
            hide();
    });

    hide();
}

void ThemedTooltip::applyTheme(const ThemePalette &palette, int radius)
{
    m_palette = palette;
    m_radius = radius;
    if (isVisible()) {
        updatePositionAndSize();
        update();
    }
}

QFont ThemedTooltip::resolvedFont() const
{
    QFont f(m_monospace ? MarkdownRenderer::resolvedMonoFontFamily()
                        : MarkdownRenderer::resolvedSansFontFamily());
    f.setPointSizeF(9.5);
    if (!m_monospace)
        f.setWeight(QFont::Medium);
    return f;
}

void ThemedTooltip::updatePositionAndSize()
{
    if (!parentWidget() || m_text.isEmpty())
        return;

    const QFont f = resolvedFont();
    const QFontMetrics fm(f);
    const QRect bounds = fm.boundingRect(QRect(0, 0, 2000, 2000), Qt::AlignLeft | Qt::TextExpandTabs, m_text);
    const int pw = bounds.width() + 24;
    const int ph = bounds.height() + 16;
    resize(pw, ph);

    const int parentW = parentWidget()->width();
    const int parentH = parentWidget()->height();
    int x = m_rightAlign
                ? (m_anchorRect.right() + 1 - pw)
                : (m_anchorRect.center().x() - pw / 2);
    int y = m_preferAbove
                ? (m_anchorRect.top() - ph - 8)
                : (m_anchorRect.bottom() + 1 + 8);
    if (m_preferAbove && y < 16)
        y = m_anchorRect.bottom() + 1 + 8;
    else if (!m_preferAbove && y + ph > parentH - 16)
        y = m_anchorRect.top() - ph - 8;

    x = std::clamp(x, 16, std::max(16, parentW - pw - 16));
    y = std::clamp(y, 16, std::max(16, parentH - ph - 16));
    move(x, y);
}

void ThemedTooltip::scheduleShow(const QString &text, const QRect &anchorRect, bool preferAbove,
                                 bool rightAlign, bool monospace)
{
    m_text = text;
    m_anchorRect = anchorRect;
    m_preferAbove = preferAbove;
    m_rightAlign = rightAlign;
    m_monospace = monospace;
    if (m_text.isEmpty()) {
        hideAnimated();
        return;
    }

    updatePositionAndSize();
    if (m_opacity > 0.01 || m_warmTimer.isActive()) {
        m_delayTimer.stop();
        startFadeIn();
    } else {
        m_delayTimer.start(kDelayMs);
    }
}

void ThemedTooltip::startFadeIn()
{
    if (m_text.isEmpty())
        return;
    m_warmTimer.stop();
    updatePositionAndSize();
    show();
    raise();
    if (m_opacity >= 0.999)
        return;
    if (m_fadeAnim.state() == QAbstractAnimation::Running && m_targetOpacity >= 1.0)
        return;

    m_targetOpacity = 1.0;
    m_fadeAnim.stop();
    m_fadeAnim.setEasingCurve(QEasingCurve::OutCubic);
    m_fadeAnim.setDuration(std::max(25, static_cast<int>(std::lround(kFadeInMs * (1.0 - m_opacity)))));
    m_fadeAnim.setStartValue(m_opacity);
    m_fadeAnim.setEndValue(1.0);
    m_fadeAnim.start();
}

void ThemedTooltip::hideAnimated()
{
    m_delayTimer.stop();
    if (m_opacity <= 0.005) {
        hide();
        return;
    }
    m_warmTimer.start(kWarmMs);
    if (m_fadeAnim.state() == QAbstractAnimation::Running && m_targetOpacity <= 0.0)
        return;

    m_targetOpacity = 0.0;
    m_fadeAnim.stop();
    m_fadeAnim.setEasingCurve(QEasingCurve::InOutCubic);
    m_fadeAnim.setDuration(std::max(25, static_cast<int>(std::lround(kFadeOutMs * m_opacity))));
    m_fadeAnim.setStartValue(m_opacity);
    m_fadeAnim.setEndValue(0.0);
    m_fadeAnim.start();
}

void ThemedTooltip::hideImmediately()
{
    m_delayTimer.stop();
    m_warmTimer.stop();
    m_fadeAnim.stop();
    m_targetOpacity = 0.0;
    m_opacity = 0.0;
    hide();
}

void ThemedTooltip::paintEvent(QPaintEvent *)
{
    if (m_opacity <= 0.005 || m_text.isEmpty())
        return;

    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const qreal alpha = std::clamp(m_opacity, 0.0, 1.0);
    QColor bg = m_palette.tooltipBackground;
    QColor border = m_palette.tooltipBorder;
    QColor fg = m_palette.tooltipForeground;
    bg.setAlphaF(bg.alphaF() * alpha);
    border.setAlphaF(border.alphaF() * alpha);
    fg.setAlphaF(fg.alphaF() * alpha);

    const int r = std::min(6, m_radius);
    const QRectF box = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    p.setBrush(bg);
    p.setPen(QPen(border, 1.0));
    if (r > 0)
        p.drawRoundedRect(box, r, r);
    else
        p.drawRect(box);

    p.setFont(resolvedFont());
    p.setPen(fg);
    const QRect textRect = rect().adjusted(12, 8, -12, -8);
    p.drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextExpandTabs, m_text);
}

void EmptyStateWidget::refreshContent()
{
    const QString sansFamily = MarkdownRenderer::resolvedSansFontFamily();
    const QString monoFamily = MarkdownRenderer::resolvedMonoFontFamily();
    QString monoHtmlFamily = monoFamily;
    monoHtmlFamily.remove(QLatin1Char('\'')).remove(QLatin1Char('"'));

    auto keySpan = [&](const QString &text) {
        return QStringLiteral(
                   "<span style=\"font-family: '%1'; background-color: %2; color: %3;\">&nbsp;%4&nbsp;</span>")
            .arg(monoHtmlFamily,
                 m_palette.inlineCodeBackground.name(),
                 m_palette.accent.name(),
                 text.toHtmlEscaped());
    };

    auto codeSpan = [&](const QString &text) {
        return QStringLiteral(
                   "<span style=\"font-family: '%1'; background-color: %2; color: %3;\">&nbsp;%4&nbsp;</span>")
            .arg(monoHtmlFamily,
                 m_palette.inlineCodeBackground.name(),
                 m_palette.foreground.name(),
                 text.toHtmlEscaped());
    };

    m_openRow->setText(tr("Open file  %1").arg(keySpan(QStringLiteral("Ctrl + O"))));
    m_dropRow->setText(tr("Drop a Markdown file (%1) here").arg(codeSpan(QStringLiteral(".md"))));
    m_pasteRow->setText(
        tr("Paste path or Markdown from clipboard  %1")
            .arg(keySpan(QStringLiteral("Super + V")) + QStringLiteral(" / ")
                 + keySpan(QStringLiteral("Ctrl + V"))));
    m_cliRow->setText(codeSpan(QStringLiteral("omaread --help")));

    QFont rowFont(sansFamily);
    rowFont.setPointSizeF(11.0);
    const QString rowStyle =
        QStringLiteral("color: %1; font-family: '%2'; font-size: 15px;")
            .arg(m_palette.foreground.name(), qssFontFamily(sansFamily));

    for (QLabel *row : {m_openRow, m_dropRow, m_pasteRow, m_cliRow}) {
        row->setFont(rowFont);
        row->setStyleSheet(rowStyle);
    }
}

void EmptyStateWidget::retranslate()
{
    refreshContent();
    updateStackWidth();
    positionHelpButton();
}

void EmptyStateWidget::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    updateStackWidth();
    positionHelpButton();
    if (m_tooltip && m_tooltip->isVisible())
        m_tooltip->hideImmediately();
}

void EmptyStateWidget::hideEvent(QHideEvent *event)
{
    if (m_tooltip)
        m_tooltip->hideImmediately();
    QWidget::hideEvent(event);
}

bool EmptyStateWidget::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_openCard || watched == m_pasteCard) {
        auto *card = static_cast<QFrame *>(watched);
        if (event->type() == QEvent::MouseButtonPress) {
            auto *me = static_cast<QMouseEvent *>(event);
            if (me->button() == Qt::LeftButton) {
                m_tooltip->hideImmediately();
                return true;
            }
        } else if (event->type() == QEvent::MouseButtonRelease) {
            auto *me = static_cast<QMouseEvent *>(event);
            if (me->button() == Qt::LeftButton && card->rect().contains(me->position().toPoint())) {
                if (watched == m_openCard)
                    emit openFileRequested();
                else
                    emit pasteClipboardRequested();
                return true;
            }
        }
    } else if (watched == m_cliCard) {
        if (event->type() == QEvent::Enter) {
            const QRect cardRect(m_cliCard->mapTo(this, QPoint(0, 0)), m_cliCard->size());
            m_tooltip->scheduleShow(QString::fromUtf8(omareadUsageText()).trimmed(),
                                    cardRect, true, false, true);
        } else if (event->type() == QEvent::Leave) {
            m_tooltip->hideAnimated();
        }
    } else if (watched == m_helpButton) {
        if (event->type() == QEvent::Enter) {
            m_tooltip->scheduleShow(tr("Keyboard Shortcuts") + QStringLiteral(" (?)"),
                                    m_helpButton->geometry(), false, true, false);
        } else if (event->type() == QEvent::Leave) {
            m_tooltip->hideAnimated();
        }
    }
    return QWidget::eventFilter(watched, event);
}

void EmptyStateWidget::updateStackWidth()
{
    if (!m_stackContainer)
        return;
    const int targetWidth = std::clamp(width() - 64, 320, 680);
    m_stackContainer->setFixedWidth(targetWidth);
}

void EmptyStateWidget::positionHelpButton()
{
    if (!m_helpButton)
        return;
    m_helpButton->move(std::max(16, width() - m_helpButton->width() - 16), 16);
    m_helpButton->raise();
}

void EmptyStateWidget::applyTheme(const ThemePalette &palette, int radius)
{
    m_palette = palette;
    m_radius = radius;
    const int cardRadius = std::min(6, m_radius);
    const int btnRadius = std::min(6, std::max(3, m_radius));
    const QColor cardHover = Theme::blend(m_palette.background, m_palette.accent,
                                          m_palette.isDark ? 0.14 : 0.10);

    m_stackContainer->setStyleSheet(
        QStringLiteral(
            "#EmptyOptionCard, #EmptyActionCard, #EmptyCliCard {"
            "  background-color: %1;"
            "  border: none;"
            "  border-radius: %2px;"
            "}"
            "#EmptyOptionCard:hover, #EmptyActionCard:hover, #EmptyCliCard:hover {"
            "  background-color: %3;"
            "}")
            .arg(m_palette.blockquoteBackground.name(QColor::HexArgb),
                 QString::number(cardRadius),
                 cardHover.name(QColor::HexArgb)));

    refreshContent();
    m_tooltip->applyTheme(m_palette, m_radius);

    m_helpButton->setIcon(renderHelpSvgIcon(m_palette.darkForeground));
    m_helpButton->setStyleSheet(
        QStringLiteral(
            "#EmptyHelpButton {"
            "  background-color: transparent;"
            "  border: 1px solid transparent;"
            "  border-radius: %1px;"
            "}"
            "#EmptyHelpButton:hover {"
            "  background-color: %2;"
            "  border-color: %3;"
            "}")
            .arg(QString::number(btnRadius),
                 m_palette.inlineCodeBackground.name(),
                 m_palette.border.name()));
    updateStackWidth();
    positionHelpButton();
}
