#include "markdown.h"

#include <md4c.h>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QFontDatabase>
#include <QImage>
#include <QImageReader>
#include <QPainter>
#include <QRegularExpression>
#include <QSet>
#include <QSvgRenderer>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextFrame>
#include <QTextFrameFormat>
#include <QTextImageFormat>
#include <QTextList>
#include <QTextListFormat>
#include <QTextTable>
#include <QTextTableCell>
#include <QTextTableFormat>
#include <QUrl>

#include <algorithm>
#include <cmath>

namespace {

constexpr qint64 kMaxImageBytes = 25LL * 1024LL * 1024LL;
constexpr qint64 kMaxSvgBytes = 2LL * 1024LL * 1024LL;
constexpr int kMaxImageDimension = 8192;
constexpr qint64 kMaxImagePixels = 64LL * 1024LL * 1024LL;

QString attrToString(const MD_ATTRIBUTE &attr)
{
    if (!attr.text || attr.size == 0)
        return {};
    if (!attr.substr_types || !attr.substr_offsets)
        return QString::fromUtf8(attr.text, static_cast<int>(attr.size));

    QString out;
    for (MD_SIZE i = 0; attr.substr_offsets[i] < attr.size; ++i) {
        const MD_OFFSET start = attr.substr_offsets[i];
        const MD_OFFSET end = attr.substr_offsets[i + 1];
        const QString chunk = QString::fromUtf8(attr.text + start, static_cast<int>(end - start));
        switch (attr.substr_types[i]) {
        case MD_TEXT_ENTITY:
            out += MarkdownRenderer::decodeEntity(chunk);
            break;
        case MD_TEXT_NULLCHAR:
            out += QChar(0xFFFD);
            break;
        default:
            out += chunk;
            break;
        }
    }
    return out;
}

QFont chooseSansFont(const MarkdownRenderOptions &opts, double pointSize)
{
    QFont font;
    font.setFamily(!opts.sansFontFamily.isEmpty()
                       ? opts.sansFontFamily
                       : MarkdownRenderer::resolvedSansFontFamily());
    font.setStyleHint(QFont::SansSerif);
    font.setPointSizeF(pointSize);
    return font;
}

QFont chooseMonoFont(const MarkdownRenderOptions &opts, double pointSize)
{
    QFont font;
    if (!opts.monoFontFamily.isEmpty())
        font.setFamily(opts.monoFontFamily);
    else
        font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    font.setStyleHint(QFont::Monospace);
    font.setPointSizeF(pointSize);
    return font;
}

QString buildRawCodeBlockMarkdown(const QString &rawCode, const QString &infoString, char fenceChar)
{
    QChar fenceCh = (fenceChar == '~') ? QLatin1Char('~') : QLatin1Char('`');
    if (fenceCh == QLatin1Char('`') && infoString.contains(QLatin1Char('`')))
        fenceCh = QLatin1Char('~');

    int maxRun = 0;
    int run = 0;
    for (const QChar ch : rawCode) {
        if (ch == fenceCh) {
            ++run;
            if (run > maxRun)
                maxRun = run;
        } else {
            run = 0;
        }
    }
    const QString fence(std::max(3, maxRun + 1), fenceCh);

    QString out = fence;
    out += infoString;
    out += QLatin1Char('\n');
    if (!rawCode.isEmpty()) {
        out += rawCode;
        out += QLatin1Char('\n');
    }
    out += fence;
    return out;
}

struct ContainerState {
    bool atEmptyBlock = true;
    QTextFrame *frame = nullptr;
    QTextTable *table = nullptr;
    int tableRow = -1;
    int tableCol = -1;
    int tableHeadRows = 0;
    bool inHeaderCell = false;
};

struct ListState {
    bool isOrdered = false;
    int startIndex = 1;
    bool isTight = true;
    QTextList *qtList = nullptr;
    int nextItemNumber = 1;
};

struct ListItemState {
    bool isTask = false;
    char taskMark = ' ';
    bool blockStarted = false;
};

struct HeadingCapture {
    bool active = false;
    int level = 1;
    int startPos = 0;
    QString text;
};

struct ImageCapture {
    bool active = false;
    QString src;
    QString altText;
};

struct SpanStyleFrame {
    MD_SPANTYPE type;
    QTextCharFormat previousFormat;
};

struct ParseContext {
    QTextDocument *doc = nullptr;
    QTextCursor cursor;
    const ThemePalette &palette;
    const MarkdownRenderOptions &options;
    const CodeHighlighter &highlighter;

    double basePt = 12.5;
    double monoPt = 11.0;

    QVector<ContainerState> containers;
    QVector<ListState> lists;
    QVector<ListItemState> listItems;
    QVector<SpanStyleFrame> spanStack;

    bool inCodeBlock = false;
    int blockquoteDepth = 0;
    QString codeLangHint;
    QString codeInfoString;
    char codeFenceChar = '`';
    QString codeBuffer;

    HeadingCapture heading;
    ImageCapture image;

    QVector<DecoratedFrame> frames;
    QHash<QString, int> headingAnchors;
    QHash<QString, int> footnoteAnchors;
    QHash<QString, int> slugCounts;
    QStringList securityWarnings;
    int nextImageId = 1;

    ContainerState &topContainer() { return containers.last(); }

    QTextCharFormat currentBodyCharFormat() const
    {
        QTextCharFormat fmt;
        fmt.setFont(chooseSansFont(options, basePt));
        fmt.setForeground(palette.foreground);
        return fmt;
    }

    QTextBlockFormat defaultBlockFormat(double bottomMargin = 10.0) const
    {
        QTextBlockFormat bfmt;
        bfmt.setLineHeight(158.0, QTextBlockFormat::ProportionalHeight);
        bfmt.setBottomMargin(bottomMargin);
        if (blockquoteDepth > 0)
            bfmt.setLeftMargin(10.0);
        return bfmt;
    }

