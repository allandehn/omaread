#pragma once

#include "filepicker.h"

// Opens files through org.freedesktop.portal.FileChooser over session D-Bus
// (pattern adapted from Omacut, MIT, David Heinemeier Hansson).
class PortalFilePicker : public FilePicker {
    Q_OBJECT

public:
    explicit PortalFilePicker(QObject *parent = nullptr);
    ~PortalFilePicker() override = default;

    void openMarkdownFile(QWindow *parentWindow, const QString &startDirectory) override;

private slots:
    void onPortalResponse(uint response, const QVariantMap &results);

private:
    QString m_activeRequestPath;
};
