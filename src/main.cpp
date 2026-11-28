// omaread — fast, minimal, chrome-free Omarchy Markdown viewer.

#include "document.h"
#include "launchplan.h"
#include "mainwindow.h"
#include "theme.h"
#include "translator.h"
#include "usage.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QFile>
#include <QIcon>
#include <QLoggingCategory>
#include <QProcess>

#include <cstdio>
#include <cstring>
#include <unistd.h>

namespace {

void printUsage()
{
    std::fputs(omareadUsageText(), stdout);
}

QByteArray readCappedStdin(qint64 maxBytes, bool &overflowed)
{
    overflowed = false;
    QFile in;
    if (!in.open(STDIN_FILENO, QIODevice::ReadOnly))
        return {};
    QByteArray buffer;
    while (!in.atEnd()) {
        const QByteArray chunk = in.read(65536);
        if (chunk.isEmpty())
            break;
        if (buffer.size() + chunk.size() > maxBytes) {
            overflowed = true;
            return {};
        }
        buffer.append(chunk);
    }
    return buffer;
}

} // namespace

int main(int argc, char *argv[])
{
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--") == 0)
            break;
        if (std::strcmp(argv[i], "-h") == 0 || std::strcmp(argv[i], "--help") == 0) {
            printUsage();
            return 0;
        }
        if (std::strcmp(argv[i], "-v") == 0 || std::strcmp(argv[i], "--version") == 0) {
            std::puts("omaread 0.1.0");
            return 0;
        }
    }

    if (qEnvironmentVariableIsEmpty("QT_LOGGING_RULES"))
        QLoggingCategory::setFilterRules(QStringLiteral("qt.qpa.services.warning=false"));

    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("omaread"));
    app.setApplicationVersion(QStringLiteral("0.1.0"));

    // Matches the window to omaread.desktop so the compositor (Wayland app_id)
    // and launcher pick up the installed icon.
    app.setDesktopFileName(QStringLiteral("omaread"));
    app.setWindowIcon(QIcon::fromTheme(QStringLiteral("omaread")));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Minimal, theme-aware Omarchy Markdown viewer"));
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption clipboardOpt(
        {QStringLiteral("c"), QStringLiteral("clipboard")},
        QStringLiteral("Open Markdown file path or content from clipboard"));
    const QCommandLineOption noOpenOpt(
        QStringLiteral("no-open"),
        QStringLiteral("Do not open the file picker automatically when given a directory"));
    const QCommandLineOption commonmarkOpt(
        QStringLiteral("commonmark"),
        QStringLiteral("Use CommonMark soft line breaks instead of hard breaks"));
    const QCommandLineOption softWrapsOpt(
        QStringLiteral("soft-wraps"),
        QStringLiteral("Alias for --commonmark"));
    const QCommandLineOption maxWindowsOpt(
        QStringLiteral("max-windows"),
        QStringLiteral("Maximum number of windows to open at once"),
        QStringLiteral("n"));
    const QCommandLineOption allOpt(
        QStringLiteral("all"),
        QStringLiteral("Open all passed targets without the default cap"));
    parser.addOption(clipboardOpt);
    parser.addOption(noOpenOpt);
    parser.addOption(commonmarkOpt);
    parser.addOption(softWrapsOpt);
    parser.addOption(maxWindowsOpt);
    parser.addOption(allOpt);
    parser.addPositionalArgument(QStringLiteral("file"),
                                 QStringLiteral("Markdown file(s) or directory to open, or '-' for stdin"),
                                 QStringLiteral("[file|dir ...]"));
    parser.process(app);

    int maxWindows = kDefaultMaxWindows;
    if (parser.isSet(maxWindowsOpt)) {
        bool ok = false;
        const int parsed = parser.value(maxWindowsOpt).toInt(&ok);
        if (!ok || parsed < 1) {
            std::fprintf(stderr, "omaread: invalid --max-windows value: %s\n",
                         parser.value(maxWindowsOpt).toUtf8().constData());
            return 1;
        }
        maxWindows = parsed;
    }

    const bool commonmark = parser.isSet(commonmarkOpt) || parser.isSet(softWrapsOpt);
    const bool noOpen = parser.isSet(noOpenOpt);
    const QStringList args = parser.positionalArguments();
    const LaunchPlan plan = planMultiTargetLaunch(
        args, maxWindows, parser.isSet(allOpt), commonmark, noOpen);
    if (plan.refused) {
        std::fprintf(stderr, "%s\n", plan.errorMessage.toUtf8().constData());
        return 1;
    }

    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
    MainWindow window(theme, translator);
    if (commonmark)
        window.view()->setHardSoftBreaks(false);

    for (const QStringList &childArgs : plan.siblingArgLists)
        QProcess::startDetached(app.applicationFilePath(), childArgs);

    const QString &target = plan.primaryTarget;

    if (target == QLatin1String("-")) {
        bool overflowed = false;
        const QByteArray data = readCappedStdin(DocumentController::maxFileBytes(), overflowed);
        if (!overflowed)
            window.documentController().loadStdin(data);
    } else if (!target.isEmpty()) {
        window.openTargetArgument(target, !noOpen);
    } else if (parser.isSet(clipboardOpt)) {
        window.scheduleOpenFromClipboard();
    } else if (!isatty(STDIN_FILENO)) {
        bool overflowed = false;
        const QByteArray data = readCappedStdin(DocumentController::maxFileBytes(), overflowed);
        if (!overflowed && !data.isEmpty())
            window.documentController().loadStdin(data);
    }

    window.show();
    return app.exec();
}
