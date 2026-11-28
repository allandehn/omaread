#pragma once

#include "document.h"
#include "filepicker.h"
#include "markdownview.h"
#include "overlays.h"
#include "theme.h"
#include "translator.h"

#include <QList>
#include <QShortcut>
#include <QUrl>
#include <QVector>
#include <QWidget>

#include <functional>

class MainWindow : public QWidget {
    Q_OBJECT

public:
    using SiblingLauncher = std::function<bool(const QStringList &)>;

    MainWindow(Theme &theme, Translator &translator, FilePicker *filePicker = nullptr,
               QWidget *parent = nullptr);
    ~MainWindow() override;

    DocumentController &documentController() { return m_doc; }
    MarkdownView *view() const { return m_view; }
    FindPill *findPill() const { return m_findPill; }
    ShortcutsOverlay *shortcutsOverlay() const { return m_shortcutsOverlay; }
    NoticeOverlay *noticeOverlay() const { return m_noticeOverlay; }
    EmptyStateWidget *emptyState() const { return m_emptyState; }

    void toggleFind();
    void toggleShortcuts();
    void handleEscape();
    void openFilePicker();
    void scheduleOpenFilePicker();
    void openFromClipboard();
    void scheduleOpenFromClipboard();
    void openTargetArgument(const QString &rawTarget, bool openPickerOnDir = true);
    void setStartDirectory(const QString &dir);
    QString pickerStartDirectory() const;
    void setSiblingLauncher(SiblingLauncher launcher) { m_siblingLauncher = std::move(launcher); }
    bool openDroppedUrls(const QList<QUrl> &urls);

    static QString resolveFallbackDirectory(const QString &cwd);

protected:
    bool event(QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    void setupShortcuts();
    void applyTheme();
    void applyTranslations();
    void layoutOverlays();
    void dismissNoticeOverlay();
    void updateSingleKeyShortcutsEnabled();
    void onLinkActivated(const QUrl &url);
    void copySelectionOrFocused();
    void copyRawMarkdown();
    void pasteOrOpenClipboard();

    Theme &m_theme;
    Translator &m_translator;
    FilePicker *m_filePicker = nullptr;

    DocumentController m_doc;
    MarkdownView *m_view = nullptr;
    EmptyStateWidget *m_emptyState = nullptr;
    FindPill *m_findPill = nullptr;
    ShortcutsOverlay *m_shortcutsOverlay = nullptr;
    NoticeOverlay *m_noticeOverlay = nullptr;
    LinkPreviewPill *m_linkPreview = nullptr;
    ToastPill *m_toast = nullptr;

    QVector<QShortcut *> m_singleKeyShortcuts;
    SiblingLauncher m_siblingLauncher;
    QString m_startDirectory;
    bool m_destroying = false;
    bool m_pendingClipboardOpen = false;
    bool m_pendingPickerOpen = false;
};
