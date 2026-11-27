#pragma once

#include <QColor>
#include <QFileSystemWatcher>
#include <QObject>
#include <QProcess>
#include <QTimer>

// Full semantic palette parsed from Omarchy's active colors.toml, with derived
// surfaces that work cleanly across both dark and light themes.
struct ThemePalette {
    bool isDark = true;

    QColor background;
    QColor darkBackground;
    QColor darkerBackground;
    QColor lighterBackground;

    QColor foreground;
    QColor darkForeground;
    QColor lightForeground;
    QColor brightForeground;

    QColor accent;
    QColor accentForeground;
    QColor selection;
    QColor muted;

    QColor red;
    QColor yellow;
    QColor orange;
    QColor green;
    QColor cyan;
    QColor blue;
    QColor magenta;
    QColor brown;

    QColor brightRed;
    QColor brightYellow;
    QColor brightGreen;
    QColor brightCyan;
    QColor brightBlue;
    QColor brightMagenta;

    // Derived surfaces for Markdown rendering and transient UI pills.
    QColor codeBackground;
    QColor inlineCodeBackground;
    QColor blockquoteBackground;
    QColor tableHeaderBackground;
    QColor tableAltRowBackground;
    QColor border;
    QColor overlayBackground;
    QColor overlayBorder;
    QColor tooltipBackground;
    QColor tooltipForeground;
    QColor tooltipBorder;
    QColor highlightBackground;
    QColor searchMatchBackground;

    bool operator==(const ThemePalette &other) const;
    bool operator!=(const ThemePalette &other) const { return !(*this == other); }
};

class Theme : public QObject {
    Q_OBJECT

public:
    explicit Theme(const QString &currentDirectory = {}, QObject *parent = nullptr,
                   const QString &hyprctl = {});
    ~Theme() override;

    const ThemePalette &palette() const { return m_palette; }
    bool isDark() const { return m_palette.isDark; }
    QString accent() const { return m_palette.accent.name(); }
    QString accentForeground() const { return m_accentForegroundName; }
    int radius() const { return m_radius; }

    static ThemePalette parseColorsToml(const QString &path);
    static void applyShellTomlTooltip(const QString &shellTomlPath, ThemePalette &palette);
    static ThemePalette defaultPalette();
    static QString readAccent(const QString &path);
    static double relativeLuminance(const QColor &color);
    static QColor blend(const QColor &a, const QColor &b, double t);

signals:
    void changed();

private:
    void reload();
    void refreshRounding();

    QString m_directory;
    ThemePalette m_palette;
    QString m_accentForegroundName = QStringLiteral("black");
    QFileSystemWatcher m_watcher;
    QTimer m_debounce;
    QString m_hyprctl;
    int m_radius = 0;
    QProcess m_roundingProcess;
    QTimer m_roundingPoll;
    QTimer m_roundingTimeout;
};
