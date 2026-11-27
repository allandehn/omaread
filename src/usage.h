#pragma once

inline const char *omareadUsageText()
{
    return
        "omaread 0.1.0 - Fast, minimal, theme-aware Omarchy Markdown viewer\n\n"
        "Usage: omaread [options] [file|dir]\n\n"
        "Arguments:\n"
        "  [file|dir]              Markdown file or directory to open, or '-' for stdin\n\n"
        "Options:\n"
        "  -c, --clipboard         Open Markdown path or content from clipboard\n"
        "  --no-open               Do not open the file picker when given a directory\n"
        "  --commonmark            Use CommonMark soft line breaks instead of hard breaks\n"
        "  --soft-wraps            Alias for --commonmark\n"
        "  -h, --help              Show this help and exit\n"
        "  -v, --version           Show version information and exit\n\n"
        "Notes:\n"
        "  Harmless qt.qpa.services portal warnings are muted by default;\n"
        "  set QT_LOGGING_RULES to override Qt logging.\n";
}
