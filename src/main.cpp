// omaread — fast, minimal, chrome-free Omarchy Markdown viewer.

#include "document.h"
#include "mainwindow.h"
#include "theme.h"
#include "translator.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QFile>
#include <QIcon>

#include <cstdio>
#include <cstring>
#include <unistd.h>

namespace {

void printUsage()
{
    std::fputs(
        "omaread 0.1.0 - Fast, minimal, theme-aware Omarchy Markdown viewer\n\n"
        "Usage: omaread [options] [file]\n\n"
        "Arguments:\n"
        "  [file]                  Markdown file to open, or '-' to read from stdin\n\n"
        "Options:\n"
        "  -c, --clipboard         Open Markdown path or content from clipboard\n"
        "  --commonmark            Use CommonMark soft line breaks instead of hard breaks\n"
        "  --soft-wraps            Alias for --commonmark\n"
        "  -h, --help              Show this help and exit\n"
        "  -v, --version           Show version information and exit\n",
        stdout);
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
        if (std::strcmp(argv[i], "-h") == 0 || std::strcmp(argv[i], "--help") == 0) {
            printUsage();
            return 0;
        }
        if (std::strcmp(argv[i], "-v") == 0 || std::strcmp(argv[i], "--version") == 0) {
            std::puts("omaread 0.1.0");
            return 0;
        }
    }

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
    const QCommandLineOption commonmarkOpt(
        QStringLiteral("commonmark"),
        QStringLiteral("Use CommonMark soft line breaks instead of hard breaks"));
    const QCommandLineOption softWrapsOpt(
        QStringLiteral("soft-wraps"),
        QStringLiteral("Alias for --commonmark"));
    parser.addOption(clipboardOpt);
    parser.addOption(commonmarkOpt);
    parser.addOption(softWrapsOpt);
    parser.addPositionalArgument(QStringLiteral("file"),
                                 QStringLiteral("Markdown file to open, or '-' to read from stdin"),
                                 QStringLiteral("[file]"));
    parser.process(app);

    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
    MainWindow window(theme, translator);
    if (parser.isSet(commonmarkOpt) || parser.isSet(softWrapsOpt))
        window.view()->setHardSoftBreaks(false);

    const QStringList args = parser.positionalArguments();
    const QString target = args.isEmpty() ? QString() : args.constFirst();

    if (target == QLatin1String("-")) {
        bool overflowed = false;
        const QByteArray data = readCappedStdin(DocumentController::maxFileBytes(), overflowed);
        if (!overflowed)
            window.documentController().loadStdin(data);
    } else if (!target.isEmpty()) {
        window.documentController().loadFile(target);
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