    void prepareContentBlock(const QTextBlockFormat &bfmt, const QTextCharFormat &cfmt)
    {
        // If we are inside an uninitialized list item (tight list or first
        // paragraph of a loose list), turn this block into the list item first.
        if (!listItems.isEmpty() && !listItems.last().blockStarted) {
            listItems.last().blockStarted = true;
            emitListItemBlock(bfmt, cfmt);
            return;
        }

        if (!listItems.isEmpty() && listItems.last().blockStarted) {
            // Continuation paragraph inside a list item: indent cleanly without
            // adding a second bullet or number.
            QTextBlockFormat contFmt = bfmt;
            contFmt.setLeftMargin(bfmt.leftMargin() + lists.size() * 24.0);
            insertOrReuseBlock(contFmt, cfmt);
            return;
        }

        insertOrReuseBlock(bfmt, cfmt);
    }

    void insertOrReuseBlock(const QTextBlockFormat &bfmt, const QTextCharFormat &cfmt)
    {
        auto &c = topContainer();
        if (c.atEmptyBlock) {
            cursor.setBlockFormat(bfmt);
            cursor.setBlockCharFormat(cfmt);
            cursor.setCharFormat(cfmt);
            c.atEmptyBlock = false;
        } else {
            cursor.insertBlock(bfmt, cfmt);
            cursor.setCharFormat(cfmt);
        }
    }

    void emitListItemBlock(const QTextBlockFormat &baseBfmt, const QTextCharFormat &cfmt)
    {
        auto &li = listItems.last();
        auto &list = lists.last();
        const int depth = lists.size();

        QTextBlockFormat bfmt = baseBfmt;
        bfmt.setBottomMargin(list.isTight ? 4.0 : 8.0);

        if (li.isTask) {
            // Task items render a styled Unicode checkbox rather than a double
            // bullet, with hanging indent so wrapped lines align after the box.
            bfmt.setLeftMargin(depth * 24.0);
            bfmt.setTextIndent(-18.0);
            insertOrReuseBlock(bfmt, cfmt);

            const bool checked = (li.taskMark == 'x' || li.taskMark == 'X');
            QTextCharFormat boxFmt = cfmt;
            boxFmt.setForeground(checked ? palette.accent : palette.darkForeground);
            boxFmt.setFontWeight(QFont::Bold);
            cursor.insertText(checked ? QStringLiteral("☑\uFE0E ") : QStringLiteral("☐\uFE0E "), boxFmt);
            cursor.setCharFormat(cfmt);
            return;
        }

        insertOrReuseBlock(bfmt, cfmt);
        if (!list.qtList) {
            QTextListFormat lfmt;
            lfmt.setIndent(depth);
            if (list.isOrdered) {
                lfmt.setStyle(QTextListFormat::ListDecimal);
                lfmt.setStart(list.startIndex);
            } else {
                static const QTextListFormat::Style bulletStyles[] = {
                    QTextListFormat::ListDisc,
                    QTextListFormat::ListCircle,
                    QTextListFormat::ListSquare,
                };
                lfmt.setStyle(bulletStyles[(depth - 1) % 3]);
            }
            list.qtList = cursor.createList(lfmt);
        } else {
            list.qtList->add(cursor.block());
        }
        // Add extra separation between bullet/number marker and item text.
        QTextBlockFormat spaced = cursor.blockFormat();
        spaced.setLeftMargin(spaced.leftMargin() + 7.0);
        cursor.setBlockFormat(spaced);
    }

    void ensureActiveBlockForInline()
    {
        if (!listItems.isEmpty() && !listItems.last().blockStarted) {
            prepareContentBlock(defaultBlockFormat(4.0), currentBodyCharFormat());
        } else if (topContainer().atEmptyBlock) {
            insertOrReuseBlock(defaultBlockFormat(10.0), currentBodyCharFormat());
        }
    }

    // Collapses an unused empty block sitting right before a QTextFrame or
    // QTextTable so consecutive frames never show phantom blank lines.
    void removeUnusedEmptyBlockIfNotOnly()
    {
        auto &c = topContainer();
        if (!c.atEmptyBlock)
            return;
        QTextBlock blk = cursor.block();
        if (blk.text().isEmpty() && blk.previous().isValid()) {
            QTextBlockFormat tiny;
            tiny.setLineHeight(0.0, QTextBlockFormat::FixedHeight);
            tiny.setTopMargin(0);
            tiny.setBottomMargin(0);
            cursor.setBlockFormat(tiny);
            QTextCharFormat tinyChar;
            tinyChar.setFontPointSize(0.5);
            cursor.setBlockCharFormat(tinyChar);
        }
    }

