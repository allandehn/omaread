#include "document.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QUrl>

QString DocumentController::resolveClipboardFilePath(const QString &rawText)
{
    const QString trimmed = rawText.trimmed();
    if (trimmed.isEmpty() || trimmed.contains(QLatin1Char('\n')) || trimmed.contains(QLatin1Char('\r')))
        return {};

    QString candidate = trimmed;
    if (candidate.size() >= 2) {
        const QChar first = candidate.front();
        const QChar last = candidate.back();
        if ((first == QLatin1Char('"') && last == QLatin1Char('"'))
            || (first == QLatin1Char('\'') && last == QLatin1Char('\''))
            || (first == QLatin1Char('`') && last == QLatin1Char('`'))) {
            candidate = candidate.mid(1, candidate.size() - 2).trimmed();
        }
    }

    if (candidate.startsWith(QLatin1String("file://"), Qt::CaseInsensitive)) {
        const QUrl url(candidate);
        if (!url.isLocalFile())
            return {};
        candidate = url.toLocalFile();
    }

    auto checkExisting = [](QString path) -> QString {
        if (path.startsWith(QLatin1String("~/")))
            path = QDir::homePath() + path.mid(1);
        const QFileInfo info(path);
        if (info.exists() && info.isFile())
            return info.canonicalFilePath();
        return {};
    };

    if (const QString direct = checkExisting(candidate); !direct.isEmpty())
        return direct;

    // Strip trailing :line or :line:col suffixes common in agent TUI / compiler output.
    static const QRegularExpression lineColRe(QStringLiteral(R"(:(\d+)(?::\d+)?$)"));
    const QRegularExpressionMatch m = lineColRe.match(candidate);
    if (m.hasMatch())
        return checkExisting(candidate.left(m.capturedStart()));

    return {};
}

namespace {

DocumentController::HistoryEntry startScreenEntry()
{
    return DocumentController::HistoryEntry{{}, {}, {}, {}, false, true, 0};
}

} // namespace

DocumentController::DocumentController(QObject *parent)
    : QObject(parent),
      m_history({startScreenEntry()}),
      m_historyIndex(0)
{
    m_reloadDebounce.setSingleShot(true);
    m_reloadDebounce.setInterval(70);
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, &DocumentController::onWatchTriggered);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, &DocumentController::onWatchTriggered);
    connect(&m_reloadDebounce, &QTimer::timeout, this, &DocumentController::reloadWatchedFile);
}

bool DocumentController::readUtf8File(const QString &path, QString &outText, QString &outError) const
{
    const QFileInfo info(path);
    if (!info.exists() || !info.isFile()) {
        outError = tr("Could not open file: %1").arg(path);
        return false;
    }
    if (info.size() > maxFileBytes()) {
        outError = tr("File exceeds 50 MiB limit: %1").arg(info.fileName());
        return false;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        outError = tr("Could not open file: %1").arg(path);
        return false;
    }
    const QByteArray bytes = file.read(maxFileBytes() + 1);
    if (bytes.size() > maxFileBytes()) {
        outError = tr("File exceeds 50 MiB limit: %1").arg(info.fileName());
        return false;
    }
    outText = QString::fromUtf8(bytes);
    return true;
}

bool DocumentController::loadFile(const QString &path, int currentScrollY, bool pushHistory)
{
    const QFileInfo info(path);
    const QString absPath = info.absoluteFilePath();

    QString content;
    QString err;
    if (!readUtf8File(absPath, content, err)) {
        m_errorMessage = err;
        emit loadFailed(err);
        return false;
    }

    const HistoryEntry entry{absPath, {}, info.absolutePath(), info.fileName(), false, false, 0};
    if (pushHistory) {
        if (m_historyIndex >= 0 && m_historyIndex < m_history.size())
            m_history[m_historyIndex].scrollY = currentScrollY;
        if (m_historyIndex + 1 < m_history.size())
            m_history.resize(m_historyIndex + 1);
        if (m_history.isEmpty() || m_history.last().isStartScreen || m_history.last().filePath != absPath) {
            m_history.append(entry);
            m_historyIndex = m_history.size() - 1;
        }
    } else {
        m_history = {startScreenEntry(), entry};
        m_historyIndex = 1;
    }

    m_hasDocument = true;
    m_isStdin = false;
    m_filePath = absPath;
    m_baseDirectory = info.absolutePath();
    m_displayTitle = info.fileName();
    m_rawMarkdown = content;
    m_errorMessage.clear();

    armWatcher();
    emit historyChanged();
    emit documentLoaded(0);
    return true;
}

bool DocumentController::loadStdin(const QByteArray &data)
{
    if (data.size() > maxFileBytes()) {
        m_errorMessage = tr("File exceeds 50 MiB limit: %1").arg(QStringLiteral("stdin"));
        emit loadFailed(m_errorMessage);
        return false;
    }

    clearWatcher();
    m_hasDocument = true;
    m_isStdin = true;
    m_filePath.clear();
    m_baseDirectory.clear();
    m_displayTitle = QStringLiteral("stdin");
    m_rawMarkdown = QString::fromUtf8(data);
    m_errorMessage.clear();

    m_history = {startScreenEntry(), HistoryEntry{{}, m_rawMarkdown, {}, m_displayTitle, true, false, 0}};
    m_historyIndex = 1;

    emit historyChanged();
    emit documentLoaded(0);
    return true;
}

