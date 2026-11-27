#pragma once

#include "theme.h"

#include <QColor>
#include <QString>
#include <QVector>

namespace KSyntaxHighlighting {
class Repository;
}

struct HighlightSpan {
    int start = 0;
    int length = 0;
    QColor color;
    bool bold = false;
    bool italic = false;
    bool underline = false;
    bool strikeThrough = false;
};

using HighlightedLine = QVector<HighlightSpan>;

// Syntax highlighting engine backed by KDE Frameworks' KSyntaxHighlighting
// (350+ languages), dynamically mapped onto the active Omarchy ThemePalette.
class CodeHighlighter {
public:
    CodeHighlighter();
    ~CodeHighlighter();

    QVector<HighlightedLine> highlight(const QString &code, const QString &languageHint,
                                       const ThemePalette &palette) const;

    QString resolveLanguageName(const QString &languageHint) const;
    int definitionCount() const;

private:
    KSyntaxHighlighting::Repository &repository() const;
    mutable KSyntaxHighlighting::Repository *m_repository = nullptr;
};