    void appendSafeImage(const QString &rawSrc, const QString &altText)
    {
        ensureActiveBlockForInline();

        auto insertPlaceholder = [&](const QString &label) {
            QTextCharFormat fmt = currentBodyCharFormat();
            fmt.setForeground(palette.darkForeground);
            fmt.setFontItalic(true);
            cursor.insertText(label, fmt);
        };

        if (MarkdownRenderer::isRemoteUrl(rawSrc)) {
            securityWarnings.append(QObject::tr("External image blocked: %1").arg(rawSrc));
            insertPlaceholder(altText.isEmpty() ? QStringLiteral("[external image]")
                                                : QStringLiteral("[") + altText + QStringLiteral("]"));
            return;
        }

        if (options.baseDirectory.isEmpty()) {
            insertPlaceholder(altText.isEmpty() ? QStringLiteral("[image]")
                                                : QStringLiteral("[") + altText + QStringLiteral("]"));
            return;
        }

        const QString cleanRel = QUrl::fromPercentEncoding(rawSrc.toUtf8());
        const QFileInfo baseInfo(options.baseDirectory);
        const QString candidate = QFileInfo(cleanRel).isRelative()
                                      ? QDir(baseInfo.absoluteFilePath()).filePath(cleanRel)
                                      : cleanRel;
        const QFileInfo info(candidate);
        if (!info.exists() || !info.isFile()) {
            insertPlaceholder(altText.isEmpty() ? QStringLiteral("[missing image]")
                                                : QStringLiteral("[") + altText + QStringLiteral("]"));
            return;
        }

        // Prevent symlink/path traversal outside the document's directory tree
        // when the path is relative.
        const QString canonicalBase = QDir(baseInfo.absoluteFilePath()).canonicalPath();
        const QString canonicalFile = info.canonicalFilePath();
        if (canonicalBase.isEmpty() || canonicalFile.isEmpty()
            || (!canonicalFile.startsWith(canonicalBase + QLatin1Char('/')) && canonicalFile != canonicalBase)) {
            securityWarnings.append(QObject::tr("Image could not be loaded: %1").arg(rawSrc));
            insertPlaceholder(altText.isEmpty() ? QStringLiteral("[image]")
                                                : QStringLiteral("[") + altText + QStringLiteral("]"));
            return;
        }

        const QString ext = info.suffix().toLower();
        static const QSet<QString> allowedExts = {
            QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("jpeg"),
            QStringLiteral("webp"), QStringLiteral("gif"), QStringLiteral("bmp"),
            QStringLiteral("svg")
        };
        if (!allowedExts.contains(ext) || info.size() <= 0 || info.size() > kMaxImageBytes) {
            securityWarnings.append(QObject::tr("Image could not be loaded: %1").arg(rawSrc));
            insertPlaceholder(altText.isEmpty() ? QStringLiteral("[image]")
                                                : QStringLiteral("[") + altText + QStringLiteral("]"));
            return;
        }

        QImage image;
        const int targetMaxW = std::max(120, options.maxImageWidth);

        if (ext == QLatin1String("svg")) {
            if (info.size() > kMaxSvgBytes) {
                securityWarnings.append(QObject::tr("Image could not be loaded: %1").arg(rawSrc));
                insertPlaceholder(QStringLiteral("[svg too large]"));
                return;
            }
            QSvgRenderer renderer(canonicalFile);
            if (!renderer.isValid()) {
                insertPlaceholder(altText.isEmpty() ? QStringLiteral("[invalid svg]")
                                                    : QStringLiteral("[") + altText + QStringLiteral("]"));
                return;
            }
            QSize sz = renderer.defaultSize();
            if (sz.isEmpty())
                sz = QSize(320, 200);
            if (sz.width() > targetMaxW)
                sz = sz.scaled(targetMaxW, kMaxImageDimension, Qt::KeepAspectRatio);
            sz.setWidth(std::clamp(sz.width(), 1, targetMaxW));
            sz.setHeight(std::clamp(sz.height(), 1, kMaxImageDimension));

            image = QImage(sz, QImage::Format_ARGB32_Premultiplied);
            image.fill(Qt::transparent);
            QPainter painter(&image);
            renderer.render(&painter);
        } else {
            QImageReader reader(canonicalFile);
            reader.setAutoTransform(true);
            const QSize rawSize = reader.size();
            if (rawSize.isValid()) {
                const qint64 pixels = static_cast<qint64>(rawSize.width()) * rawSize.height();
                if (rawSize.width() > kMaxImageDimension || rawSize.height() > kMaxImageDimension
                    || pixels > kMaxImagePixels) {
                    securityWarnings.append(QObject::tr("Image could not be loaded: %1").arg(rawSrc));
                    insertPlaceholder(QStringLiteral("[image too large]"));
                    return;
                }
                if (rawSize.width() > targetMaxW) {
                    QSize scaled = rawSize.scaled(targetMaxW, kMaxImageDimension, Qt::KeepAspectRatio);
                    reader.setScaledSize(scaled);
                }
            }
            image = reader.read();
            if (image.isNull()) {
                insertPlaceholder(altText.isEmpty() ? QStringLiteral("[image]")
                                                    : QStringLiteral("[") + altText + QStringLiteral("]"));
                return;
            }
            if (image.width() > targetMaxW)
                image = image.scaledToWidth(targetMaxW, Qt::SmoothTransformation);
        }

        const QUrl resourceUrl(QStringLiteral("omaread-img://%1").arg(nextImageId++));
        doc->addResource(QTextDocument::ImageResource, resourceUrl, image);

        QTextImageFormat imgFmt;
        imgFmt.setName(resourceUrl.toString());
        imgFmt.setWidth(image.width());
        imgFmt.setHeight(image.height());
        if (!altText.isEmpty())
            imgFmt.setToolTip(altText);
        cursor.insertImage(imgFmt);
    }
};

int onEnterBlock(MD_BLOCKTYPE type, void *detail, void *userdata)
{
    auto *ctx = static_cast<ParseContext *>(userdata);
    switch (type) {
    case MD_BLOCK_DOC:
        break;

    case MD_BLOCK_P: {
        QTextBlockFormat bfmt = ctx->defaultBlockFormat(10.0);
        ctx->prepareContentBlock(bfmt, ctx->currentBodyCharFormat());
        break;
    }

    case MD_BLOCK_H: {
        const auto *hd = static_cast<const MD_BLOCK_H_DETAIL *>(detail);
        const unsigned level = std::clamp(hd->level, 1u, 6u);
        static constexpr double kScale[] = {1.92, 1.50, 1.25, 1.12, 1.0, 0.94};
        const double pt = ctx->basePt * kScale[level - 1];

        QTextBlockFormat bfmt;
        bfmt.setTopMargin(level <= 2 ? 18.0 : 14.0);
        bfmt.setBottomMargin(level <= 2 ? 12.0 : 6.0);
        bfmt.setLineHeight(130.0, QTextBlockFormat::ProportionalHeight);
        bfmt.setHeadingLevel(static_cast<int>(level));

        QColor headingColor = ctx->palette.brightForeground;
        if (level == 6) {
            headingColor = ctx->palette.darkForeground;
        } else if (ctx->palette.isDark) {
            if (level == 1)
                headingColor = Theme::blend(ctx->palette.brightForeground, ctx->palette.orange, 0.72);
            else if (level == 2)
                headingColor = Theme::blend(ctx->palette.brightForeground, ctx->palette.green, 0.65);
            else if (level == 3)
                headingColor = Theme::blend(ctx->palette.brightForeground, ctx->palette.blue, 0.55);
        }

        QTextCharFormat cfmt = ctx->currentBodyCharFormat();
        cfmt.setFont(chooseSansFont(ctx->options, pt));
        cfmt.setFontWeight(QFont::Bold);
        cfmt.setForeground(headingColor);

        ctx->prepareContentBlock(bfmt, cfmt);
        ctx->heading = {true, static_cast<int>(level), ctx->cursor.position(), QString()};
        break;
    }

    case MD_BLOCK_CODE: {
        const auto *cd = static_cast<const MD_BLOCK_CODE_DETAIL *>(detail);
        const QString infoString = attrToString(cd->info).trimmed();
        QString lang = attrToString(cd->lang).trimmed();
        if (const int sp = lang.indexOf(QLatin1Char(' ')); sp > 0)
            lang.truncate(sp);
        if (const int comma = lang.indexOf(QLatin1Char(',')); comma > 0)
            lang.truncate(comma);

        ctx->inCodeBlock = true;
        ctx->codeLangHint = lang;
        ctx->codeInfoString = infoString;
        ctx->codeFenceChar = (cd->fence_char == '~') ? '~' : '`';
        ctx->codeBuffer.clear();
        break;
    }

    case MD_BLOCK_QUOTE:
    case MD_BLOCK_ADMONITION: {
        ctx->removeUnusedEmptyBlockIfNotOnly();

        QTextFrameFormat ffmt;
        ffmt.setTopMargin(16.0);
        ffmt.setBottomMargin(18.0);
        ffmt.setPadding(12.0);
        ffmt.setBorder(0);

        QTextFrame *frame = ctx->cursor.insertFrame(ffmt);
        DecoratedFrame df;
        df.frame = frame;
        df.kind = (type == MD_BLOCK_ADMONITION) ? DecoratedFrame::Kind::Admonition
                                                : DecoratedFrame::Kind::Blockquote;
        df.barColor = ctx->palette.accent;

        QString badgeText;
        if (type == MD_BLOCK_ADMONITION && detail) {
            const auto *ad = static_cast<const MD_BLOCK_ADMONITION_DETAIL *>(detail);
            const QString kindStr = attrToString(ad->type).trimmed().toUpper();
            badgeText = kindStr;
            if (kindStr == QLatin1String("NOTE"))
                df.barColor = ctx->palette.blue;
            else if (kindStr == QLatin1String("TIP"))
                df.barColor = ctx->palette.green;
            else if (kindStr == QLatin1String("IMPORTANT"))
                df.barColor = ctx->palette.magenta;
            else if (kindStr == QLatin1String("WARNING"))
                df.barColor = ctx->palette.yellow;
            else if (kindStr == QLatin1String("CAUTION"))
                df.barColor = ctx->palette.red;
        }
        ctx->frames.append(df);

        ContainerState child;
        child.frame = frame;
        child.atEmptyBlock = true;
        ctx->containers.append(child);
        ++ctx->blockquoteDepth;
        ctx->cursor = frame->firstCursorPosition();

        if (!badgeText.isEmpty()) {
            QTextBlockFormat bfmt = ctx->defaultBlockFormat(6.0);
            QTextCharFormat cfmt = ctx->currentBodyCharFormat();
            cfmt.setForeground(df.barColor);
            cfmt.setFontWeight(QFont::Bold);
            ctx->prepareContentBlock(bfmt, cfmt);
            ctx->cursor.insertText(badgeText, cfmt);
        }
        break;
    }

    case MD_BLOCK_UL: {
        const auto *ud = static_cast<const MD_BLOCK_UL_DETAIL *>(detail);
        ctx->lists.append(ListState{false, 1, ud->is_tight != 0, nullptr, 1});
        break;
    }

    case MD_BLOCK_OL: {
        const auto *od = static_cast<const MD_BLOCK_OL_DETAIL *>(detail);
        ctx->lists.append(ListState{true, static_cast<int>(od->start), od->is_tight != 0, nullptr,
                                    static_cast<int>(od->start)});
        break;
    }

    case MD_BLOCK_LI: {
        const auto *ld = static_cast<const MD_BLOCK_LI_DETAIL *>(detail);
        ctx->listItems.append(ListItemState{ld->is_task != 0, ld->task_mark, false});
        break;
    }

    case MD_BLOCK_HR: {
        QTextBlockFormat bfmt;
        bfmt.setTopMargin(12.0);
        bfmt.setBottomMargin(12.0);
        bfmt.setLineHeight(2.0, QTextBlockFormat::FixedHeight);
        bfmt.setProperty(BlockRoleProperty, static_cast<int>(MarkdownBlockRole::HorizontalRule));
        QTextCharFormat cfmt = ctx->currentBodyCharFormat();
        cfmt.setFontPointSize(1.0);
        ctx->insertOrReuseBlock(bfmt, cfmt);
        break;
    }

    case MD_BLOCK_TABLE: {
        const auto *td = static_cast<const MD_BLOCK_TABLE_DETAIL *>(detail);
        const int rows = static_cast<int>(td->head_row_count + td->body_row_count);
        const int cols = static_cast<int>(td->col_count);
        if (rows <= 0 || cols <= 0)
            break;

        ctx->removeUnusedEmptyBlockIfNotOnly();

        QTextTableFormat tfmt;
        tfmt.setWidth(QTextLength(QTextLength::PercentageLength, 100.0));
        tfmt.setCellPadding(8.0);
        tfmt.setCellSpacing(0.0);
        tfmt.setBorder(1.0);
        tfmt.setBorderStyle(QTextFrameFormat::BorderStyle_Solid);
        tfmt.setBorderCollapse(true);
        tfmt.setBorderBrush(ctx->palette.border);
        tfmt.setTopMargin(8.0);
        tfmt.setBottomMargin(14.0);

        QTextTable *table = ctx->cursor.insertTable(rows, cols, tfmt);
        ContainerState child;
        child.table = table;
        child.tableRow = -1;
        child.tableCol = -1;
        child.tableHeadRows = static_cast<int>(td->head_row_count);
        child.atEmptyBlock = true;
        ctx->containers.append(child);
        break;
    }

    case MD_BLOCK_THEAD:
    case MD_BLOCK_TBODY:
        break;

    case MD_BLOCK_TR: {
        auto &c = ctx->topContainer();
        if (c.table) {
            ++c.tableRow;
            c.tableCol = -1;
        }
        break;
    }

    case MD_BLOCK_TH:
    case MD_BLOCK_TD: {
        auto &c = ctx->topContainer();
        if (!c.table)
            break;
        ++c.tableCol;
        if (c.tableRow < c.table->rows() && c.tableCol < c.table->columns()) {
            QTextTableCell cell = c.table->cellAt(c.tableRow, c.tableCol);
            c.inHeaderCell = (type == MD_BLOCK_TH);

            QTextTableCellFormat cellFmt;
            if (c.inHeaderCell) {
                cellFmt.setBackground(ctx->palette.tableHeaderBackground);
            } else if ((c.tableRow - c.tableHeadRows) % 2 == 1) {
                cellFmt.setBackground(ctx->palette.tableAltRowBackground);
            }
            cell.setFormat(cellFmt);

            ctx->cursor = cell.firstCursorPosition();
            c.atEmptyBlock = true;

            QTextBlockFormat bfmt = ctx->defaultBlockFormat(0.0);
            if (detail) {
                const auto *tdd = static_cast<const MD_BLOCK_TD_DETAIL *>(detail);
                if (tdd->align == MD_ALIGN_CENTER)
                    bfmt.setAlignment(Qt::AlignHCenter);
                else if (tdd->align == MD_ALIGN_RIGHT)
                    bfmt.setAlignment(Qt::AlignRight);
                else
                    bfmt.setAlignment(Qt::AlignLeft);
            }
            QTextCharFormat cfmt = ctx->currentBodyCharFormat();
            if (c.inHeaderCell) {
                cfmt.setFontWeight(QFont::Bold);
                cfmt.setForeground(ctx->palette.brightForeground);
            }
            ctx->insertOrReuseBlock(bfmt, cfmt);
        }
        break;
    }

    case MD_BLOCK_FOOTNOTE_DEF_SECTION: {
        QTextBlockFormat hrFmt;
        hrFmt.setTopMargin(18.0);
        hrFmt.setBottomMargin(10.0);
        hrFmt.setLineHeight(2.0, QTextBlockFormat::FixedHeight);
        hrFmt.setProperty(BlockRoleProperty, static_cast<int>(MarkdownBlockRole::HorizontalRule));
        QTextCharFormat cfmt = ctx->currentBodyCharFormat();
        cfmt.setFontPointSize(1.0);
        ctx->insertOrReuseBlock(hrFmt, cfmt);
        break;
    }

    case MD_BLOCK_FOOTNOTE_DEF: {
        const auto *fd = static_cast<const MD_BLOCK_FOOTNOTE_DEF_DETAIL *>(detail);
        const QString label = attrToString(fd->label);
        QTextBlockFormat bfmt = ctx->defaultBlockFormat(6.0);
        QTextCharFormat cfmt = ctx->currentBodyCharFormat();
        cfmt.setFont(chooseSansFont(ctx->options, ctx->basePt * 0.9));
        ctx->insertOrReuseBlock(bfmt, cfmt);
        if (!label.isEmpty())
            ctx->footnoteAnchors.insert(label, ctx->cursor.position());

        QTextCharFormat numFmt = cfmt;
        numFmt.setForeground(ctx->palette.accent);
        numFmt.setFontWeight(QFont::Bold);
        ctx->cursor.insertText(QStringLiteral("[%1] ").arg(fd->id), numFmt);
        ctx->cursor.setCharFormat(cfmt);
        break;
    }

    case MD_BLOCK_HTML:
    case MD_BLOCK_BLANK:
        break;
    }
    return 0;
}

int onLeaveBlock(MD_BLOCKTYPE type, void *, void *userdata)
{
    auto *ctx = static_cast<ParseContext *>(userdata);
    switch (type) {
    case MD_BLOCK_H: {
        if (ctx->heading.active) {
            QString baseSlug = MarkdownRenderer::slugifyHeading(ctx->heading.text);
            if (!baseSlug.isEmpty()) {
                const int count = ctx->slugCounts.value(baseSlug, 0);
                ctx->slugCounts.insert(baseSlug, count + 1);
                const QString slug = count == 0 ? baseSlug
                                                : QStringLiteral("%1-%2").arg(baseSlug).arg(count);
                ctx->headingAnchors.insert(slug, ctx->heading.startPos);
            }
            ctx->heading.active = false;
        }
        break;
    }

    case MD_BLOCK_CODE: {
        ctx->inCodeBlock = false;
        QString rawCode = ctx->codeBuffer;
        if (rawCode.endsWith(QLatin1Char('\n')))
            rawCode.chop(1);

        ctx->removeUnusedEmptyBlockIfNotOnly();

        const QString displayLang = ctx->highlighter.resolveLanguageName(ctx->codeLangHint);

        QTextFrameFormat ffmt;
        ffmt.setTopMargin(8.0);
        ffmt.setBottomMargin(14.0);
        ffmt.setPadding(14.0);
        ffmt.setBorder(0.0);

        QTextFrame *frame = ctx->cursor.insertFrame(ffmt);
        DecoratedFrame df;
        df.frame = frame;
        df.kind = DecoratedFrame::Kind::CodeBlock;
        df.language = displayLang;
        df.rawCode = rawCode;
        df.rawMarkdown = buildRawCodeBlockMarkdown(rawCode, ctx->codeInfoString, ctx->codeFenceChar);
        ctx->frames.append(df);

        QTextCursor codeCursor = frame->firstCursorPosition();
        QTextBlockFormat firstLineBfmt;
        firstLineBfmt.setLineHeight(105.0, QTextBlockFormat::ProportionalHeight);
        firstLineBfmt.setTopMargin(0.0);
        firstLineBfmt.setBottomMargin(0.0);

        QTextBlockFormat codeBfmt;
        codeBfmt.setLineHeight(138.0, QTextBlockFormat::ProportionalHeight);
        codeBfmt.setTopMargin(0.0);
        codeBfmt.setBottomMargin(0.0);

        QTextCharFormat baseCodeCfmt;
        baseCodeCfmt.setFont(chooseMonoFont(ctx->options, ctx->monoPt));
        baseCodeCfmt.setForeground(ctx->palette.foreground);

        codeCursor.setBlockFormat(firstLineBfmt);
        codeCursor.setBlockCharFormat(baseCodeCfmt);

        const QStringList lines = rawCode.split(QLatin1Char('\n'));
        const QVector<HighlightedLine> runs =
            ctx->highlighter.highlight(rawCode, ctx->codeLangHint, ctx->palette);

        for (int i = 0; i < lines.size(); ++i) {
            if (i > 0)
                codeCursor.insertBlock(codeBfmt, baseCodeCfmt);

            const QString &line = lines.at(i);
            if (line.isEmpty())
                continue;

            const HighlightedLine lineSpans = (i < runs.size()) ? runs.at(i) : HighlightedLine{};
            const int lineLen = static_cast<int>(line.size());
            int pos = 0;
            for (const HighlightSpan &span : lineSpans) {
                const int s = std::clamp(span.start, 0, lineLen);
                const int e = std::clamp(span.start + span.length, s, lineLen);
                if (s > pos)
                    codeCursor.insertText(line.mid(pos, s - pos), baseCodeCfmt);
                if (e > s) {
                    QTextCharFormat tokFmt = baseCodeCfmt;
                    tokFmt.setForeground(span.color);
                    if (span.bold)
                        tokFmt.setFontWeight(QFont::Bold);
                    if (span.italic)
                        tokFmt.setFontItalic(true);
                    if (span.underline)
                        tokFmt.setFontUnderline(true);
                    if (span.strikeThrough)
                        tokFmt.setFontStrikeOut(true);
                    codeCursor.insertText(line.mid(s, e - s), tokFmt);
                }
                pos = std::max(pos, e);
            }
            if (pos < line.size())
                codeCursor.insertText(line.mid(pos), baseCodeCfmt);
        }

        ctx->cursor.setPosition(frame->lastPosition() + 1);
        ctx->topContainer().atEmptyBlock = true;
        ctx->codeBuffer.clear();
        ctx->codeLangHint.clear();
        break;
    }

    case MD_BLOCK_QUOTE:
    case MD_BLOCK_ADMONITION: {
        if (ctx->blockquoteDepth > 0)
            --ctx->blockquoteDepth;
        if (ctx->containers.size() > 1) {
            QTextFrame *frame = ctx->containers.last().frame;
            ctx->containers.removeLast();
            if (frame)
                ctx->cursor.setPosition(frame->lastPosition() + 1);
            ctx->topContainer().atEmptyBlock = true;
        }
        break;
    }

    case MD_BLOCK_UL:
    case MD_BLOCK_OL:
        if (!ctx->lists.isEmpty())
            ctx->lists.removeLast();
        break;

    case MD_BLOCK_LI:
        if (!ctx->listItems.isEmpty())
            ctx->listItems.removeLast();
        break;

    case MD_BLOCK_TABLE: {
        if (ctx->containers.size() > 1) {
            QTextTable *table = ctx->containers.last().table;
            ctx->containers.removeLast();
            if (table)
                ctx->cursor.setPosition(table->lastPosition() + 1);
            ctx->topContainer().atEmptyBlock = true;
        }
        break;
    }

    default:
        break;
    }
    return 0;
}

int onEnterSpan(MD_SPANTYPE type, void *detail, void *userdata)
{
    auto *ctx = static_cast<ParseContext *>(userdata);
    if (ctx->inCodeBlock)
        return 0;

    if (type == MD_SPAN_IMG) {
        const auto *id = static_cast<const MD_SPAN_IMG_DETAIL *>(detail);
        ctx->image = {true, attrToString(id->src), QString()};
        return 0;
    }

    ctx->ensureActiveBlockForInline();
    QTextCharFormat prev = ctx->cursor.charFormat();
    ctx->spanStack.append(SpanStyleFrame{type, prev});

    QTextCharFormat next = prev;
    switch (type) {
    case MD_SPAN_EM:
        next.setFontItalic(true);
        break;
    case MD_SPAN_STRONG:
        next.setFontWeight(QFont::Bold);
        break;
    case MD_SPAN_DEL:
        next.setFontStrikeOut(true);
        next.setForeground(ctx->palette.darkForeground);
        break;
    case MD_SPAN_U:
    case MD_SPAN_INS:
        next.setFontUnderline(true);
        break;
    case MD_SPAN_MARK:
        next.setBackground(ctx->palette.highlightBackground);
        break;
    case MD_SPAN_CODE: {
        const double parentPt = prev.fontPointSize() > 0.0 ? prev.fontPointSize() : ctx->basePt;
        next.setFont(chooseMonoFont(ctx->options, parentPt * 0.88));
        if (ctx->heading.active) {
            next.setFontWeight(QFont::Bold);
            next.setBackground(Theme::blend(ctx->palette.background, ctx->palette.foreground, 0.05));
        } else {
            next.setBackground(ctx->palette.inlineCodeBackground);
            next.setForeground(ctx->palette.isDark
                                   ? Theme::blend(ctx->palette.foreground, ctx->palette.cyan, 0.45)
                                   : ctx->palette.brightForeground);
        }
        break;
    }
    case MD_SPAN_A: {
        const auto *ad = static_cast<const MD_SPAN_A_DETAIL *>(detail);
        const QString href = attrToString(ad->href).trimmed();
        if (MarkdownRenderer::isAllowedLinkScheme(href)) {
            next.setAnchor(true);
            next.setAnchorHref(href);
            next.setForeground(ctx->palette.accent);
            next.setFontUnderline(true);
            const QString title = attrToString(ad->title);
            if (!title.isEmpty())
                next.setToolTip(title);
        } else {
            ctx->securityWarnings.append(QObject::tr("Blocked unsafe link scheme: %1").arg(href));
        }
        break;
    }
    case MD_SPAN_FOOTNOTE_REF: {
        const auto *fd = static_cast<const MD_SPAN_FOOTNOTE_REF_DETAIL *>(detail);
        const QString label = attrToString(fd->label);
        QTextCharFormat fnFmt = prev;
        fnFmt.setVerticalAlignment(QTextCharFormat::AlignSuperScript);
        fnFmt.setForeground(ctx->palette.accent);
        fnFmt.setAnchor(true);
        fnFmt.setAnchorHref(QStringLiteral("#fn:%1").arg(label));
        ctx->cursor.insertText(QStringLiteral("[%1]").arg(fd->id), fnFmt);
        break;
    }
    default:
        break;
    }

    ctx->cursor.setCharFormat(next);
    return 0;
}

int onLeaveSpan(MD_SPANTYPE type, void *, void *userdata)
{
    auto *ctx = static_cast<ParseContext *>(userdata);
    if (ctx->inCodeBlock)
        return 0;

    if (type == MD_SPAN_IMG && ctx->image.active) {
        const QString src = ctx->image.src;
        const QString alt = ctx->image.altText;
        ctx->image.active = false;
        ctx->appendSafeImage(src, alt);
        return 0;
    }

    if (!ctx->spanStack.isEmpty()) {
        const auto frame = ctx->spanStack.takeLast();
        ctx->cursor.setCharFormat(frame.previousFormat);
    }
    return 0;
}

int onText(MD_TEXTTYPE type, const MD_CHAR *text, MD_SIZE size, void *userdata)
{
    auto *ctx = static_cast<ParseContext *>(userdata);
    const QString str = QString::fromUtf8(text, static_cast<int>(size));

    if (ctx->inCodeBlock) {
        if (type == MD_TEXT_NULLCHAR)
            ctx->codeBuffer += QChar(0xFFFD);
        else
            ctx->codeBuffer += str;
        return 0;
    }

    if (ctx->image.active) {
        if (type == MD_TEXT_ENTITY)
            ctx->image.altText += MarkdownRenderer::decodeEntity(str);
        else if (type == MD_TEXT_NULLCHAR)
            ctx->image.altText += QChar(0xFFFD);
        else if (type != MD_TEXT_HTML)
            ctx->image.altText += str;
        return 0;
    }

    // Raw HTML is intentionally ignored/never interpreted.
    if (type == MD_TEXT_HTML)
        return 0;

    ctx->ensureActiveBlockForInline();

    QString emitStr;
    switch (type) {
    case MD_TEXT_NULLCHAR:
        emitStr = QString(QChar(0xFFFD));
        break;
    case MD_TEXT_BR:
        emitStr = QString(QChar(0x2028));
        break;
    case MD_TEXT_SOFTBR:
        emitStr = QStringLiteral(" ");
        break;
    case MD_TEXT_ENTITY:
        emitStr = MarkdownRenderer::decodeEntity(str);
        break;
    case MD_TEXT_CODE:
    case MD_TEXT_NORMAL:
    case MD_TEXT_LATEXMATH:
    default:
        emitStr = str;
        break;
    }

    if (!emitStr.isEmpty()) {
        ctx->cursor.insertText(emitStr);
        if (ctx->heading.active)
            ctx->heading.text += emitStr;
    }
    return 0;
}

} // namespace

