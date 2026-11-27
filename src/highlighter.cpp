#include "highlighter.h"

#include <KSyntaxHighlighting/AbstractHighlighter>
#include <KSyntaxHighlighting/Definition>
#include <KSyntaxHighlighting/Format>
#include <KSyntaxHighlighting/Repository>
#include <KSyntaxHighlighting/State>
#include <KSyntaxHighlighting/Theme>

#include <QHash>

namespace {

KSyntaxHighlighting::Definition resolveDefinition(const KSyntaxHighlighting::Repository &repo,
                                                  const QString &rawHint)
{
    const QString hint = rawHint.trimmed();
    if (hint.isEmpty())
        return {};

    // Common Markdown fence short-hands mapped to canonical Kate names.
    static const QHash<QString, QString> aliases = {
        {QStringLiteral("sh"), QStringLiteral("Bash")},
        {QStringLiteral("shell"), QStringLiteral("Bash")},
        {QStringLiteral("shellsession"), QStringLiteral("Bash")},
        {QStringLiteral("console"), QStringLiteral("Bash")},
        {QStringLiteral("zsh"), QStringLiteral("Zsh")},
        {QStringLiteral("fish"), QStringLiteral("Fish")},
        {QStringLiteral("py"), QStringLiteral("Python")},
        {QStringLiteral("python3"), QStringLiteral("Python")},
        {QStringLiteral("rs"), QStringLiteral("Rust")},
        {QStringLiteral("js"), QStringLiteral("JavaScript")},
        {QStringLiteral("mjs"), QStringLiteral("JavaScript")},
        {QStringLiteral("cjs"), QStringLiteral("JavaScript")},
        {QStringLiteral("ts"), QStringLiteral("TypeScript")},
        {QStringLiteral("tsx"), QStringLiteral("TypeScript React (TSX)")},
        {QStringLiteral("jsx"), QStringLiteral("JavaScript React (JSX)")},
        {QStringLiteral("yml"), QStringLiteral("YAML")},
        {QStringLiteral("rb"), QStringLiteral("Ruby")},
        {QStringLiteral("cpp"), QStringLiteral("C++")},
        {QStringLiteral("c++"), QStringLiteral("C++")},
        {QStringLiteral("cc"), QStringLiteral("C++")},
        {QStringLiteral("cxx"), QStringLiteral("C++")},
        {QStringLiteral("hpp"), QStringLiteral("C++")},
        {QStringLiteral("h"), QStringLiteral("C")},
        {QStringLiteral("cs"), QStringLiteral("C#")},
        {QStringLiteral("csharp"), QStringLiteral("C#")},
        {QStringLiteral("go"), QStringLiteral("Go")},
        {QStringLiteral("golang"), QStringLiteral("Go")},
        {QStringLiteral("md"), QStringLiteral("Markdown")},
        {QStringLiteral("markdown"), QStringLiteral("Markdown")},
        {QStringLiteral("docker"), QStringLiteral("Dockerfile")},
        {QStringLiteral("dockerfile"), QStringLiteral("Dockerfile")},
        {QStringLiteral("toml"), QStringLiteral("TOML")},
        {QStringLiteral("jsonc"), QStringLiteral("JSON")},
        {QStringLiteral("json5"), QStringLiteral("JSON")},
        {QStringLiteral("kt"), QStringLiteral("Kotlin")},
        {QStringLiteral("kts"), QStringLiteral("Kotlin")},
        {QStringLiteral("ex"), QStringLiteral("Elixir")},
        {QStringLiteral("exs"), QStringLiteral("Elixir")},
        {QStringLiteral("hs"), QStringLiteral("Haskell")},
        {QStringLiteral("tex"), QStringLiteral("LaTeX")},
        {QStringLiteral("latex"), QStringLiteral("LaTeX")},
        {QStringLiteral("ps1"), QStringLiteral("PowerShell")},
        {QStringLiteral("pwsh"), QStringLiteral("PowerShell")},
        {QStringLiteral("pw"), QStringLiteral("PowerShell")},
        {QStringLiteral("objc"), QStringLiteral("Objective-C")},
        {QStringLiteral("tf"), QStringLiteral("Terraform")},
        {QStringLiteral("hcl"), QStringLiteral("HCL")},
        {QStringLiteral("ql"), QStringLiteral("GraphQL")},
        {QStringLiteral("graphql"), QStringLiteral("GraphQL")},
        {QStringLiteral("diff"), QStringLiteral("Diff")},
        {QStringLiteral("patch"), QStringLiteral("Diff")},
        {QStringLiteral("ini"), QStringLiteral("INI Files")},
        {QStringLiteral("conf"), QStringLiteral("INI Files")},
        {QStringLiteral("vim"), QStringLiteral("VimL")},
        {QStringLiteral("vimscript"), QStringLiteral("VimL")},
        {QStringLiteral("el"), QStringLiteral("Emacs Lisp")},
        {QStringLiteral("elisp"), QStringLiteral("Emacs Lisp")},
        {QStringLiteral("pl"), QStringLiteral("Perl")},
        {QStringLiteral("proto"), QStringLiteral("Protobuf")},
        {QStringLiteral("asm"), QStringLiteral("Intel x86 (NASM)")},
        {QStringLiteral("nasm"), QStringLiteral("Intel x86 (NASM)")},
        {QStringLiteral("qmake"), QStringLiteral("QMake")},
        {QStringLiteral("pro"), QStringLiteral("QMake")},
    };

    const QString lower = hint.toLower();
    if (const auto it = aliases.constFind(lower); it != aliases.constEnd()) {
        const auto def = repo.definitionForName(it.value());
        if (def.isValid())
            return def;
    }

    if (const auto def = repo.definitionForName(hint); def.isValid())
        return def;

    if (const auto def = repo.definitionForFileName(QStringLiteral("file.") + lower); def.isValid())
        return def;

    return repo.definitionForFileName(hint);
}

QColor mapStyleColor(KSyntaxHighlighting::Theme::TextStyle style, const ThemePalette &p)
{
    using TS = KSyntaxHighlighting::Theme::TextStyle;
    switch (style) {
    case TS::Keyword:
    case TS::ControlFlow:
        return p.magenta;
    case TS::Function:
    case TS::BuiltIn:
        return p.blue;
    case TS::DataType:
    case TS::Extension:
        return p.yellow;
    case TS::String:
    case TS::Char:
    case TS::SpecialString:
    case TS::VerbatimString:
        return p.green;
    case TS::Comment:
    case TS::Documentation:
    case TS::Annotation:
    case TS::CommentVar:
        return p.darkForeground;
    case TS::DecVal:
    case TS::BaseN:
    case TS::Float:
    case TS::Constant:
        return p.orange;
    case TS::Operator:
    case TS::SpecialChar:
    case TS::Preprocessor:
    case TS::Import:
        return p.cyan;
    case TS::Variable:
    case TS::Attribute:
        return p.lightForeground;
    case TS::Error:
    case TS::Alert:
        return p.red;
    case TS::Warning:
        return p.brightYellow;
    case TS::RegionMarker:
    case TS::Information:
        return p.accent;
    case TS::Others:
        return p.brightBlue;
    case TS::Normal:
    default:
        return p.foreground;
    }
}

class LineCollector : public KSyntaxHighlighting::AbstractHighlighter {
public:
    LineCollector(const ThemePalette &palette) : m_palette(palette) {}

