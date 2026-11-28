#pragma once

inline const char *omareadUsageText()
{
    return
        "omaread 0.1.0 - Fast, minimal, theme-aware Omarchy Markdown viewer\n\n"
        "Usage: omaread [options] [file|dir ...]\n\n"
        "Arguments:\n"
        "  [file|dir ...]          Markdown file(s) or directory to open, or '-' for stdin (up to 5 windows by default)\n\n"
        "Options:\n"
        "  -c, --clipboard         Open Markdown path or content from clipboard\n"
        "  --no-open               Do not open the file picker when given a directory\n"
        "  --commonmark            Use CommonMark soft line breaks instead of hard breaks\n"
        "  --soft-wraps            Alias for --commonmark\n"
        "  --max-windows <n>       Maximum number of windows to open at once (default: 5)\n"
        "  --all                   Open all passed targets without the 5-window cap\n"
        "  -h, --help              Show this help and exit\n"
        "  -v, --version           Show version information and exit\n\n"
        "Notes:\n"
        "  Harmless qt.qpa.services portal warnings are muted by default;\n"
        "  set QT_LOGGING_RULES to override Qt logging.\n";
}