MarkdownRenderer::MarkdownRenderer(const CodeHighlighter *highlighter)
    : m_highlighter(highlighter)
{
}

bool MarkdownRenderer::isRemoteUrl(const QString &rawTarget)
{
    const QString trimmed = rawTarget.trimmed();
    const QUrl url(trimmed);
    const QString scheme = url.scheme().toLower();
    return scheme == QLatin1String("http")
        || scheme == QLatin1String("https")
        || scheme == QLatin1String("ftp")
        || scheme == QLatin1String("ftps")
        || scheme == QLatin1String("data")
        || scheme == QLatin1String("qrc")
        || trimmed.startsWith(QLatin1String("//"));
}

bool MarkdownRenderer::isAllowedLinkScheme(const QString &rawHref)
{
    const QString trimmed = rawHref.trimmed();
    if (trimmed.isEmpty())
        return false;
    for (QChar ch : trimmed) {
        if (ch.unicode() < 0x20)
            return false;
    }
    if (trimmed.startsWith(QLatin1Char('#')))
        return true;

    const int colon = trimmed.indexOf(QLatin1Char(':'));
    const int slash = trimmed.indexOf(QLatin1Char('/'));
    // Relative path without scheme (e.g. "./docs/guide.md" or "README.md").
    if (colon < 0 || (slash >= 0 && slash < colon))
        return !trimmed.startsWith(QLatin1String("//"));

    const QString scheme = trimmed.left(colon).toLower();
    return scheme == QLatin1String("http")
        || scheme == QLatin1String("https")
        || scheme == QLatin1String("mailto");
}

