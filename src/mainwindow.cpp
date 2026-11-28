#include "mainwindow.h"

#include "launchplan.h"
#include "portalfilepicker.h"

#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QEvent>
#include <QFileInfo>
#include <QLineEdit>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QProcess>
#include <QResizeEvent>
#include <QScrollBar>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <algorithm>

namespace {

bool isMarkdownFileUrl(const QUrl &url)
{
    if (!url.isLocalFile())
        return false;
    const QString ext = QFileInfo(url.toLocalFile()).suffix().toLower();
    return ext == QLatin1String("md") || ext == QLatin1String("markdown")
        || ext == QLatin1String("mkd") || ext == QLatin1String("txt");
}

} // namespace

MainWindow::MainWindow(Theme &theme, Translator &translator, FilePicker *filePicker, QWidget *parent)
    : QWidget(parent),
      m_theme(theme),
      m_translator(translator),
      m_filePicker(filePicker ? filePicker : new PortalFilePicker(this)),
      m_startDirectory(resolveFallbackDirectory(QDir::currentPath()))
{
    setWindowTitle(QStringLiteral("omaread"));
    resize(1280, 840);
    setMinimumSize(520, 400);
    setAcceptDrops(true);

    auto *rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    m_view = new MarkdownView(this);
    m_view->setAcceptDrops(false);
    m_view->viewport()->setAcceptDrops(false);
    m_emptyState = new EmptyStateWidget(this);
    rootLayout->addWidget(m_view);
    rootLayout->addWidget(m_emptyState);
    m_view->hide();

    m_findPill = new FindPill(this);
    m_shortcutsOverlay = new ShortcutsOverlay(this);
    m_noticeOverlay = new NoticeOverlay(this);
    m_linkPreview = new LinkPreviewPill(this);
    m_toast = new ToastPill(this);

    connect(&m_theme, &Theme::changed, this, &MainWindow::applyTheme);
    connect(&m_translator, &Translator::changed, this, &MainWindow::applyTranslations);

    connect(&m_doc, &DocumentController::documentLoaded, this, [this](int restoreScrollY) {
        m_emptyState->hide();
        m_view->show();
        m_view->setMarkdownContent(m_doc.rawMarkdown(), m_doc.baseDirectory(), false, restoreScrollY);
        setWindowTitle(m_doc.displayTitle().isEmpty()
                           ? QStringLiteral("omaread")
                           : m_doc.displayTitle() + QStringLiteral(" — omaread"));
        m_view->setFocus();
    });

    connect(&m_doc, &DocumentController::documentReloaded, this, [this] {
        m_view->setMarkdownContent(m_doc.rawMarkdown(), m_doc.baseDirectory(), true, -1);
    });

    connect(&m_doc, &DocumentController::returnedToStartScreen, this, [this] {
        m_findPill->hide();
        m_view->clearSearch();
        m_linkPreview->hide();
        m_view->hide();
        m_emptyState->show();
        setWindowTitle(QStringLiteral("omaread"));
        updateSingleKeyShortcutsEnabled();
        setFocus();
    });

    connect(&m_doc, &DocumentController::loadFailed, this, [this](const QString &message) {
        m_toast->showMessage(message, 2600);
        layoutOverlays();
    });

    connect(m_view, &MarkdownView::linkHoveredUrl, this, [this](const QString &url) {
        if (url.isEmpty()) {
            m_linkPreview->hide();
        } else {
            m_linkPreview->showUrl(url, width() - 48);
            layoutOverlays();
        }
    });
    connect(m_view, &MarkdownView::linkActivatedUrl, this, &MainWindow::onLinkActivated);
    connect(m_view, &MarkdownView::searchMatchesChanged, this, [this](int cur, int total) {
        m_findPill->setMatchState(cur, total);
        layoutOverlays();
    });
    connect(m_view, &MarkdownView::codeCopied, this, [this](bool rawMarkdown) {
        m_toast->showMessage(rawMarkdown ? tr("Copied raw Markdown") : tr("Copied code"));
        layoutOverlays();
    });
    connect(m_view, &MarkdownView::zoomFactorChanged, this, [this](double factor) {
        m_shortcutsOverlay->setZoomFactor(factor);
        m_noticeOverlay->setZoomFactor(factor);
        layoutOverlays();
    });
    connect(m_emptyState, &EmptyStateWidget::helpRequested, this, &MainWindow::toggleShortcuts);
    connect(m_emptyState, &EmptyStateWidget::openFileRequested, this, &MainWindow::openFilePicker);
    connect(m_emptyState, &EmptyStateWidget::pasteClipboardRequested, this, &MainWindow::openFromClipboard);
    connect(m_view, &MarkdownView::navigateBackRequested, this, [this] {
        m_doc.goBack(m_view->currentScrollY());
    });
    connect(m_view, &MarkdownView::navigateForwardRequested, this, [this] {
        m_doc.goForward(m_view->currentScrollY());
    });

    connect(m_findPill, &FindPill::queryChanged, m_view, &MarkdownView::setSearchQuery);
    connect(m_findPill, &FindPill::nextRequested, m_view, &MarkdownView::findNext);
    connect(m_findPill, &FindPill::previousRequested, m_view, &MarkdownView::findPrevious);
    connect(m_findPill, &FindPill::closeRequested, this, [this] {
        m_findPill->hide();
        m_view->clearSearch();
        m_view->setFocus();
        updateSingleKeyShortcutsEnabled();
    });
    connect(m_findPill, &FindPill::inputFocusChanged, this, [this](bool) {
        updateSingleKeyShortcutsEnabled();
    });

    connect(m_shortcutsOverlay, &ShortcutsOverlay::closeRequested, this, [this] {
        m_shortcutsOverlay->hide();
        m_view->setFocus();
    });
    connect(m_noticeOverlay, &NoticeOverlay::closeRequested, this, &MainWindow::dismissNoticeOverlay);

    connect(m_filePicker, &FilePicker::fileSelected, this, [this](const QString &path) {
        m_doc.loadFile(path, m_view->currentScrollY(), true);
    });
    connect(m_filePicker, &FilePicker::failed, this, [this](const QString &msg) {
        m_toast->showMessage(msg, 2600);
        layoutOverlays();
    });

    setupShortcuts();
    applyTheme();
    applyTranslations();
    layoutOverlays();
}

