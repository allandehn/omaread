// Theme watching follows Omacut (MIT, David Heinemeier Hansson).
#include "theme.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStandardPaths>
#include <cmath>

namespace {

QColor parseColorOr(const QHash<QString, QString> &map, const QString &key, const QColor &fallback)
{
    const auto it = map.constFind(key);
    if (it == map.constEnd())
        return fallback;
    const QColor c(it.value());
    return c.isValid() ? c : fallback;
}

QString contrastingName(const QColor &bg)
{
    return Theme::relativeLuminance(bg) > 0.179 ? QStringLiteral("black") : QStringLiteral("white");
}

QColor contrastingColor(const QColor &bg)
{
    return Theme::relativeLuminance(bg) > 0.179 ? QColor(QStringLiteral("#111116"))
                                                : QColor(QStringLiteral("#ffffff"));
}

void finalizeDerivedColors(ThemePalette &p)
{
    // Derive subtle surface tints from background/foreground so partial or
    // custom colors.toml files look balanced in both dark and light modes.
    if (p.isDark) {
        p.codeBackground = p.lighterBackground.isValid()
                               ? Theme::blend(p.background, p.lighterBackground, 0.72)
                               : Theme::blend(p.background, p.foreground, 0.06);
        p.inlineCodeBackground = Theme::blend(p.background, p.foreground, 0.09);
        p.blockquoteBackground = Theme::blend(p.background, p.accent, 0.05);
        p.tableHeaderBackground = Theme::blend(p.background, p.foreground, 0.07);
        p.tableAltRowBackground = Theme::blend(p.background, p.foreground, 0.025);
        p.border = p.muted.isValid() ? Theme::blend(p.background, p.muted, 0.55)
                                     : Theme::blend(p.background, p.foreground, 0.16);
        p.overlayBackground = p.darkBackground.isValid()
                                  ? Theme::blend(p.darkBackground, p.background, 0.35)
                                  : Theme::blend(p.background, QColor(Qt::black), 0.18);
        p.overlayBorder = Theme::blend(p.background, p.foreground, 0.20);
        p.highlightBackground = Theme::blend(p.background, p.yellow, 0.28);
        p.searchMatchBackground = Theme::blend(p.background, p.yellow, 0.35);
    } else {
        p.codeBackground = Theme::blend(p.background, p.foreground, 0.045);
        p.inlineCodeBackground = Theme::blend(p.background, p.foreground, 0.075);
        p.blockquoteBackground = Theme::blend(p.background, p.accent, 0.055);
        p.tableHeaderBackground = Theme::blend(p.background, p.foreground, 0.06);
        p.tableAltRowBackground = Theme::blend(p.background, p.foreground, 0.02);
        p.border = p.muted.isValid() ? Theme::blend(p.background, p.muted, 0.65)
                                     : Theme::blend(p.background, p.foreground, 0.16);
        p.overlayBackground = Theme::blend(p.background, Qt::white, 0.55);
        p.overlayBorder = Theme::blend(p.background, p.foreground, 0.22);
        p.highlightBackground = Theme::blend(p.background, p.yellow, 0.32);
        p.searchMatchBackground = Theme::blend(p.background, p.yellow, 0.40);
    }
    p.overlayBackground.setAlpha(242);
    p.tooltipBackground = p.background;
    p.tooltipBackground.setAlphaF(0.97);
    p.tooltipForeground = p.foreground;
    p.tooltipBorder = p.overlayBorder;
}

} // namespace