QString MarkdownRenderer::decodeEntity(const QString &entity)
{
    if (!entity.startsWith(QLatin1Char('&')) || !entity.endsWith(QLatin1Char(';')))
        return entity;

    if (entity.startsWith(QLatin1String("&#x"), Qt::CaseInsensitive)) {
        bool ok = false;
        const uint cp = entity.mid(3, entity.size() - 4).toUInt(&ok, 16);
        if (ok && cp > 0 && cp <= 0x10FFFF && !(cp >= 0xD800 && cp <= 0xDFFF))
            return QString::fromUcs4(reinterpret_cast<const char32_t *>(&cp), 1);
        return QString(QChar(0xFFFD));
    }

    if (entity.startsWith(QLatin1String("&#"))) {
        bool ok = false;
        const uint cp = entity.mid(2, entity.size() - 3).toUInt(&ok, 10);
        if (ok && cp > 0 && cp <= 0x10FFFF && !(cp >= 0xD800 && cp <= 0xDFFF))
            return QString::fromUcs4(reinterpret_cast<const char32_t *>(&cp), 1);
        return QString(QChar(0xFFFD));
    }

    static const QHash<QString, QString> named = {
        {QStringLiteral("&amp;"), QStringLiteral("&")},
        {QStringLiteral("&lt;"), QStringLiteral("<")},
        {QStringLiteral("&gt;"), QStringLiteral(">")},
        {QStringLiteral("&quot;"), QStringLiteral("\"")},
        {QStringLiteral("&apos;"), QStringLiteral("'")},
        {QStringLiteral("&nbsp;"), QString(QChar(0x00A0))},
        {QStringLiteral("&mdash;"), QString(QChar(0x2014))},
        {QStringLiteral("&ndash;"), QString(QChar(0x2013))},
        {QStringLiteral("&hellip;"), QString(QChar(0x2026))},
        {QStringLiteral("&copy;"), QString(QChar(0x00A9))},
        {QStringLiteral("&reg;"), QString(QChar(0x00AE))},
        {QStringLiteral("&trade;"), QString(QChar(0x2122))},
        {QStringLiteral("&times;"), QString(QChar(0x00D7))},
        {QStringLiteral("&laquo;"), QString(QChar(0x00AB))},
        {QStringLiteral("&raquo;"), QString(QChar(0x00BB))},
        {QStringLiteral("&lsquo;"), QString(QChar(0x2018))},
        {QStringLiteral("&rsquo;"), QString(QChar(0x2019))},
        {QStringLiteral("&ldquo;"), QString(QChar(0x201C))},
        {QStringLiteral("&rdquo;"), QString(QChar(0x201D))},
        {QStringLiteral("&rarr;"), QString(QChar(0x2192))},
        {QStringLiteral("&larr;"), QString(QChar(0x2190))},
        {QStringLiteral("&harr;"), QString(QChar(0x2194))},
    };
    return named.value(entity, entity);
}

