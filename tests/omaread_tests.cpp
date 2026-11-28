#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QDropEvent>
#include <QElapsedTimer>
#include <QFile>
#include <QFontInfo>
#include <QImage>
#include <QKeyEvent>
#include <QMimeData>
#include <QSaveFile>
#include <QScrollBar>
#include <QTemporaryDir>
#include <QTextTable>
#include <QWheelEvent>
#include <QtTest>

#include "document.h"
#include "filepicker.h"
#include "highlighter.h"
#include "launchplan.h"
#include "mainwindow.h"
#include "markdown.h"
#include "markdownview.h"
#include "theme.h"
#include "translator.h"

namespace {

bool writeFileBytes(const QString &path, const QByteArray &data)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
}

class FakeFilePicker : public FilePicker {
public:
    explicit FakeFilePicker(QString nextPath, QObject *parent = nullptr)
        : FilePicker(parent), m_nextPath(std::move(nextPath)) {}

    void openMarkdownFile(QWindow *, const QString &startDirectory) override
    {
        ++openCalls;
        lastStartDirectory = startDirectory;
        if (!m_nextPath.isEmpty())
            emit fileSelected(m_nextPath);
        else
            emit cancelled();
    }

    int openCalls = 0;
    QString lastStartDirectory;

private:
    QString m_nextPath;
};

} // namespace