MainWindow::~MainWindow()
{
    m_destroying = true;
    m_singleKeyShortcuts.clear();
    if (m_findPill)
        m_findPill->disconnect(this);
    if (m_view)
        m_view->disconnect(this);
    if (m_shortcutsOverlay)
        m_shortcutsOverlay->disconnect(this);
    if (m_noticeOverlay)
        m_noticeOverlay->disconnect(this);
    m_doc.disconnect(this);
}

void MainWindow::setupShortcuts()
{
    auto bindSingle = [this](const QKeySequence &seq, auto fn) {
        auto *sc = new QShortcut(seq, this);
        sc->setContext(Qt::ApplicationShortcut);
        connect(sc, &QShortcut::activated, this, fn);
        m_singleKeyShortcuts.append(sc);
        return sc;
    };

    auto bindAlways = [this](const QKeySequence &seq, auto fn) {
        auto *sc = new QShortcut(seq, this);
        sc->setContext(Qt::ApplicationShortcut);
        connect(sc, &QShortcut::activated, this, fn);
        return sc;
    };

    bindSingle(QKeySequence(Qt::Key_J), [this] { m_view->scrollLines(1); });
    bindSingle(QKeySequence(Qt::Key_Down), [this] { m_view->scrollLines(1); });
    bindSingle(QKeySequence(Qt::Key_K), [this] { m_view->scrollLines(-1); });
    bindSingle(QKeySequence(Qt::Key_Up), [this] { m_view->scrollLines(-1); });

    bindSingle(QKeySequence(Qt::Key_Space), [this] { m_view->scrollPages(1); });
    bindSingle(QKeySequence(Qt::Key_PageDown), [this] { m_view->scrollPages(1); });
    bindSingle(QKeySequence(Qt::SHIFT | Qt::Key_Space), [this] { m_view->scrollPages(-1); });
    bindSingle(QKeySequence(Qt::Key_PageUp), [this] { m_view->scrollPages(-1); });

    bindSingle(QKeySequence(Qt::Key_G), [this] { m_view->scrollToTopSmooth(); });
    bindSingle(QKeySequence(Qt::Key_Home), [this] { m_view->scrollToTopSmooth(); });
    bindSingle(QKeySequence(Qt::SHIFT | Qt::Key_G), [this] { m_view->scrollToBottomSmooth(); });
    bindSingle(QKeySequence(Qt::Key_End), [this] { m_view->scrollToBottomSmooth(); });

    bindSingle(QKeySequence(Qt::Key_Slash), [this] { toggleFind(); });
    bindAlways(QKeySequence::Find, [this] { toggleFind(); });

    bindAlways(QKeySequence::Copy, [this] { copySelectionOrFocused(); });
    bindAlways(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_C), [this] { copyRawMarkdown(); });
    bindAlways(QKeySequence::Paste, [this] { pasteOrOpenClipboard(); });

    bindAlways(QKeySequence::ZoomIn, [this] { m_view->zoomIn(); });
    bindAlways(QKeySequence(Qt::CTRL | Qt::Key_Equal), [this] { m_view->zoomIn(); });
    bindAlways(QKeySequence::ZoomOut, [this] { m_view->zoomOut(); });
    bindAlways(QKeySequence(Qt::CTRL | Qt::Key_0), [this] { m_view->resetZoom(); });

    bindAlways(QKeySequence::Open, [this] { openFilePicker(); });

    bindAlways(QKeySequence(Qt::ALT | Qt::Key_Left), [this] {
        m_doc.goBack(m_view->currentScrollY());
    });
    bindSingle(QKeySequence(Qt::Key_Backspace), [this] {
        m_doc.goBack(m_view->currentScrollY());
    });
    bindAlways(QKeySequence(Qt::ALT | Qt::Key_Right), [this] {
        m_doc.goForward(m_view->currentScrollY());
    });

    bindSingle(QKeySequence(Qt::Key_Question), [this] { toggleShortcuts(); });
    bindAlways(QKeySequence(Qt::Key_Escape), [this] { handleEscape(); });
    bindSingle(QKeySequence(Qt::Key_Q), [] { QApplication::quit(); });
}

