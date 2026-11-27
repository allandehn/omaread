#include "overlays.h"

#include <QEvent>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QVBoxLayout>

#include <algorithm>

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

void ShortcutsOverlay::applyTheme(const ThemePalette &palette, int radius)
{
    m_palette = palette;
    const int cardRadius = std::min(6, radius);
    const int keyRadius = std::min(4, radius);
    m_card->setStyleSheet(
        QStringLiteral(
            "#ShortcutsCard {"
            "  background-color: %1;"
            "  border: 1px solid %2;"
            "  border-radius: %3px;"
            "}"
            "#ShortcutsTitle {"
            "  color: %4;"
            "  font-size: 15px;"
            "  font-weight: 600;"
            "}"
            "#ShortcutKey {"
            "  background-color: %5;"
            "  color: %6;"
            "  border-radius: %7px;"
            "  padding: 2px 8px;"
            "  font-family: monospace;"
            "  font-size: 12px;"
            "}"
            "#ShortcutDesc {"
            "  color: %8;"
            "  font-size: 13px;"
            "}")
            .arg(palette.overlayBackground.name(QColor::HexArgb),
                 palette.overlayBorder.name(),
                 QString::number(cardRadius),
                 palette.brightForeground.name(),
                 palette.inlineCodeBackground.name(),
                 palette.accent.name(),
                 QString::number(keyRadius),
                 palette.foreground.name()));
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
    : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setAlignment(Qt::AlignCenter);
    layout->setSpacing(10);
    layout->setContentsMargins(32, 32, 32, 32);

    m_titleLabel = new QLabel(this);
    m_titleLabel->setAlignment(Qt::AlignCenter);
    m_titleLabel->setWordWrap(true);

    m_hintLabel = new QLabel(this);
    m_hintLabel->setAlignment(Qt::AlignCenter);
    m_hintLabel->setWordWrap(true);

    layout->addWidget(m_titleLabel);
    layout->addWidget(m_hintLabel);

    retranslate();
    applyTheme(Theme::defaultPalette());
}

void EmptyStateWidget::retranslate()
{
    m_titleLabel->setText(tr("Drop a Markdown file or press Ctrl+O"));
    m_hintLabel->setText(tr("Or pipe Markdown via stdin: cat notes.md | omaread"));
}

void EmptyStateWidget::applyTheme(const ThemePalette &palette)
{
    m_titleLabel->setStyleSheet(
        QStringLiteral("color: %1; font-size: 16px; font-weight: 500;")
            .arg(palette.foreground.name()));
    m_hintLabel->setStyleSheet(
        QStringLiteral("color: %1; font-size: 13px; font-family: monospace;")
            .arg(palette.darkForeground.name()));
}
