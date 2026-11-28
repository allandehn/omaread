#pragma once

#include "theme.h"

#include <QFrame>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QStringList>
#include <QTimer>
#include <QVariantAnimation>
#include <QVector>

class FindPill : public QFrame {
    Q_OBJECT

public:
    explicit FindPill(QWidget *parent = nullptr);

    void applyTheme(const ThemePalette &palette, int radius);
    void retranslate();
    void openAndFocus();
    void setMatchState(int currentOneBased, int totalCount);
    bool hasInputFocus() const;
    QString query() const { return m_input->text(); }

signals:
    void queryChanged(const QString &query);
    void nextRequested();
    void previousRequested();
    void closeRequested();
    void inputFocusChanged(bool focused);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void updateMatchLabel();

    QLineEdit *m_input = nullptr;
    QLabel *m_countLabel = nullptr;
    QPushButton *m_prevButton = nullptr;
    QPushButton *m_nextButton = nullptr;
    QPushButton *m_closeButton = nullptr;

    ThemePalette m_palette;
    int m_current = 0;
    int m_total = 0;
};

class ShortcutsOverlay : public QWidget {
    Q_OBJECT

public:
    explicit ShortcutsOverlay(QWidget *parent = nullptr);

    void applyTheme(const ThemePalette &palette, int radius);
    void setZoomFactor(double zoomFactor);
    void retranslate();

    QString descriptionFontFamily() const;
    double fontScale() const;

signals:
    void closeRequested();

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    struct RowWidgets {
        QLabel *keyLabel = nullptr;
        QLabel *descLabel = nullptr;
    };

    QFrame *m_card = nullptr;
    QLabel *m_titleLabel = nullptr;
    QVector<RowWidgets> m_rows;
    ThemePalette m_palette;
    int m_radius = 0;
    double m_zoomFactor = 1.0;
};

class NoticeOverlay : public QWidget {
    Q_OBJECT

public:
    explicit NoticeOverlay(QWidget *parent = nullptr);

    void applyTheme(const ThemePalette &palette, int radius);
    void setZoomFactor(double zoomFactor);
    void retranslate();
    void showDropLimitNotice(int openedCount, int totalCount, const QStringList &skippedNames);

    QString titleText() const;
    QStringList skippedNames() const { return m_skippedNames; }
    QPushButton *okButton() const { return m_okButton; }

signals:
    void closeRequested();

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    double fontScale() const;
    void refreshText();

    QFrame *m_card = nullptr;
    QLabel *m_titleLabel = nullptr;
    QLabel *m_bodyLabel = nullptr;
    QLabel *m_listLabel = nullptr;
    QLabel *m_hintLabel = nullptr;
    QPushButton *m_okButton = nullptr;
    ThemePalette m_palette;
    int m_radius = 0;
    double m_zoomFactor = 1.0;
    int m_openedCount = 0;
    int m_totalCount = 0;
    QStringList m_skippedNames;
};

class LinkPreviewPill : public QLabel {
    Q_OBJECT

public:
    explicit LinkPreviewPill(QWidget *parent = nullptr);

    void applyTheme(const ThemePalette &palette, int radius);
    void showUrl(const QString &url, int maxWidth);
};

class ToastPill : public QLabel {
    Q_OBJECT

public:
    explicit ToastPill(QWidget *parent = nullptr);

    void applyTheme(const ThemePalette &palette, int radius);
    void showMessage(const QString &text, int durationMs = 1500);

private:
    QTimer m_timer;
};

class ThemedTooltip : public QWidget {
    Q_OBJECT

public:
    static constexpr int kDelayMs = 400;
    static constexpr int kWarmMs = 400;
    static constexpr int kFadeInMs = 130;
    static constexpr int kFadeOutMs = 110;

    explicit ThemedTooltip(QWidget *parent = nullptr);

    void applyTheme(const ThemePalette &palette, int radius);
    void scheduleShow(const QString &text, const QRect &anchorRect, bool preferAbove,
                      bool rightAlign = false, bool monospace = false);
    void hideAnimated();
    void hideImmediately();

    qreal opacity() const { return m_opacity; }
    QString text() const { return m_text; }

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    void startFadeIn();
    void updatePositionAndSize();
    QFont resolvedFont() const;

    ThemePalette m_palette;
    int m_radius = 0;
    QString m_text;
    QRect m_anchorRect;
    bool m_preferAbove = true;
    bool m_rightAlign = false;
    bool m_monospace = false;

    qreal m_opacity = 0.0;
    qreal m_targetOpacity = 0.0;
    QVariantAnimation m_fadeAnim;
    QTimer m_delayTimer;
    QTimer m_warmTimer;
};

class EmptyStateWidget : public QWidget {
    Q_OBJECT

public:
    explicit EmptyStateWidget(QWidget *parent = nullptr);

    void applyTheme(const ThemePalette &palette, int radius = 0);
    void retranslate();
    QPushButton *helpButton() const { return m_helpButton; }
    QFrame *openCard() const { return m_openCard; }
    QFrame *pasteCard() const { return m_pasteCard; }
    QFrame *cliCard() const { return m_cliCard; }
    ThemedTooltip *cliHelpPopup() const { return m_tooltip; }
    ThemedTooltip *tooltip() const { return m_tooltip; }
    QVector<QLabel *> rowLabels() const { return {m_openRow, m_dropRow, m_pasteRow, m_cliRow}; }

signals:
    void helpRequested();
    void openFileRequested();
    void pasteClipboardRequested();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    void positionHelpButton();
    void updateStackWidth();
    void refreshContent();

    QWidget *m_stackContainer = nullptr;
    QFrame *m_openCard = nullptr;
    QFrame *m_dropCard = nullptr;
    QFrame *m_pasteCard = nullptr;
    QFrame *m_cliCard = nullptr;
    QLabel *m_openRow = nullptr;
    QLabel *m_dropRow = nullptr;
    QLabel *m_pasteRow = nullptr;
    QLabel *m_cliRow = nullptr;
    ThemedTooltip *m_tooltip = nullptr;
    QPushButton *m_helpButton = nullptr;
    ThemePalette m_palette;
    int m_radius = 0;
};