void MainWindow::updateSingleKeyShortcutsEnabled()
{
    if (m_destroying)
        return;
    const bool enable = !m_findPill->hasInputFocus()
                     && (!m_noticeOverlay || !m_noticeOverlay->isVisible());
    for (QShortcut *sc : m_singleKeyShortcuts)
        sc->setEnabled(enable);
}

void MainWindow::dismissNoticeOverlay()
{
    if (!m_noticeOverlay)
        return;
    m_noticeOverlay->hide();
    if (m_view->isVisible())
        m_view->setFocus();
    else
        setFocus();
    updateSingleKeyShortcutsEnabled();
}

void MainWindow::toggleFind()
{
    if (!m_doc.hasDocument())
        return;
    if (m_noticeOverlay->isVisible())
        m_noticeOverlay->hide();
    if (m_shortcutsOverlay->isVisible())
        m_shortcutsOverlay->hide();
    if (m_findPill->isVisible() && m_findPill->hasInputFocus()) {
        m_findPill->hide();
        m_view->clearSearch();
        m_view->setFocus();
    } else {
        m_findPill->openAndFocus();
        layoutOverlays();
    }
    updateSingleKeyShortcutsEnabled();
}

void MainWindow::toggleShortcuts()
{
    if (m_noticeOverlay->isVisible()) {
        m_noticeOverlay->hide();
        updateSingleKeyShortcutsEnabled();
    }
    if (m_shortcutsOverlay->isVisible()) {
        m_shortcutsOverlay->hide();
        if (m_view->isVisible())
            m_view->setFocus();
        else
            setFocus();
    } else {
        m_shortcutsOverlay->show();
        m_shortcutsOverlay->raise();
        layoutOverlays();
    }
}

