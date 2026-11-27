#pragma once

#include <QObject>
#include <QString>

class QWindow;

// Abstract file picker interface so tests can inject a fake picker while the
// application uses xdg-desktop-portal over D-Bus.
class FilePicker : public QObject {
    Q_OBJECT

public:
    explicit FilePicker(QObject *parent = nullptr) : QObject(parent) {}
    ~FilePicker() override = default;

    virtual void openMarkdownFile(QWindow *parentWindow, const QString &startDirectory) = 0;

signals:
    void fileSelected(const QString &filePath);
    void cancelled();
    void failed(const QString &message);
};