class OmareadTests : public QObject {
    Q_OBJECT

private slots:
    void themeFallsBack()
    {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.isDark(), true);
        QCOMPARE(theme.accent(), QStringLiteral("#ffd60a"));
        QCOMPARE(theme.accentForeground(), QStringLiteral("black"));
        QCOMPARE(theme.palette().background, QColor(QStringLiteral("#1a1b26")));
    }

    void themeParsesDarkAndLightAndReloadsLive()
    {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath(QStringLiteral("theme")));
        const QString colorsPath = dir.path() + QStringLiteral("/theme/colors.toml");
        const QString shellPath = dir.path() + QStringLiteral("/theme/shell.toml");

        QVERIFY(writeFileBytes(colorsPath,
            "mode = \"dark\"\n"
            "accent = \"#7aa2f7\"\n"
            "background = \"#1a1b26\"\n"
            "foreground = \"#a9b1d6\"\n"
            "magenta = \"#ad8ee6\"\n"));
        QVERIFY(writeFileBytes(shellPath,
            "[tooltip]\n"
            "background = \"#193e58\"\n"
            "background-alpha = 0.95\n"
            "text = \"#eee2cc\"\n"
            "border = \"#6ba7d8\"\n"
            "border-alpha = 1.0\n"));

        Theme theme(dir.path());
        QCOMPARE(theme.isDark(), true);
        QCOMPARE(theme.palette().accent, QColor(QStringLiteral("#7aa2f7")));
        QCOMPARE(theme.palette().magenta, QColor(QStringLiteral("#ad8ee6")));
        QCOMPARE(theme.palette().tooltipForeground, QColor(QStringLiteral("#eee2cc")));
        QCOMPARE(theme.palette().tooltipBorder, QColor(QStringLiteral("#6ba7d8")));
        QCOMPARE(theme.palette().tooltipBackground.rgb(), QColor(QStringLiteral("#193e58")).rgb());
        QVERIFY(qAbs(theme.palette().tooltipBackground.alphaF() - 0.95) < 0.02);

        // Atomic write-and-rename simulating an Omarchy theme switch to light mode.
        const QString tmpPath = dir.path() + QStringLiteral("/theme/colors.toml.tmp");
        QVERIFY(writeFileBytes(tmpPath,
            "mode = \"light\"\n"
            "accent = \"#1e66f5\"\n"
            "background = \"#eff1f5\"\n"
            "foreground = \"#4c4f69\"\n"));
        QFile::remove(colorsPath);
        QVERIFY(QFile::rename(tmpPath, colorsPath));

        QTRY_COMPARE(theme.isDark(), false);
        QCOMPARE(theme.palette().accent, QColor(QStringLiteral("#1e66f5")));
        QCOMPARE(theme.accentForeground(), QStringLiteral("white"));
    }

    void themeFollowsHyprlandRounding()
    {
        QTemporaryDir dir;
        const QString response = dir.filePath(QStringLiteral("response.json"));
        const QString command = dir.filePath(QStringLiteral("hyprctl"));
        QVERIFY(writeFileBytes(command, "#!/bin/sh\ncat '" + response.toUtf8() + "'\n"));
        QVERIFY(QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        QVERIFY(writeFileBytes(response, "{\"int\":0}"));

        Theme theme(dir.path(), nullptr, command);
        QCOMPARE(theme.radius(), 0);
        QVERIFY(writeFileBytes(response, "{\"int\":8}"));
        QTRY_COMPARE(theme.radius(), 8);
    }

    void translatorFollowsLanguagesAndPlurals()
    {
        QTemporaryDir dir;
        const QString langFile = dir.path() + QStringLiteral("/language");
        Translator translator(langFile, QStringLiteral(":/i18n"));
        QCOMPARE(translator.language(), QStringLiteral("en"));
        QCOMPARE(translator.translate("Main", "%n matches", nullptr, 1), QStringLiteral("%n match"));
        QCOMPARE(translator.translate("Main", "%n matches", nullptr, 3), QStringLiteral("%n matches"));

        for (const QString &code : {QStringLiteral("da"), QStringLiteral("de"),
                                    QStringLiteral("es"), QStringLiteral("zh-CN"),
                                    QStringLiteral("ja")}) {
            QVERIFY(writeFileBytes(langFile, code.toUtf8() + "\n"));
            QTRY_COMPARE(translator.language(), code);
            QVERIFY(!translator.translate("Main", "Keyboard Shortcuts").isEmpty());
            QVERIFY(!translator.translate("Main", "Open file  %1").isEmpty());
            QVERIFY(!translator.translate("Main", "Copy text").isEmpty());
            QVERIFY(!translator.translate("Main", "Drop a Markdown file (%1) here").isEmpty());
        }
    }

    void highlighterSupportsManyLanguagesAndThemes()
    {
        CodeHighlighter hl;
        QVERIFY(hl.definitionCount() >= 200);
        QCOMPARE(hl.resolveLanguageName(QStringLiteral("rs")), QStringLiteral("Rust"));
        QCOMPARE(hl.resolveLanguageName(QStringLiteral("py")), QStringLiteral("Python"));
        QCOMPARE(hl.resolveLanguageName(QStringLiteral("sh")), QStringLiteral("Bash"));
        QCOMPARE(hl.resolveLanguageName(QStringLiteral("text")), QString());
        QCOMPARE(hl.resolveLanguageName(QStringLiteral("notalanguage")), QString());

        const ThemePalette dark = Theme::defaultPalette();
        const auto rustRuns = hl.highlight(
            QStringLiteral("fn main() {\n    let x = \"hello\"; // comment\n}"),
            QStringLiteral("rust"), dark);
        QCOMPARE(rustRuns.size(), 3);
        QVERIFY(!rustRuns.at(0).isEmpty());
        QVERIFY(!rustRuns.at(1).isEmpty());

        bool sawStringColor = false;
        bool sawCommentColor = false;
        for (const auto &span : rustRuns.at(1)) {
            if (span.color == dark.green)
                sawStringColor = true;
            if (span.color == dark.darkForeground && span.italic)
                sawCommentColor = true;
        }
        QVERIFY(sawStringColor);
        QVERIFY(sawCommentColor);

        // Unknown language degrades gracefully without crashing.
        const auto unknownRuns = hl.highlight(QStringLiteral("plain text"), QStringLiteral("madeup-lang-xyz"), dark);
        QCOMPARE(unknownRuns.size(), 1);
        QVERIFY(unknownRuns.at(0).isEmpty());
    }

    void markdownRendersGfmStructures()
    {
        QTemporaryDir dir;
        QImage img(160, 80, QImage::Format_ARGB32);
        img.fill(Qt::red);
        QVERIFY(img.save(dir.filePath(QStringLiteral("shot.png"))));

        const QString md = QStringLiteral(
            "# Heading One\n\n"
            "Paragraph with **bold**, *italic*, ~~strike~~, ==mark==, and `inline()`.\n\n"
            "- [x] Done task\n"
            "- [ ] Open task\n\n"
            "> A thoughtful quote.\n\n"
            "> [!NOTE]\n"
            "> Admonition body.\n\n"
            "| Key | Value |\n"
            "| :--- | ---: |\n"
            "| A | 42 |\n\n"
            "```python\n"
            "def greet(name):\n"
            "    return f\"hi {name}\"\n"
            "```\n\n"
            "![Local Shot](./shot.png)\n\n"
            "---\n");

        MarkdownRenderer renderer;
        MarkdownRenderOptions opts;
        opts.baseDirectory = dir.path();
        opts.maxImageWidth = 700;

        const RenderedDocument rendered = renderer.render(md, Theme::defaultPalette(), opts);
        QVERIFY(rendered.document != nullptr);
        QVERIFY(rendered.headingAnchors.contains(QStringLiteral("heading-one")));
        QVERIFY(rendered.frames.size() >= 3); // quote + admonition + code block

        const QString plain = rendered.document->toPlainText();
        QVERIFY(plain.contains(QStringLiteral("Heading One")));
        QVERIFY(plain.contains(QStringLiteral("☑\uFE0E Done task")));
        QVERIFY(plain.contains(QStringLiteral("☐\uFE0E Open task")));
        QVERIFY(plain.contains(QStringLiteral("def greet(name):")));
        QVERIFY(rendered.securityWarnings.isEmpty());
    }

    void markdownSecurityHardeningBlocksUnsafePayloads()
    {
        QTemporaryDir dir;
        QTemporaryDir outsideDir;
        QImage secretImg(32, 32, QImage::Format_ARGB32);
        secretImg.fill(Qt::blue);
        QVERIFY(secretImg.save(outsideDir.filePath(QStringLiteral("secret.png"))));

        const QString relTraversal = QDir(dir.path()).relativeFilePath(outsideDir.filePath(QStringLiteral("secret.png")));

        const QString hostileMd = QStringLiteral(
            "<script>alert(1)</script>\n\n"
            "<img src=\"https://evil.example/pixel.png\" />\n\n"
            "Inline <iframe src=\"http://evil.example\"></iframe> text.\n\n"
            "[Bad JS](javascript:alert(1)) and [Bad File](file:///bin/sh) and [Good](https://omarchy.org)\n\n"
            "![Remote](https://evil.example/tracker.png)\n\n"
            "![Traversal](") + relTraversal + QStringLiteral(")\n");

        MarkdownRenderer renderer;
        MarkdownRenderOptions opts;
        opts.baseDirectory = dir.path();
        const RenderedDocument rendered = renderer.render(hostileMd, Theme::defaultPalette(), opts);

        const QString plain = rendered.document->toPlainText();
        QVERIFY(!plain.contains(QStringLiteral("<script>")));
        QVERIFY(!plain.contains(QStringLiteral("<iframe")));
        QVERIFY(plain.contains(QStringLiteral("[Remote]")));
        QVERIFY(plain.contains(QStringLiteral("[Traversal]")));
        QVERIFY(rendered.securityWarnings.size() >= 4);

        // Verify unsafe links do not become clickable anchors while https link does.
        int anchorCount = 0;
        QString onlyHref;
        for (QTextBlock b = rendered.document->begin(); b.isValid(); b = b.next()) {
            for (auto it = b.begin(); !it.atEnd(); ++it) {
                const QTextFragment frag = it.fragment();
                if (frag.isValid() && frag.charFormat().isAnchor()) {
                    ++anchorCount;
                    onlyHref = frag.charFormat().anchorHref();
                }
            }
        }
        QCOMPARE(anchorCount, 1);
        QCOMPARE(onlyHref, QStringLiteral("https://omarchy.org"));

        // Pathological deeply nested brackets must finish rapidly without backtracking hangs.
        const QString nested = QString(5000, QLatin1Char('[')) + QStringLiteral("text") + QString(5000, QLatin1Char(']'));
        QElapsedTimer timer;
        timer.start();
        const RenderedDocument stress = renderer.render(nested, Theme::defaultPalette(), opts);
        QVERIFY(stress.document != nullptr);
        QVERIFY(timer.elapsed() < 250);
    }

    void documentControllerReloadsAtomicallyAndTracksHistory()
    {
        QTemporaryDir dir;
        const QString docA = dir.filePath(QStringLiteral("a.md"));
        const QString docB = dir.filePath(QStringLiteral("b.md"));
        QVERIFY(writeFileBytes(docA, "# Doc A\n\nInitial.\n"));
        QVERIFY(writeFileBytes(docB, "# Doc B\n\nSecond.\n"));

        DocumentController doc;
        QSignalSpy startSpy(&doc, &DocumentController::returnedToStartScreen);
        QVERIFY(doc.loadFile(docA));
        QCOMPARE(doc.displayTitle(), QStringLiteral("a.md"));
        QVERIFY(doc.canGoBack());

        QVERIFY(doc.goBack(50));
        QCOMPARE(startSpy.count(), 1);
        QCOMPARE(doc.hasDocument(), false);
        QVERIFY(!doc.canGoBack());
        QVERIFY(doc.canGoForward());

        QSignalSpy reloadSpy(&doc, &DocumentController::documentReloaded);
        QSignalSpy loadSpy(&doc, &DocumentController::documentLoaded);
        QVERIFY(doc.goForward(0));
        QCOMPARE(doc.displayTitle(), QStringLiteral("a.md"));
        QCOMPARE(loadSpy.last().at(0).toInt(), 50);

        QSaveFile saver(docA);
        QVERIFY(saver.open(QIODevice::WriteOnly));
        saver.write("# Doc A\n\nAtomically updated.\n");
        QVERIFY(saver.commit());

        QTRY_COMPARE(reloadSpy.count(), 1);
        QVERIFY(doc.rawMarkdown().contains(QStringLiteral("Atomically updated.")));

        QVERIFY(doc.loadFile(docB, 320, true));
        QCOMPARE(doc.displayTitle(), QStringLiteral("b.md"));
        QVERIFY(doc.canGoBack());
        QVERIFY(!doc.canGoForward());

        QVERIFY(doc.goBack(120));
        QCOMPARE(doc.displayTitle(), QStringLiteral("a.md"));
        QCOMPARE(loadSpy.last().at(0).toInt(), 320);
        QVERIFY(doc.canGoForward());

        QVERIFY(doc.goForward(0));
        QCOMPARE(doc.displayTitle(), QStringLiteral("b.md"));
        QCOMPARE(loadSpy.last().at(0).toInt(), 120);

        QVERIFY(doc.loadStdin(QByteArray("# Piped\n\nFrom stdin.\n")));
        QCOMPARE(doc.isStdin(), true);
        QCOMPARE(doc.displayTitle(), QStringLiteral("stdin"));
        QVERIFY(doc.canGoBack());
        QVERIFY(doc.goBack(0));
        QCOMPARE(doc.hasDocument(), false);
    }

    void centeredViewMarginsCopyAndFind()
    {
        MarkdownView view;
        view.resize(1440, 900);
        QCOMPARE(view.effectiveColumnWidth(), 760);
        QCOMPARE(view.sideMarginForWidth(1440), (1440 - 760) / 2);
        QCOMPARE(view.sideMarginForWidth(640), 36);
        QCOMPARE(view.sideMarginForWidth(480), 20);

        view.setMarkdownContent(
            QStringLiteral("# Title\n\nAlpha beta alpha.\n\n```cpp\nint x = 1;\nint y = 2;\n```\n"),
            {});

        // Clean selection copy replaces QChar::ParagraphSeparator with '\n'.
        view.selectAll();
        const QString copied = view.cleanSelectedText();
        QVERIFY(!copied.contains(QChar::ParagraphSeparator));
        QVERIFY(copied.contains(QStringLiteral("int x = 1;\nint y = 2;")));

        // Find highlights & cycling.
        QSignalSpy matchSpy(&view, &MarkdownView::searchMatchesChanged);
        view.setSearchQuery(QStringLiteral("alpha"));
        QCOMPARE(view.matchCount(), 2);
        QCOMPARE(view.currentMatchIndex(), 0);
        view.findNext();
        QCOMPARE(view.currentMatchIndex(), 1);
        view.findPrevious();
        QCOMPARE(view.currentMatchIndex(), 0);
        QVERIFY(matchSpy.count() >= 3);

        // Zoom scales font sizes while keeping column width fixed at 760px.
        view.zoomIn();
        view.zoomIn();
        QCOMPARE(view.effectiveColumnWidth(), 760);
        QCOMPARE(view.sideMarginForWidth(1440), (1440 - 760) / 2);
        view.resetZoom();

        // Wheel events in the empty side margins still scroll the document.
        QString longMd;
        for (int i = 0; i < 80; ++i)
            longMd += QStringLiteral("Paragraph line %1 for scroll testing.\n\n").arg(i);
        view.setMarkdownContent(longMd, {});
        view.show();
        QVERIFY(QTest::qWaitForWindowExposed(&view));
        QVERIFY(view.verticalScrollBar()->maximum() > 0);
        const int beforeScroll = view.currentScrollY();
        QWheelEvent marginWheel(QPointF(12.0, 200.0), view.mapToGlobal(QPointF(12.0, 200.0)),
                                QPoint(0, -120), QPoint(0, -120),
                                Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(&view, &marginWheel);
        QVERIFY(view.currentScrollY() > beforeScroll);
    }

    void proportionalBodyFontAndLineBreakModes()
    {
        MarkdownRenderer renderer;
        MarkdownRenderOptions opts;

        // Default Obsidian-style mode preserves single newlines as line breaks.
        const RenderedDocument hardDoc = renderer.render(
            QStringLiteral("Line one\nLine two\n"), Theme::defaultPalette(), opts);
        QVERIFY(hardDoc.document->toPlainText().contains(QStringLiteral("Line one\nLine two")));
        QVERIFY(!QFontInfo(hardDoc.document->defaultFont()).fixedPitch());

        // CommonMark mode collapses single newlines into spaces.
        opts.hardSoftBreaks = false;
        const RenderedDocument softDoc = renderer.render(
            QStringLiteral("Line one\nLine two\n"), Theme::defaultPalette(), opts);
        QVERIFY(softDoc.document->toPlainText().contains(QStringLiteral("Line one Line two")));
    }

    void clipboardResolvesPathsAndPreviewsMarkdown()
    {
        QTemporaryDir dir;
        const QString mdPath = dir.filePath(QStringLiteral("agent_note.md"));
        QVERIFY(writeFileBytes(mdPath, "# Agent Note\n\nOpened via clipboard.\n"));

        QCOMPARE(DocumentController::resolveClipboardFilePath(mdPath),
                 QFileInfo(mdPath).canonicalFilePath());
        QCOMPARE(DocumentController::resolveClipboardFilePath(QStringLiteral("  `") + mdPath + QStringLiteral("`  \n")),
                 QFileInfo(mdPath).canonicalFilePath());
        QCOMPARE(DocumentController::resolveClipboardFilePath(QStringLiteral("\"") + mdPath + QStringLiteral(":42:8\"")),
                 QFileInfo(mdPath).canonicalFilePath());
        QCOMPARE(DocumentController::resolveClipboardFilePath(QUrl::fromLocalFile(mdPath).toString()),
                 QFileInfo(mdPath).canonicalFilePath());
        QCOMPARE(DocumentController::resolveClipboardFilePath(QStringLiteral("# Heading\n\nBody")),
                 QString());

        QTemporaryDir themeDir;
        const QString langFile = dir.filePath(QStringLiteral("language"));
        Theme theme(themeDir.path());
        Translator translator(langFile, QStringLiteral(":/i18n"));
        MainWindow win(theme, translator);
        win.show();
        QVERIFY(QTest::qWaitForWindowExposed(&win));

        QApplication::clipboard()->setText(mdPath + QStringLiteral(":12"));
        win.openFromClipboard();
        QCOMPARE(win.documentController().displayTitle(), QStringLiteral("agent_note.md"));
        QVERIFY(win.documentController().rawMarkdown().contains(QStringLiteral("Opened via clipboard.")));

        QApplication::clipboard()->setText(QStringLiteral("# Pasted Snippet\n\nDirect **Markdown**."));
        win.openFromClipboard();
        QCOMPARE(win.documentController().displayTitle(), QStringLiteral("Clipboard"));
        QVERIFY(win.documentController().rawMarkdown().contains(QStringLiteral("Pasted Snippet")));
    }

    void mainWindowShortcutsAndFakePicker()
    {
        QTemporaryDir themeDir;
        QTemporaryDir docDir;
        const QString langFile = docDir.filePath(QStringLiteral("language"));
        const QString mdPath = docDir.filePath(QStringLiteral("sample.md"));
        QVERIFY(writeFileBytes(mdPath, "# Hello\n\nSearchable line with j and k.\n"));

        Theme theme(themeDir.path());
        Translator translator(langFile, QStringLiteral(":/i18n"));
        FakeFilePicker picker(mdPath);
        MainWindow win(theme, translator, &picker);
        win.show();
        QVERIFY(QTest::qWaitForWindowExposed(&win));

        QCOMPARE(win.emptyState()->isVisible(), true);
        QVERIFY(win.emptyState()->helpButton() != nullptr);
        QCOMPARE(win.emptyState()->helpButton()->isVisible(), true);
        QTest::mouseClick(win.emptyState()->helpButton(), Qt::LeftButton);
        QCOMPARE(win.shortcutsOverlay()->isVisible(), true);
        QCOMPARE(win.shortcutsOverlay()->descriptionFontFamily(), MarkdownRenderer::resolvedSansFontFamily());
        win.handleEscape();
        QCOMPARE(win.shortcutsOverlay()->isVisible(), false);

        // Start-screen rows share uniform font, skip dashes, and CLI row shows only omaread --help.
        const auto rows = win.emptyState()->rowLabels();
        QCOMPARE(rows.size(), 4);
        for (QLabel *row : rows) {
            QCOMPARE(row->font().family(), rows.first()->font().family());
            QCOMPARE(row->font().pointSizeF(), rows.first()->font().pointSizeF());
            QVERIFY(!row->text().contains(QChar(0x2014)));
        }
        QVERIFY(rows.last()->text().contains(QStringLiteral("omaread --help")));
        QVERIFY(!rows.last()->text().contains(QStringLiteral("Run")));

        // Hovering CLI card waits 400ms then fades in actual --help usage popup; Leave fades out.
        QCOMPARE(win.emptyState()->cliHelpPopup()->opacity(), 0.0);
        QEnterEvent cliEnter(QPointF(10, 10), QPointF(10, 10), QPointF(10, 10));
        QApplication::sendEvent(win.emptyState()->cliCard(), &cliEnter);
        QCOMPARE(win.emptyState()->cliHelpPopup()->opacity(), 0.0);
        QTRY_VERIFY_WITH_TIMEOUT(win.emptyState()->cliHelpPopup()->opacity() > 0.9, 900);
        QVERIFY(win.emptyState()->cliHelpPopup()->text().contains(QStringLiteral("Usage: omaread")));
        QEvent cliLeave(QEvent::Leave);
        QApplication::sendEvent(win.emptyState()->cliCard(), &cliLeave);
        QTRY_VERIFY_WITH_TIMEOUT(win.emptyState()->cliHelpPopup()->opacity() <= 0.01, 500);

        // Hovering start-screen help icon uses the same Omarchy tooltip.
        QEnterEvent helpEnter(QPointF(10, 10), QPointF(10, 10), QPointF(10, 10));
        QApplication::sendEvent(win.emptyState()->helpButton(), &helpEnter);
        QTRY_VERIFY_WITH_TIMEOUT(win.emptyState()->tooltip()->opacity() > 0.9, 700);
        QCOMPARE(win.emptyState()->tooltip()->text(), QStringLiteral("Keyboard Shortcuts (?)"));
        QEvent helpLeave(QEvent::Leave);
        QApplication::sendEvent(win.emptyState()->helpButton(), &helpLeave);
        win.emptyState()->tooltip()->hideImmediately();

        // Clicking the paste blockquote card loads Markdown from clipboard.
        {
            FakeFilePicker emptyPicker(QString{});
            MainWindow pasteWin(theme, translator, &emptyPicker);
            pasteWin.show();
            QVERIFY(QTest::qWaitForWindowExposed(&pasteWin));
            QApplication::clipboard()->setText(QStringLiteral("# Pasted From Card"));
            QTest::mouseClick(pasteWin.emptyState()->pasteCard(), Qt::LeftButton);
            QCOMPARE(pasteWin.documentController().displayTitle(), QStringLiteral("Clipboard"));
            QCOMPARE(pasteWin.emptyState()->isVisible(), false);
        }

        // Clicking the open blockquote card launches the file picker.
        QTest::mouseClick(win.emptyState()->openCard(), Qt::LeftButton);
        QCOMPARE(picker.openCalls, 1);
        QCOMPARE(win.emptyState()->isVisible(), false);
        QCOMPARE(win.view()->isVisible(), true);

        // Mouse Back button returns from opened file to start screen ("screen 0"),
        // and Mouse Forward returns to the file.
        QMouseEvent backToStart(QEvent::MouseButtonPress, QPointF(20, 20),
                                win.view()->viewport()->mapToGlobal(QPointF(20, 20)),
                                Qt::BackButton, Qt::BackButton, Qt::NoModifier);
        QApplication::sendEvent(win.view()->viewport(), &backToStart);
        QCOMPARE(win.emptyState()->isVisible(), true);
        QCOMPARE(win.view()->isVisible(), false);

        QMouseEvent fwdFromStart(QEvent::MouseButtonPress, QPointF(20, 20),
                                 win.emptyState()->mapToGlobal(QPointF(20, 20)),
                                 Qt::ForwardButton, Qt::ForwardButton, Qt::NoModifier);
        QApplication::sendEvent(win.emptyState(), &fwdFromStart);
        QCOMPARE(win.emptyState()->isVisible(), false);
        QCOMPARE(win.view()->isVisible(), true);

        // Help overlay scale tracks main view zoom factor.
        QCOMPARE(win.shortcutsOverlay()->fontScale(), 1.0);
        win.view()->zoomIn();
        QCOMPARE(win.shortcutsOverlay()->fontScale(), 1.1);
        win.view()->resetZoom();
        QCOMPARE(win.shortcutsOverlay()->fontScale(), 1.0);

        // Toggle ? shortcuts overlay and dismiss with Esc.
        win.toggleShortcuts();
        QCOMPARE(win.shortcutsOverlay()->isVisible(), true);
        win.handleEscape();
        QCOMPARE(win.shortcutsOverlay()->isVisible(), false);

        // Open find pill and verify typing does not break.
        win.toggleFind();
        QCOMPARE(win.findPill()->isVisible(), true);
        QTest::keyClicks(win.findPill()->findChild<QLineEdit *>(), QStringLiteral("searchable"));
        QCOMPARE(win.view()->matchCount(), 1);

        // Esc closes find pill first rather than quitting.
        win.handleEscape();
        QCOMPARE(win.findPill()->isVisible(), false);
        QCOMPARE(win.view()->matchCount(), 0);

        // Regression test: destroying MainWindow while FindPill input has focus
        // must not fire FocusOut signals into partially-destroyed MainWindow.
        {
            MainWindow focusedWin(theme, translator, &picker);
            focusedWin.documentController().loadFile(mdPath);
            focusedWin.show();
            QVERIFY(QTest::qWaitForWindowExposed(&focusedWin));
            focusedWin.toggleFind();
            QCOMPARE(focusedWin.findPill()->isVisible(), true);
        }
    }

    void directoryArgumentAndStartDirectoryFallback()
    {
        QTemporaryDir themeDir;
        QTemporaryDir targetDir;
        QTemporaryDir nestedDir;
        const QString nestedFile = nestedDir.filePath(QStringLiteral("doc.md"));
        QVERIFY(writeFileBytes(nestedFile, "# Nested\n\nBody.\n"));

        QCOMPARE(MainWindow::resolveFallbackDirectory(QStringLiteral("/")), QDir::homePath());
        QCOMPARE(MainWindow::resolveFallbackDirectory(targetDir.path()),
                 QFileInfo(targetDir.path()).canonicalFilePath());

        Theme theme(themeDir.path());
        Translator translator(themeDir.filePath(QStringLiteral("language")), QStringLiteral(":/i18n"));

        // 1. Existing directory argument with auto-open enabled opens picker in that dir.
        {
            FakeFilePicker picker(QString{});
            MainWindow win(theme, translator, &picker);
            win.openTargetArgument(targetDir.path(), true);
            win.show();
            QVERIFY(QTest::qWaitForWindowExposed(&win));
            QTRY_COMPARE(picker.openCalls, 1);
            QCOMPARE(picker.lastStartDirectory, QFileInfo(targetDir.path()).canonicalFilePath());
        }

        // 2. Existing directory argument with --no-open remembers dir without auto-opening picker.
        {
            FakeFilePicker picker(nestedFile);
            MainWindow win(theme, translator, &picker);
            win.openTargetArgument(targetDir.path(), false);
            win.show();
            QVERIFY(QTest::qWaitForWindowExposed(&win));
            QTest::qWait(160);
            QCOMPARE(picker.openCalls, 0);
            QCOMPARE(win.pickerStartDirectory(), QFileInfo(targetDir.path()).canonicalFilePath());

            win.openFilePicker();
            QCOMPARE(picker.openCalls, 1);
            QCOMPARE(picker.lastStartDirectory, QFileInfo(targetDir.path()).canonicalFilePath());
            // Once a file is loaded, picker prefers that file's directory.
            QCOMPARE(win.pickerStartDirectory(), QFileInfo(nestedDir.path()).canonicalFilePath());
        }

        // 3. Non-existent directory falls back cleanly to cwd -> $HOME without failing.
        {
            FakeFilePicker picker(QString{});
            MainWindow win(theme, translator, &picker);
            const QString expectedFallback = MainWindow::resolveFallbackDirectory(QDir::currentPath());
            win.openTargetArgument(targetDir.filePath(QStringLiteral("does-not-exist")), true);
            win.show();
            QVERIFY(QTest::qWaitForWindowExposed(&win));
            QTRY_COMPARE(picker.openCalls, 1);
            QCOMPARE(picker.lastStartDirectory, expectedFallback);
        }
    }

    void marginWheelSpeedAndScrollBarFade()
    {
        QString longMd;
        for (int i = 0; i < 120; ++i)
            longMd += QStringLiteral("Paragraph %1 with plenty of readable content to span multiple lines.\n\n").arg(i);

        MarkdownView view;
        view.resize(1280, 600);
        view.setMarkdownContent(longMd, QDir::tempPath());
        view.show();
        QVERIFY(QTest::qWaitForWindowExposed(&view));

        // Scrollbar starts completely hidden when a fresh document opens.
        QCOMPARE(view.scrollBarOpacity(), 0.0);

        // Compare identical mouse-wheel events (pixelDelta=0, angleDelta=-120) inside
        // the centered text pane vs. on the left margin.
        const QPointF vpCenter(view.viewport()->width() / 2.0, view.viewport()->height() / 2.0);
        QWheelEvent vpWheel(vpCenter, view.viewport()->mapToGlobal(vpCenter),
                            QPoint(), QPoint(0, -120),
                            Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(view.viewport(), &vpWheel);
        const int deltaViewport = view.currentScrollY();
        QVERIFY(deltaViewport > 0);

        view.setScrollY(0);
        QCOMPARE(view.currentScrollY(), 0);

        const QPointF marginPos(12.0, 200.0);
        QVERIFY(!view.viewport()->geometry().contains(marginPos.toPoint()));
        QWheelEvent marginWheel(marginPos, view.mapToGlobal(marginPos),
                                QPoint(), QPoint(0, -120),
                                Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(&view, &marginWheel);
        const int deltaMargin = view.currentScrollY();
        QCOMPARE(deltaMargin, deltaViewport);

        // Scrollbar fades in quickly on scroll, holds for ~1s, then fades back to 0.
        QTRY_VERIFY_WITH_TIMEOUT(view.scrollBarOpacity() > 0.9, 500);
        QTest::qWait(500);
        QVERIFY(view.scrollBarOpacity() > 0.9);
        QTRY_VERIFY_WITH_TIMEOUT(view.scrollBarOpacity() <= 0.01, 2000);
    }

    void codeBlockCopyShiftRawMarkdownAndMouseHistory()
    {
        QTemporaryDir dir;
        const QString mdPath = dir.filePath(QStringLiteral("snippets.md"));
        QString longMd = QStringLiteral("# Snippets\n\n");
        for (int i = 0; i < 10; ++i)
            longMd += QStringLiteral("Intro paragraph %1 with extra text so we can scroll before copying.\n\n").arg(i);
        longMd += QStringLiteral(
            "```python\nprint(\"hi\")\n```\n\n"
            "```madeuplang\nplain text body\n```\n\n"
            "````markdown\n```js\nconsole.log(1);\n```\n````\n");
        QVERIFY(writeFileBytes(mdPath, longMd.toUtf8()));

        // Also test MarkdownRenderer's per-block language & rawMarkdown output directly.
        MarkdownRenderer renderer;
        const RenderedDocument rendered = renderer.render(longMd, Theme::defaultPalette());
        QCOMPARE(rendered.frames.size(), 3);
        QCOMPARE(rendered.frames.at(0).language, QStringLiteral("Python"));
        QCOMPARE(rendered.frames.at(0).rawCode, QStringLiteral("print(\"hi\")"));
        QCOMPARE(rendered.frames.at(0).rawMarkdown, QStringLiteral("```python\nprint(\"hi\")\n```"));
        QCOMPARE(rendered.frames.at(1).language, QString());
        QCOMPARE(rendered.frames.at(2).language, QStringLiteral("Markdown"));
        QCOMPARE(rendered.frames.at(2).rawMarkdown,
                 QStringLiteral("````markdown\n```js\nconsole.log(1);\n```\n````"));

        QTemporaryDir themeDir;
        const QString langFile = dir.filePath(QStringLiteral("language"));
        Theme theme(themeDir.path());
        Translator translator(langFile, QStringLiteral(":/i18n"));
        MainWindow win(theme, translator);
        win.documentController().loadFile(mdPath);
        win.show();
        QVERIFY(QTest::qWaitForWindowExposed(&win));

        MarkdownView *view = win.view();
        QVERIFY(view != nullptr);
        const int targetScroll = std::min(180, view->verticalScrollBar()->maximum());
        view->setScrollY(targetScroll);
        const int savedScroll = view->currentScrollY();

        QSignalSpy copySpy(view, &MarkdownView::codeCopied);

        const QRect copyRect = view->copyButtonViewportRect(0);
        QVERIFY(copyRect.isValid());
        const QPoint clickPos = copyRect.center();

        // Hovering the copy icon waits ~400ms then fades in "Copy text", flipping immediately
        // to "Copy raw Markdown" while Shift is held.
        QMouseEvent hoverMove(QEvent::MouseMove, QPointF(clickPos), view->viewport()->mapToGlobal(QPointF(clickPos)),
                              Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(view->viewport(), &hoverMove);
        QCOMPARE(view->copyHoverOpacity(), 0.0);
        QTRY_VERIFY_WITH_TIMEOUT(view->copyHoverOpacity() > 0.9, 900);
        QCOMPARE(view->activeCopyHoverText(), QStringLiteral("Copy text"));

        QTest::keyPress(view, Qt::Key_Shift);
        QCOMPARE(view->isShiftHeld(), true);
        QCOMPARE(view->activeCopyHoverText(), QStringLiteral("Copy raw Markdown"));
        QTest::keyRelease(view, Qt::Key_Shift);
        QCOMPARE(view->isShiftHeld(), false);
        QCOMPARE(view->activeCopyHoverText(), QStringLiteral("Copy text"));

        // Normal click on the copy icon copies plain code (no fences).
        QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::NoModifier, clickPos);
        QCOMPARE(copySpy.count(), 1);
        QCOMPARE(copySpy.at(0).at(0).toBool(), false);
        QCOMPARE(QApplication::clipboard()->text(), QStringLiteral("print(\"hi\")"));

        // Shift+click copies the fenced raw Markdown code block.
        QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::ShiftModifier, clickPos);
        QCOMPARE(copySpy.count(), 2);
        QCOMPARE(copySpy.at(1).at(0).toBool(), true);
        QCOMPARE(QApplication::clipboard()->text(), QStringLiteral("```python\nprint(\"hi\")\n```"));

        // Pasting the copied Markdown opens it as a standalone clipboard preview and records history.
        win.openFromClipboard();
        QCOMPARE(win.documentController().displayTitle(), QStringLiteral("Clipboard"));
        QCOMPARE(win.documentController().rawMarkdown(), QStringLiteral("```python\nprint(\"hi\")\n```"));
        QVERIFY(win.documentController().canGoBack());

        // Mouse Back button returns to the original document at its saved scroll position.
        QMouseEvent backEvent(QEvent::MouseButtonPress,
                              QPointF(view->viewport()->width() / 2.0, view->viewport()->height() / 2.0),
                              view->viewport()->mapToGlobal(QPointF(view->viewport()->width() / 2.0, view->viewport()->height() / 2.0)),
                              Qt::BackButton, Qt::BackButton, Qt::NoModifier);
        QApplication::sendEvent(view->viewport(), &backEvent);
        QCOMPARE(win.documentController().displayTitle(), QStringLiteral("snippets.md"));
        QCOMPARE(view->currentScrollY(), savedScroll);
        QVERIFY(win.documentController().canGoForward());

        // Mouse Forward button returns to the Clipboard preview.
        QMouseEvent fwdEvent(QEvent::MouseButtonPress,
                             QPointF(view->viewport()->width() / 2.0, view->viewport()->height() / 2.0),
                             view->viewport()->mapToGlobal(QPointF(view->viewport()->width() / 2.0, view->viewport()->height() / 2.0)),
                             Qt::ForwardButton, Qt::ForwardButton, Qt::NoModifier);
        QApplication::sendEvent(view->viewport(), &fwdEvent);
        QCOMPARE(win.documentController().displayTitle(), QStringLiteral("Clipboard"));
        QCOMPARE(win.documentController().rawMarkdown(), QStringLiteral("```python\nprint(\"hi\")\n```"));
    }

    void multiFileLaunchPlanAndDropSpawning()
    {
        // CLI multi-target launch plan obeys the 5-window default cap and overrides.
        const QStringList five{QStringLiteral("1.md"), QStringLiteral("2.md"), QStringLiteral("3.md"),
                               QStringLiteral("4.md"), QStringLiteral("5.md")};
        const LaunchPlan fivePlan = planMultiTargetLaunch(five, kDefaultMaxWindows, false, true, true);
        QCOMPARE(fivePlan.refused, false);
        QCOMPARE(fivePlan.primaryTarget, QStringLiteral("1.md"));
        QCOMPARE(fivePlan.siblingArgLists.size(), 4);
        QCOMPARE(fivePlan.siblingArgLists.at(0),
                 (QStringList{QStringLiteral("--commonmark"), QStringLiteral("--no-open"),
                              QStringLiteral("--"), QStringLiteral("2.md")}));

        QStringList six = five;
        six << QStringLiteral("6.md");
        const LaunchPlan refusedPlan = planMultiTargetLaunch(six, kDefaultMaxWindows, false, false, false);
        QCOMPARE(refusedPlan.refused, true);
        QVERIFY(refusedPlan.errorMessage.contains(QStringLiteral("--all")));
        QVERIFY(refusedPlan.errorMessage.contains(QStringLiteral("--max-windows")));

        const LaunchPlan allPlan = planMultiTargetLaunch(six, kDefaultMaxWindows, true, false, false);
        QCOMPARE(allPlan.refused, false);
        QCOMPARE(allPlan.siblingArgLists.size(), 5);

        const LaunchPlan maxSixPlan = planMultiTargetLaunch(six, 6, false, false, false);
        QCOMPARE(maxSixPlan.refused, false);
        QCOMPARE(maxSixPlan.siblingArgLists.size(), 5);

        const LaunchPlan badMaxPlan = planMultiTargetLaunch(five, 0, false, false, false);
        QCOMPARE(badMaxPlan.refused, true);

        // Drag-and-drop opens the first Markdown file and spawns capped sibling windows.
        QTemporaryDir dir;
        QList<QUrl> urls;
        QStringList filePaths;
        for (int i = 1; i <= 7; ++i) {
            const QString p = dir.filePath(QStringLiteral("doc%1.md").arg(i));
            QVERIFY(writeFileBytes(p, QStringLiteral("# Doc %1\n").arg(i).toUtf8()));
            filePaths.append(p);
            urls.append(QUrl::fromLocalFile(p));
        }
        const QString nonMdPath = dir.filePath(QStringLiteral("ignored.png"));
        QVERIFY(writeFileBytes(nonMdPath, "png"));

        QTemporaryDir themeDir;
        const QString langFile = dir.filePath(QStringLiteral("language"));
        Theme theme(themeDir.path());
        Translator translator(langFile, QStringLiteral(":/i18n"));
        FakeFilePicker picker(QString{});
        MainWindow win(theme, translator, &picker);
        win.view()->setHardSoftBreaks(false);
        win.show();
        QVERIFY(QTest::qWaitForWindowExposed(&win));

        QVERIFY(win.acceptDrops());
        QVERIFY(!win.view()->acceptDrops());
        QVERIFY(!win.view()->viewport()->acceptDrops());

        QVector<QStringList> spawned;
        win.setSiblingLauncher([&spawned](const QStringList &args) {
            spawned.append(args);
            return true;
        });

        QVERIFY(!win.openDroppedUrls({QUrl::fromLocalFile(nonMdPath)}));
        QVERIFY(spawned.isEmpty());

        QVERIFY(win.openDroppedUrls({urls.at(0), urls.at(1), urls.at(1), urls.at(2)}));
        QCOMPARE(win.documentController().filePath(), QFileInfo(filePaths.at(0)).absoluteFilePath());
        QCOMPARE(spawned.size(), 2);
        QCOMPARE(spawned.at(0), (QStringList{QStringLiteral("--commonmark"), QStringLiteral("--"), filePaths.at(1)}));
        QCOMPARE(spawned.at(1), (QStringList{QStringLiteral("--commonmark"), QStringLiteral("--"), filePaths.at(2)}));
        QVERIFY(!win.noticeOverlay()->isVisible());

        spawned.clear();
        QVERIFY(win.openDroppedUrls(urls));
        QCOMPARE(spawned.size(), kDefaultMaxWindows - 1);
        QCOMPARE(spawned.last().last(), filePaths.at(4));
        QVERIFY(win.noticeOverlay()->isVisible());
        QVERIFY(win.noticeOverlay()->titleText().contains(QStringLiteral("5")));
        QVERIFY(win.noticeOverlay()->titleText().contains(QStringLiteral("7")));
        QCOMPARE(win.noticeOverlay()->skippedNames(),
                 (QStringList{QStringLiteral("doc6.md"), QStringLiteral("doc7.md")}));

        win.handleEscape();
        QVERIFY(!win.noticeOverlay()->isVisible());

        spawned.clear();
        QVERIFY(win.openDroppedUrls(urls));
        QVERIFY(win.noticeOverlay()->isVisible());
        win.noticeOverlay()->okButton()->click();
        QVERIFY(!win.noticeOverlay()->isVisible());
    }
};

QTEST_MAIN(OmareadTests)
#include "omaread_tests.moc"