void MainWindow::handleEscape()
{
    if (m_noticeOverlay->isVisible()) {
        dismissNoticeOverlay();
        return;
    }
    if (m_shortcutsOverlay->isVisible()) {
        m_shortcutsOverlay->hide();
        if (m_view->isVisible())
            m_view->setFocus();
        else
            setFocus();
        return;
    }
    if (m_findPill->isVisible()) {
        m_findPill->hide();
        m_view->clearSearch();
        m_view->setFocus();
        updateSingleKeyShortcutsEnabled();
        return;
    }
    QApplication::quit();
}

QString MainWindow::resolveFallbackDirectory(const QString &cwd)
{
    if (!cwd.isEmpty() && cwd != QLatin1String("/")) {
        const QFileInfo info(cwd);
        if (info.exists() && info.isDir())
            return info.canonicalFilePath();
    }
    return QDir::homePath();
}

void MainWindow::setStartDirectory(const QString &dir)
{
    QString expanded = dir.trimmed();
    if (expanded == QLatin1String("~"))
        expanded = QDir::homePath();
    else if (expanded.startsWith(QLatin1String("~/")))
        expanded = QDir::homePath() + expanded.mid(1);

    const QFileInfo info(expanded);
    if (info.exists() && info.isDir())
        m_startDirectory = info.canonicalFilePath();
}

QString MainWindow::pickerStartDirectory() const
{
    const QString docDir = m_doc.baseDirectory();
    if (!docDir.isEmpty()) {
        const QFileInfo info(docDir);
        if (info.exists() && info.isDir())
            return info.canonicalFilePath();
    }
    if (!m_startDirectory.isEmpty() && m_startDirectory != QLatin1String("/")) {
        const QFileInfo info(m_startDirectory);
        if (info.exists() && info.isDir())
            return info.canonicalFilePath();
    }
    return QDir::homePath();
}

void MainWindow::openFilePicker()
{
    m_pendingPickerOpen = false;
    m_filePicker->openMarkdownFile(windowHandle(), pickerStartDirectory());
}

void MainWindow::scheduleOpenFilePicker()
{
    m_pendingPickerOpen = true;
    QTimer::singleShot(120, this, [this] {
        if (!m_destroying && m_pendingPickerOpen && !m_doc.hasDocument())
            openFilePicker();
    });
}

void MainWindow::openTargetArgument(const QString &rawTarget, bool openPickerOnDir)
{
    QString expanded = rawTarget.trimmed();
    if (expanded == QLatin1String("~"))
        expanded = QDir::homePath();
    else if (expanded.startsWith(QLatin1String("~/")))
        expanded = QDir::homePath() + expanded.mid(1);

    const QFileInfo info(expanded);
    if (info.exists() && info.isDir()) {
        setStartDirectory(info.canonicalFilePath());
        if (openPickerOnDir)
            scheduleOpenFilePicker();
        return;
    }

    if (info.exists() && info.isFile()) {
        m_doc.loadFile(info.absoluteFilePath());
        return;
    }

    const QString ext = info.suffix().toLower();
    const bool looksLikeMarkdownFile = !expanded.endsWith(QLatin1Char('/'))
                                    && (ext == QLatin1String("md") || ext == QLatin1String("markdown")
                                        || ext == QLatin1String("mkd") || ext == QLatin1String("txt"));
    if (looksLikeMarkdownFile) {
        m_doc.loadFile(expanded);
        return;
    }

    // Missing directory: keep fallback m_startDirectory (cwd -> $HOME) and still
    // open the picker if requested.
    if (openPickerOnDir)
        scheduleOpenFilePicker();
}