QString MarkdownRenderer::slugifyHeading(const QString &text)
{
    QString slug;
    slug.reserve(text.size());
    for (QChar ch : text.trimmed().toLower()) {
        if (ch.isLetterOrNumber() || ch == QLatin1Char('_'))
            slug += ch;
        else if (ch == QLatin1Char(' ') || ch == QLatin1Char('-'))
            slug += QLatin1Char('-');
    }
    return slug;
}

QString MarkdownRenderer::resolvedSansFontFamily()
{
    // Pick an explicit proportional sans-serif so desktop configurations
    // that map GeneralFont to a monospace font don't turn prose into mono.
    static const QString resolvedFamily = []() -> QString {
        const QStringList available = QFontDatabase::families();
        static const char *const kPreferred[] = {
            "Adwaita Sans",
            "Inter",
            "Noto Sans",
            "Liberation Sans",
            "DejaVu Sans",
        };
        for (const char *candidate : kPreferred) {
            const QString name = QString::fromLatin1(candidate);
            if (available.contains(name, Qt::CaseInsensitive))
                return name;
        }
        return {};
    }();
    return resolvedFamily.isEmpty() ? QStringLiteral("sans-serif") : resolvedFamily;
}

QString MarkdownRenderer::resolvedMonoFontFamily()
{
    static const QString resolvedFamily = QFontDatabase::systemFont(QFontDatabase::FixedFont).family();
    return resolvedFamily;
}