void DocumentController::loadMarkdownText(const QString &markdown, const QString &baseDirectory,
                                          const QString &title, int currentScrollY, bool pushHistory)
{
    clearWatcher();
    const QString resolvedTitle = title.isEmpty() ? QStringLiteral("omaread") : title;
    const HistoryEntry entry{{}, markdown, baseDirectory, resolvedTitle, false, false, 0};

    if (pushHistory) {
        if (m_historyIndex >= 0 && m_historyIndex < m_history.size())
            m_history[m_historyIndex].scrollY = currentScrollY;
        if (m_historyIndex + 1 < m_history.size())
            m_history.resize(m_historyIndex + 1);
        const bool sameAsTop = !m_history.isEmpty()
                            && !m_history.last().isStartScreen
                            && m_history.last().filePath.isEmpty()
                            && m_history.last().markdown == markdown
                            && m_history.last().baseDirectory == baseDirectory
                            && m_history.last().title == resolvedTitle;
        if (!sameAsTop) {
            m_history.append(entry);
            m_historyIndex = m_history.size() - 1;
        }
    } else {
        m_history = {startScreenEntry(), entry};
        m_historyIndex = 1;
    }

    m_hasDocument = true;
    m_isStdin = false;
    m_filePath.clear();
    m_baseDirectory = baseDirectory;
    m_displayTitle = resolvedTitle;
    m_rawMarkdown = markdown;
    m_errorMessage.clear();

    emit historyChanged();
    emit documentLoaded(0);
}

bool DocumentController::restoreHistoryEntry(const HistoryEntry &target)
{
    if (target.isStartScreen) {
        clearWatcher();
        m_hasDocument = false;
        m_isStdin = false;
        m_filePath.clear();
        m_baseDirectory.clear();
        m_displayTitle.clear();
        m_rawMarkdown.clear();
        m_errorMessage.clear();
        emit historyChanged();
        emit returnedToStartScreen();
        return true;
    }

    if (!target.filePath.isEmpty()) {
        QString content;
        QString err;
        if (!readUtf8File(target.filePath, content, err)) {
            emit loadFailed(err);
            return false;
        }

        const QFileInfo info(target.filePath);
        m_hasDocument = true;
        m_isStdin = false;
        m_filePath = info.absoluteFilePath();
        m_baseDirectory = info.absolutePath();
        m_displayTitle = info.fileName();
        m_rawMarkdown = content;
        m_errorMessage.clear();
        armWatcher();
    } else {
        clearWatcher();
        m_hasDocument = true;
        m_isStdin = target.isStdin;
        m_filePath.clear();
        m_baseDirectory = target.baseDirectory;
        m_displayTitle = target.title;
        m_rawMarkdown = target.markdown;
        m_errorMessage.clear();
    }

    emit historyChanged();
    emit documentLoaded(target.scrollY);
    return true;
}

bool DocumentController::goBack(int currentScrollY)
{
    if (!canGoBack())
        return false;

    m_history[m_historyIndex].scrollY = currentScrollY;
    --m_historyIndex;
    if (!restoreHistoryEntry(m_history.at(m_historyIndex))) {
        ++m_historyIndex;
        return false;
    }
    return true;
}

bool DocumentController::goForward(int currentScrollY)
{
    if (!canGoForward())
        return false;

    m_history[m_historyIndex].scrollY = currentScrollY;
    ++m_historyIndex;
    if (!restoreHistoryEntry(m_history.at(m_historyIndex))) {
        --m_historyIndex;
        return false;
    }
    return true;
}

void DocumentController::clearWatcher()
{
    m_reloadDebounce.stop();
    const auto paths = m_watcher.files() + m_watcher.directories();
    if (!paths.isEmpty())
        m_watcher.removePaths(paths);
}

void DocumentController::armWatcher()
{
    clearWatcher();
    if (m_filePath.isEmpty())
        return;

    const QString parentDir = QFileInfo(m_filePath).absolutePath();
    if (QFileInfo::exists(parentDir))
        m_watcher.addPath(parentDir);
    if (QFileInfo::exists(m_filePath))
        m_watcher.addPath(m_filePath);
}

void DocumentController::onWatchTriggered()
{
    if (!m_filePath.isEmpty())
        m_reloadDebounce.start();
}

void DocumentController::reloadWatchedFile()
{
    if (m_filePath.isEmpty())
        return;

    // Atomic saves (write-temp + rename) detach the file inode from the watcher,
    // so always re-arm before reading the updated content.
    armWatcher();

    QString content;
    QString err;
    if (!readUtf8File(m_filePath, content, err))
        return;

    if (content == m_rawMarkdown)
        return;

    m_rawMarkdown = content;
    emit documentReloaded();
}