void MainWindow::copySelectionOrFocused()
{
    if (auto *edit = qobject_cast<QLineEdit *>(QApplication::focusWidget())) {
        if (edit->hasSelectedText()) {
            edit->copy();
            return;
        }
    }
    const QString selected = m_view->cleanSelectedText();
    if (!selected.isEmpty()) {
        QApplication::clipboard()->setText(selected);
        m_toast->showMessage(tr("Copied selection"));
        layoutOverlays();
    }
}

void MainWindow::copyRawMarkdown()
{
    if (!m_doc.hasDocument())
        return;
    QApplication::clipboard()->setText(m_doc.rawMarkdown());
    m_toast->showMessage(tr("Copied raw Markdown"));
    layoutOverlays();
}

void MainWindow::pasteOrOpenClipboard()
{
    if (auto *edit = qobject_cast<QLineEdit *>(QApplication::focusWidget())) {
        edit->paste();
        return;
    }
    openFromClipboard();
}

void MainWindow::openFromClipboard()
{
    m_pendingClipboardOpen = false;
    const QClipboard *cb = QApplication::clipboard();
    QString text = cb->text(QClipboard::Clipboard);
    if (text.isEmpty() && cb->supportsSelection())
        text = cb->text(QClipboard::Selection);

    if (text.trimmed().isEmpty()) {
        m_toast->showMessage(tr("Clipboard is empty"), 2000);
        layoutOverlays();
        return;
    }

    const QString filePath = DocumentController::resolveClipboardFilePath(text);
    if (!filePath.isEmpty()) {
        m_doc.loadFile(filePath, m_view->currentScrollY(), true);
        return;
    }

    m_doc.loadMarkdownText(text, {}, tr("Clipboard"), m_view->currentScrollY(), true);
    m_toast->showMessage(tr("Previewing clipboard Markdown"), 1600);
    layoutOverlays();
}

void MainWindow::scheduleOpenFromClipboard()
{
    m_pendingClipboardOpen = true;
    // Wayland grants clipboard reads once the window activates; keep a short
    // fallback timer for offscreen or non-activating environments.
    QTimer::singleShot(120, this, [this] {
        if (m_pendingClipboardOpen)
            openFromClipboard();
    });
}

void MainWindow::onLinkActivated(const QUrl &url)
{
    const QString scheme = url.scheme().toLower();
    if (scheme == QLatin1String("http") || scheme == QLatin1String("https")
        || scheme == QLatin1String("mailto")) {
        QDesktopServices::openUrl(url);
        return;
    }

    if (scheme.isEmpty() && !m_doc.baseDirectory().isEmpty()) {
        const QString relPath = url.path();
        const QString target = QFileInfo(relPath).isRelative()
                                   ? QDir(m_doc.baseDirectory()).filePath(relPath)
                                   : relPath;
        const QFileInfo info(target);
        if (info.exists() && info.isFile()) {
            m_doc.loadFile(info.canonicalFilePath(), m_view->currentScrollY(), true);
        } else {
            m_toast->showMessage(tr("Could not open file: %1").arg(relPath), 2400);
            layoutOverlays();
        }
    }
}

void MainWindow::applyTheme()
{
    const ThemePalette &p = m_theme.palette();
    const int r = m_theme.radius();

    m_view->setThemeState(p, r);
    m_emptyState->applyTheme(p, r);
    m_findPill->applyTheme(p, r);
    m_shortcutsOverlay->applyTheme(p, r);
    m_noticeOverlay->applyTheme(p, r);
    m_linkPreview->applyTheme(p, r);
    m_toast->applyTheme(p, r);
    layoutOverlays();
    update();
}

void MainWindow::applyTranslations()
{
    m_emptyState->retranslate();
    m_findPill->retranslate();
    m_shortcutsOverlay->retranslate();
    m_noticeOverlay->retranslate();
    m_view->setCopyHoverStrings(tr("Copy text"), tr("Copy raw Markdown"));
    layoutOverlays();
}