bool ThemePalette::operator==(const ThemePalette &other) const
{
    return isDark == other.isDark
        && background == other.background
        && darkBackground == other.darkBackground
        && darkerBackground == other.darkerBackground
        && lighterBackground == other.lighterBackground
        && foreground == other.foreground
        && darkForeground == other.darkForeground
        && lightForeground == other.lightForeground
        && brightForeground == other.brightForeground
        && accent == other.accent
        && accentForeground == other.accentForeground
        && selection == other.selection
        && muted == other.muted
        && tooltipBackground == other.tooltipBackground
        && tooltipForeground == other.tooltipForeground
        && tooltipBorder == other.tooltipBorder
        && red == other.red
        && yellow == other.yellow
        && orange == other.orange
        && green == other.green
        && cyan == other.cyan
        && blue == other.blue
        && magenta == other.magenta
        && brown == other.brown
        && brightRed == other.brightRed
        && brightYellow == other.brightYellow
        && brightGreen == other.brightGreen
        && brightCyan == other.brightCyan
        && brightBlue == other.brightBlue
        && brightMagenta == other.brightMagenta;
}

double Theme::relativeLuminance(const QColor &color)
{
    auto linear = [](double v) {
        return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * linear(color.redF())
         + 0.7152 * linear(color.greenF())
         + 0.0722 * linear(color.blueF());
}

QColor Theme::blend(const QColor &a, const QColor &b, double t)
{
    const double u = std::clamp(t, 0.0, 1.0);
    return QColor::fromRgbF(
        a.redF() * (1.0 - u) + b.redF() * u,
        a.greenF() * (1.0 - u) + b.greenF() * u,
        a.blueF() * (1.0 - u) + b.blueF() * u,
        a.alphaF() * (1.0 - u) + b.alphaF() * u);
}

ThemePalette Theme::defaultPalette()
{
    ThemePalette p;
    p.isDark = true;

    p.background = QColor(QStringLiteral("#1a1b26"));
    p.darkBackground = QColor(QStringLiteral("#13141c"));
    p.darkerBackground = QColor(QStringLiteral("#0e0e14"));
    p.lighterBackground = QColor(QStringLiteral("#24283b"));

    p.foreground = QColor(QStringLiteral("#c0caf5"));
    p.darkForeground = QColor(QStringLiteral("#6b7499"));
    p.lightForeground = QColor(QStringLiteral("#d2daf8"));
    p.brightForeground = QColor(QStringLiteral("#e2e8ff"));

    p.accent = QColor(QStringLiteral("#FFD60A"));
    p.accentForeground = contrastingColor(p.accent);
    p.selection = QColor(QStringLiteral("#292e42"));
    p.muted = QColor(QStringLiteral("#414868"));

    p.red = QColor(QStringLiteral("#f7768e"));
    p.yellow = QColor(QStringLiteral("#e0af68"));
    p.orange = QColor(QStringLiteral("#ff9e64"));
    p.green = QColor(QStringLiteral("#9ece6a"));
    p.cyan = QColor(QStringLiteral("#7dcfff"));
    p.blue = QColor(QStringLiteral("#7aa2f7"));
    p.magenta = QColor(QStringLiteral("#bb9af7"));
    p.brown = QColor(QStringLiteral("#75493d"));

    p.brightRed = QColor(QStringLiteral("#ff7a93"));
    p.brightYellow = QColor(QStringLiteral("#ff9e64"));
    p.brightGreen = QColor(QStringLiteral("#b9f27c"));
    p.brightCyan = QColor(QStringLiteral("#0db9d7"));
    p.brightBlue = QColor(QStringLiteral("#7da6ff"));
    p.brightMagenta = QColor(QStringLiteral("#c9a9ff"));

    finalizeDerivedColors(p);
    return p;
}

ThemePalette Theme::parseColorsToml(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return defaultPalette();

    QHash<QString, QString> raw;
    const QString content = QString::fromUtf8(file.readAll());
    static const QRegularExpression lineRe(
        QStringLiteral(R"re(^\s*([a-zA-Z0-9_]+)\s*=\s*["']([^"']*)["'])re"),
        QRegularExpression::MultilineOption);
    auto it = lineRe.globalMatch(content);
    while (it.hasNext()) {
        const auto match = it.next();
        raw.insert(match.captured(1).trimmed(), match.captured(2).trimmed());
    }

    if (raw.isEmpty())
        return defaultPalette();

    ThemePalette p = defaultPalette();

    // Determine light vs dark from explicit `mode` when present, otherwise by
    // checking the relative luminance of `background`.
    const QColor bg = parseColorOr(raw, QStringLiteral("background"), p.background);
    const QString mode = raw.value(QStringLiteral("mode")).toLower();
    if (mode == QLatin1String("light"))
        p.isDark = false;
    else if (mode == QLatin1String("dark"))
        p.isDark = true;
    else
        p.isDark = relativeLuminance(bg) <= 0.179;

    // Seed sensible light-mode defaults before applying parsed overrides so a
    // minimal light theme file (e.g. only background + foreground + accent)
    // still gets readable light-mode syntax colors.
    if (!p.isDark) {
        p.foreground = QColor(QStringLiteral("#4c4f69"));
        p.darkForeground = QColor(QStringLiteral("#7c7f93"));
        p.lightForeground = QColor(QStringLiteral("#3c3f55"));
        p.brightForeground = QColor(QStringLiteral("#1f2335"));
        p.selection = QColor(QStringLiteral("#ccd0da"));
        p.muted = QColor(QStringLiteral("#acb0be"));
        p.red = QColor(QStringLiteral("#d20f39"));
        p.yellow = QColor(QStringLiteral("#b86b00"));
        p.orange = QColor(QStringLiteral("#d84e2b"));
        p.green = QColor(QStringLiteral("#2e851b"));
        p.cyan = QColor(QStringLiteral("#117a82"));
        p.blue = QColor(QStringLiteral("#1e66f5"));
        p.magenta = QColor(QStringLiteral("#8839ef"));
        p.brown = QColor(QStringLiteral("#6c2715"));
        p.brightRed = p.red;
        p.brightYellow = p.yellow;
        p.brightGreen = p.green;
        p.brightCyan = p.cyan;
        p.brightBlue = p.blue;
        p.brightMagenta = p.magenta;
    }

    p.background = bg;
    p.foreground = parseColorOr(raw, QStringLiteral("foreground"), p.foreground);
    p.accent = parseColorOr(raw, QStringLiteral("accent"), p.accent);
    p.accentForeground = contrastingColor(p.accent);

    p.darkBackground = parseColorOr(
        raw, QStringLiteral("dark_background"),
        p.isDark ? blend(p.background, Qt::black, 0.25) : blend(p.background, Qt::black, 0.06));
    p.darkerBackground = parseColorOr(
        raw, QStringLiteral("darker_background"),
        p.isDark ? blend(p.background, Qt::black, 0.45) : blend(p.background, Qt::black, 0.12));
    p.lighterBackground = parseColorOr(
        raw, QStringLiteral("lighter_background"),
        p.isDark ? blend(p.background, p.foreground, 0.08) : blend(p.background, p.foreground, 0.05));

    p.darkForeground = parseColorOr(
        raw, QStringLiteral("dark_foreground"),
        blend(p.foreground, p.background, 0.42));
    p.lightForeground = parseColorOr(
        raw, QStringLiteral("light_foreground"),
        blend(p.foreground, contrastingColor(p.background), 0.15));
    p.brightForeground = parseColorOr(
        raw, QStringLiteral("bright_foreground"),
        blend(p.foreground, contrastingColor(p.background), 0.35));

    p.selection = parseColorOr(
        raw, QStringLiteral("selection"),
        blend(p.background, p.accent, 0.22));
    p.muted = parseColorOr(
        raw, QStringLiteral("muted"),
        blend(p.background, p.foreground, 0.28));

    p.red = parseColorOr(raw, QStringLiteral("red"), p.red);
    p.yellow = parseColorOr(raw, QStringLiteral("yellow"), p.yellow);
    p.orange = parseColorOr(raw, QStringLiteral("orange"), p.orange);
    p.green = parseColorOr(raw, QStringLiteral("green"), p.green);
    p.cyan = parseColorOr(raw, QStringLiteral("cyan"), p.cyan);
    p.blue = parseColorOr(raw, QStringLiteral("blue"), p.blue);
    p.magenta = parseColorOr(raw, QStringLiteral("magenta"), p.magenta);
    p.brown = parseColorOr(raw, QStringLiteral("brown"), p.brown);

    p.brightRed = parseColorOr(raw, QStringLiteral("bright_red"), p.red);
    p.brightYellow = parseColorOr(raw, QStringLiteral("bright_yellow"), p.yellow);
    p.brightGreen = parseColorOr(raw, QStringLiteral("bright_green"), p.green);
    p.brightCyan = parseColorOr(raw, QStringLiteral("bright_cyan"), p.cyan);
    p.brightBlue = parseColorOr(raw, QStringLiteral("bright_blue"), p.blue);
    p.brightMagenta = parseColorOr(raw, QStringLiteral("bright_magenta"), p.magenta);

    finalizeDerivedColors(p);
    return p;
}