    HighlightedLine collectLine(QStringView line, KSyntaxHighlighting::State &state)
    {
        m_spans.clear();
        state = highlightLine(line, state);
        return m_spans;
    }

protected:
    void applyFormat(int offset, int length, const KSyntaxHighlighting::Format &format) override
    {
        if (length <= 0)
            return;
        const auto style = format.textStyle();
        if (style == KSyntaxHighlighting::Theme::Normal && !format.isBold(theme())
            && !format.isItalic(theme()) && !format.isUnderline(theme())
            && !format.isStrikeThrough(theme())) {
            return;
        }
        HighlightSpan span;
        span.start = offset;
        span.length = length;
        span.color = mapStyleColor(style, m_palette);
        span.bold = format.isBold(theme())
                 || style == KSyntaxHighlighting::Theme::Error
                 || style == KSyntaxHighlighting::Theme::Alert;
        span.italic = format.isItalic(theme())
                   || style == KSyntaxHighlighting::Theme::Comment
                   || style == KSyntaxHighlighting::Theme::Documentation;
        span.underline = format.isUnderline(theme());
        span.strikeThrough = format.isStrikeThrough(theme());
        m_spans.append(span);
    }

private:
    const ThemePalette &m_palette;
    HighlightedLine m_spans;
};

} // namespace

CodeHighlighter::CodeHighlighter() = default;

CodeHighlighter::~CodeHighlighter()
{
    delete m_repository;
}

KSyntaxHighlighting::Repository &CodeHighlighter::repository() const
{
    if (!m_repository)
        m_repository = new KSyntaxHighlighting::Repository();
    return *m_repository;
}

int CodeHighlighter::definitionCount() const
{
    return repository().definitions().size();
}

QString CodeHighlighter::resolveLanguageName(const QString &languageHint) const
{
    const QString trimmed = languageHint.trimmed();
    const QString lower = trimmed.toLower();
    if (lower.isEmpty() || lower == QLatin1String("text") || lower == QLatin1String("txt")
        || lower == QLatin1String("plaintext") || lower == QLatin1String("plain")) {
        return {};
    }
    const auto def = resolveDefinition(repository(), trimmed);
    return def.isValid() ? def.name() : QString();
}

QVector<HighlightedLine> CodeHighlighter::highlight(const QString &code, const QString &languageHint,
                                                    const ThemePalette &palette) const
{
    const QStringList lines = code.split(QLatin1Char('\n'));
    QVector<HighlightedLine> result(lines.size());

    const auto def = resolveDefinition(repository(), languageHint);
    if (!def.isValid())
        return result;

    LineCollector collector(palette);
    collector.setDefinition(def);
    collector.setTheme(repository().defaultTheme(
        palette.isDark ? KSyntaxHighlighting::Repository::DarkTheme
                       : KSyntaxHighlighting::Repository::LightTheme));

    KSyntaxHighlighting::State state;
    for (int i = 0; i < lines.size(); ++i)
        result[i] = collector.collectLine(lines.at(i), state);

    return result;
}