void MainWindow::layoutOverlays()
{
    m_shortcutsOverlay->setGeometry(rect());
    m_noticeOverlay->setGeometry(rect());

    const int margin = 16;
    const bool rtl = (layoutDirection() == Qt::RightToLeft);

    m_findPill->adjustSize();
    const int findX = rtl ? margin : std::max(margin, width() - m_findPill->width() - margin);
    m_findPill->move(findX, margin);

    m_linkPreview->adjustSize();
    const int linkX = rtl ? std::max(margin, width() - m_linkPreview->width() - margin) : margin;
    m_linkPreview->move(linkX, std::max(margin, height() - m_linkPreview->height() - margin));

    m_toast->adjustSize();
    m_toast->move((width() - m_toast->width()) / 2,
                  std::max(margin, height() - m_toast->height() - 20));
}

bool MainWindow::event(QEvent *event)
{
    if (event->type() == QEvent::WindowActivate) {
        if (m_pendingClipboardOpen)
            openFromClipboard();
        else if (m_pendingPickerOpen && !m_doc.hasDocument())
            openFilePicker();
    }
    return QWidget::event(event);
}

void MainWindow::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    layoutOverlays();
}

void MainWindow::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::BackButton) {
        m_doc.goBack(m_view->currentScrollY());
        event->accept();
        return;
    }
    if (event->button() == Qt::ForwardButton) {
        m_doc.goForward(m_view->currentScrollY());
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void MainWindow::wheelEvent(QWheelEvent *event)
{
    if (m_view->isVisible() && m_view->handleWheelEvent(event))
        return;
    QWidget::wheelEvent(event);
}

void MainWindow::paintEvent(QPaintEvent *event)
{
    QPainter p(this);
    p.fillRect(event->rect(), m_theme.palette().background);
}

void MainWindow::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasUrls()) {
        for (const QUrl &url : event->mimeData()->urls()) {
            if (isMarkdownFileUrl(url)) {
                event->acceptProposedAction();
                return;
            }
        }
    }
    event->ignore();
}

bool MainWindow::openDroppedUrls(const QList<QUrl> &urls)
{
    QStringList files;
    for (const QUrl &url : urls) {
        if (!isMarkdownFileUrl(url))
            continue;
        const QString path = url.toLocalFile();
        if (!files.contains(path))
            files.append(path);
    }

    if (files.isEmpty())
        return false;

    m_doc.loadFile(files.constFirst(), m_view->currentScrollY(), true);

    const int openCount = std::min<int>(files.size(), kDefaultMaxWindows);
    const bool commonmark = !m_view->hardSoftBreaks();
    for (int i = 1; i < openCount; ++i) {
        QStringList childArgs;
        if (commonmark)
            childArgs << QStringLiteral("--commonmark");
        childArgs << QStringLiteral("--") << files.at(i);
        if (m_siblingLauncher)
            m_siblingLauncher(childArgs);
        else
            QProcess::startDetached(QCoreApplication::applicationFilePath(), childArgs);
    }

    if (files.size() > kDefaultMaxWindows) {
        QStringList skippedNames;
        skippedNames.reserve(files.size() - openCount);
        for (int i = openCount; i < files.size(); ++i)
            skippedNames.append(QFileInfo(files.at(i)).fileName());
        if (m_shortcutsOverlay->isVisible())
            m_shortcutsOverlay->hide();
        m_noticeOverlay->showDropLimitNotice(openCount, files.size(), skippedNames);
        layoutOverlays();
        updateSingleKeyShortcutsEnabled();
    } else if (m_noticeOverlay->isVisible()) {
        dismissNoticeOverlay();
    }

    return true;
}

void MainWindow::dropEvent(QDropEvent *event)
{
    if (!event->mimeData()->hasUrls() || !openDroppedUrls(event->mimeData()->urls())) {
        event->ignore();
        return;
    }

    event->acceptProposedAction();
}