QString Theme::readAccent(const QString &path)
{
    return parseColorsToml(path).accent.name();
}

void Theme::applyShellTomlTooltip(const QString &shellTomlPath, ThemePalette &palette)
{
    QFile file(shellTomlPath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return;

    QString section;
    QHash<QString, QString> kv;
    while (!file.atEnd()) {
        const QString rawLine = QString::fromUtf8(file.readLine());
        QString line = rawLine.trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
            continue;
        if (line.startsWith(QLatin1Char('[')) && line.endsWith(QLatin1Char(']'))) {
            section = line.mid(1, line.size() - 2).trimmed().toLower();
            continue;
        }
        if (section != QLatin1String("tooltip"))
            continue;

        const int eq = line.indexOf(QLatin1Char('='));
        if (eq <= 0)
            continue;
        const QString key = line.left(eq).trimmed().toLower();
        QString val = line.mid(eq + 1).trimmed();
        if (val.size() >= 2
            && ((val.front() == QLatin1Char('"') && val.back() == QLatin1Char('"'))
                || (val.front() == QLatin1Char('\'') && val.back() == QLatin1Char('\'')))) {
            val = val.mid(1, val.size() - 2).trimmed();
        } else {
            const int hashComment = val.indexOf(QLatin1Char('#'));
            if (hashComment > 0)
                val = val.left(hashComment).trimmed();
        }
        kv.insert(key, val);
    }

    if (kv.contains(QStringLiteral("background"))) {
        const QColor c(kv.value(QStringLiteral("background")));
        if (c.isValid()) {
            const qreal prevAlpha = palette.tooltipBackground.alphaF();
            palette.tooltipBackground = c;
            palette.tooltipBackground.setAlphaF(prevAlpha);
        }
    }
    if (kv.contains(QStringLiteral("background-alpha"))) {
        bool ok = false;
        const double alpha = kv.value(QStringLiteral("background-alpha")).toDouble(&ok);
        if (ok)
            palette.tooltipBackground.setAlphaF(std::clamp(alpha, 0.0, 1.0));
    }
    if (kv.contains(QStringLiteral("text"))) {
        const QColor c(kv.value(QStringLiteral("text")));
        if (c.isValid())
            palette.tooltipForeground = c;
    }
    if (kv.contains(QStringLiteral("border"))) {
        const QString rawBorder = kv.value(QStringLiteral("border"));
        const QColor c(rawBorder);
        if (c.isValid())
            palette.tooltipBorder = c;
        else if (rawBorder.startsWith(QLatin1String("hyprland."), Qt::CaseInsensitive))
            palette.tooltipBorder = blend(palette.overlayBorder, palette.accent, 0.55);
    }
    if (kv.contains(QStringLiteral("border-alpha"))) {
        bool ok = false;
        const double alpha = kv.value(QStringLiteral("border-alpha")).toDouble(&ok);
        if (ok)
            palette.tooltipBorder.setAlphaF(std::clamp(alpha, 0.0, 1.0));
    }
}

Theme::Theme(const QString &directory, QObject *parent, const QString &hyprctl)
    : QObject(parent),
      m_directory(directory.isEmpty() ? QDir::homePath() + QStringLiteral("/.local/state/omarchy/current") : directory),
      m_palette(defaultPalette())
{
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(80);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] { m_debounce.start(); });
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] { m_debounce.start(); });
    connect(&m_debounce, &QTimer::timeout, this, &Theme::reload);

    // Corners follow Hyprland's effective rounding, which themes and personal
    // overrides can both set, so ask hyprctl rather than reading its config.
    // Without Hyprland the corners stay sharp, like Omarchy's default.
    m_hyprctl = !hyprctl.isEmpty() ? hyprctl
              : directory.isEmpty() && !qEnvironmentVariableIsEmpty("HYPRLAND_INSTANCE_SIGNATURE")
                  ? QStandardPaths::findExecutable(QStringLiteral("hyprctl")) : QString();
    m_roundingTimeout.setSingleShot(true);
    m_roundingTimeout.setInterval(500);
    connect(&m_roundingTimeout, &QTimer::timeout, &m_roundingProcess, &QProcess::kill);
    connect(&m_roundingProcess, &QProcess::errorOccurred, this, [this] { m_roundingTimeout.stop(); });
    connect(&m_roundingProcess, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        m_roundingTimeout.stop();
        const auto value = QJsonDocument::fromJson(m_roundingProcess.readAllStandardOutput())
                               .object().value(QStringLiteral("int"));
        if (code != 0 || status != QProcess::NormalExit || !value.isDouble() || value.toInt(-1) < 0)
            return;
        if (value.toInt() != m_radius) {
            m_radius = value.toInt();
            emit changed();
        }
    });
    m_roundingPoll.setInterval(1000);
    connect(&m_roundingPoll, &QTimer::timeout, this, &Theme::refreshRounding);
    if (!m_hyprctl.isEmpty())
        m_roundingPoll.start();
    reload();
}