RenderedDocument MarkdownRenderer::render(const QString &markdown, const ThemePalette &palette,
                                          const MarkdownRenderOptions &options) const
{
    RenderedDocument out;
    out.document = std::make_unique<QTextDocument>();
    out.document->setDocumentMargin(0.0);

    const double zoom = std::clamp(options.zoomFactor, 0.65, 2.5);
    const CodeHighlighter &hl = m_highlighter ? *m_highlighter : m_ownedHighlighter;

    ParseContext ctx{
        out.document.get(),
        QTextCursor(out.document.get()),
        palette,
        options,
        hl,
        12.5 * zoom,
        11.0 * zoom,
        {}, {}, {}, {},
        false, 0, {}, {}, '`', {},
        {}, {},
        {}, {}, {}, {}, {},
        1
    };

    out.document->setDefaultFont(chooseSansFont(options, ctx.basePt));

    QTextFrameFormat rootFmt = out.document->rootFrame()->frameFormat();
    rootFmt.setTopMargin(48.0);
    rootFmt.setBottomMargin(96.0);
    rootFmt.setLeftMargin(0.0);
    rootFmt.setRightMargin(0.0);
    out.document->rootFrame()->setFrameFormat(rootFmt);

    ContainerState root;
    root.frame = out.document->rootFrame();
    root.atEmptyBlock = true;
    ctx.containers.append(root);

    const QByteArray utf8 = markdown.toUtf8();
    MD_PARSER parser{};
    parser.abi_version = 0;
    // Raw HTML blocks and spans are parsed as MD_TEXT_HTML and discarded by
    // onText(), stripping raw tags cleanly without executing or displaying them.
    parser.flags = MD_DIALECT_GITHUB | MD_FLAG_HIGHLIGHT
                 | (options.hardSoftBreaks ? MD_FLAG_HARD_SOFT_BREAKS : 0u);
    parser.enter_block = onEnterBlock;
    parser.leave_block = onLeaveBlock;
    parser.enter_span = onEnterSpan;
    parser.leave_span = onLeaveSpan;
    parser.text = onText;

    if (!utf8.isEmpty())
        md_parse(utf8.constData(), static_cast<MD_SIZE>(utf8.size()), &parser, &ctx);

    out.frames = std::move(ctx.frames);
    out.headingAnchors = std::move(ctx.headingAnchors);
    out.footnoteAnchors = std::move(ctx.footnoteAnchors);
    out.securityWarnings = std::move(ctx.securityWarnings);
    return out;
}
