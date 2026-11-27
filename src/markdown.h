#pragma once

#include "highlighter.h"
#include "theme.h"

#include <QColor>
#include <QHash>
#include <QString>
#include <QTextDocument>
#include <QTextFormat>
#include <QVector>

#include <memory>

class QTextFrame;

// Custom block properties stored on QTextBlockFormat for non-frame painting.
enum MarkdownBlockProperty {
    BlockRoleProperty = QTextFormat::UserProperty + 10,
};

enum class MarkdownBlockRole {
    Normal = 0,
    HorizontalRule = 1,
    HeadingDivider = 2,
};

struct DecoratedFrame {
    enum class Kind {
        CodeBlock,
        Blockquote,
        Admonition,
    };

    QTextFrame *frame = nullptr;
    Kind kind = Kind::CodeBlock;
    QColor barColor;
    QString language;
    QString rawCode;
    QString rawMarkdown;
};

struct RenderedDocument {
    std::unique_ptr<QTextDocument> document;
    QVector<DecoratedFrame> frames;
    QHash<QString, int> headingAnchors;
    QHash<QString, int> footnoteAnchors;
    QStringList securityWarnings;
};

struct MarkdownRenderOptions {
    QString baseDirectory;
    double zoomFactor = 1.0;
    int maxImageWidth = 720;
    bool hardSoftBreaks = true;
    QString sansFontFamily;
    QString monoFontFamily;
};

class MarkdownRenderer {
public:
    explicit MarkdownRenderer(const CodeHighlighter *highlighter = nullptr);

    RenderedDocument render(const QString &markdown, const ThemePalette &palette,
                            const MarkdownRenderOptions &options = {}) const;

    static bool isAllowedLinkScheme(const QString &rawHref);
    static bool isRemoteUrl(const QString &rawTarget);
    static QString decodeEntity(const QString &entity);
    static QString slugifyHeading(const QString &text);
    static QString resolvedSansFontFamily();
    static QString resolvedMonoFontFamily();

private:
    const CodeHighlighter *m_highlighter = nullptr;
    mutable CodeHighlighter m_ownedHighlighter;
};