Theme::~Theme()
{
    if (m_roundingProcess.state() != QProcess::NotRunning) {
        m_roundingProcess.kill();
        m_roundingProcess.waitForFinished(1000);
    }
}

void Theme::refreshRounding()
{
    if (m_hyprctl.isEmpty() || m_roundingProcess.state() != QProcess::NotRunning)
        return;
    m_roundingProcess.start(m_hyprctl, {QStringLiteral("-j"), QStringLiteral("getoption"),
                                        QStringLiteral("decoration:rounding")});
    m_roundingTimeout.start();
}

void Theme::reload()
{
    refreshRounding();
    const auto paths = m_watcher.files() + m_watcher.directories();
    if (!paths.isEmpty())
        m_watcher.removePaths(paths);

    // A theme switch replaces symlinks and files, so watch the parents too and
    // re-arm after every change. Watching the nearest existing ancestor means
    // installing Omarchy later works without restarting the app.
    QString ancestor = m_directory;
    while (!QFileInfo::exists(ancestor) && ancestor != QLatin1String("/"))
        ancestor = QFileInfo(ancestor).absolutePath();
    QStringList candidates{ancestor,
                           QFileInfo(ancestor).absolutePath(),
                           m_directory,
                           m_directory + QStringLiteral("/theme"),
                           m_directory + QStringLiteral("/theme/colors.toml"),
                           m_directory + QStringLiteral("/theme/shell.toml")};
    candidates.removeDuplicates();
    for (const auto &path : candidates) {
        if (QFileInfo::exists(path))
            m_watcher.addPath(path);
    }

    ThemePalette next = parseColorsToml(m_directory + QStringLiteral("/theme/colors.toml"));
    applyShellTomlTooltip(m_directory + QStringLiteral("/theme/shell.toml"), next);
    const QString fgName = contrastingName(next.accent);
    if (next != m_palette || fgName != m_accentForegroundName) {
        m_palette = next;
        m_accentForegroundName = fgName;
        emit changed();
    }
}
