#pragma once

#include <QFileSystemWatcher>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QVector>

class DocumentController : public QObject {
    Q_OBJECT

public:
    struct HistoryEntry {
        QString filePath;
        QString markdown;
        QString baseDirectory;
        QString title;
        bool isStdin = false;
        bool isStartScreen = false;
        int scrollY = 0;
    };

    explicit DocumentController(QObject *parent = nullptr);

    bool hasDocument() const { return m_hasDocument; }
    bool isStdin() const { return m_isStdin; }
    QString filePath() const { return m_filePath; }
    QString baseDirectory() const { return m_baseDirectory; }
    QString displayTitle() const { return m_displayTitle; }
    QString rawMarkdown() const { return m_rawMarkdown; }
    QString errorMessage() const { return m_errorMessage; }

    bool canGoBack() const { return m_historyIndex > 0; }
    bool canGoForward() const { return m_historyIndex >= 0 && m_historyIndex + 1 < m_history.size(); }

    bool loadFile(const QString &path, int currentScrollY = 0, bool pushHistory = true);
    bool loadStdin(const QByteArray &data);
    void loadMarkdownText(const QString &markdown, const QString &baseDirectory = {},
                          const QString &title = {}, int currentScrollY = 0,
                          bool pushHistory = true);

    bool goBack(int currentScrollY);
    bool goForward(int currentScrollY);

    static QString resolveClipboardFilePath(const QString &rawText);
    static constexpr qint64 maxFileBytes() { return 50LL * 1024LL * 1024LL; }

signals:
    void documentLoaded(int restoreScrollY);
    void documentReloaded();
    void returnedToStartScreen();
    void loadFailed(const QString &message);
    void historyChanged();

private slots:
    void onWatchTriggered();
    void reloadWatchedFile();

private:
    void armWatcher();
    void clearWatcher();
    bool readUtf8File(const QString &path, QString &outText, QString &outError) const;
    bool restoreHistoryEntry(const HistoryEntry &target);

    bool m_hasDocument = false;
    bool m_isStdin = false;
    QString m_filePath;
    QString m_baseDirectory;
    QString m_displayTitle;
    QString m_rawMarkdown;
    QString m_errorMessage;

    QVector<HistoryEntry> m_history;
    int m_historyIndex = -1;

    QFileSystemWatcher m_watcher;
    QTimer m_reloadDebounce;
};
