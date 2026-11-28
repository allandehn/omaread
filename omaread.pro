QT += core gui widgets svg dbus

CONFIG += c++17 release link_pkgconfig
PKGCONFIG += md4c
TARGET = omaread
TEMPLATE = app

INCLUDEPATH += /usr/include/KF6/KSyntaxHighlighting
LIBS += -lKF6SyntaxHighlighting

QMAKE_CXXFLAGS += -Wall -Wextra -fstack-protector-strong
QMAKE_CXXFLAGS_RELEASE += -D_FORTIFY_SOURCE=3

HEADERS += \
    src/document.h \
    src/filepicker.h \
    src/highlighter.h \
    src/launchplan.h \
    src/mainwindow.h \
    src/markdown.h \
    src/markdownview.h \
    src/overlays.h \
    src/portalfilepicker.h \
    src/theme.h \
    src/translator.h \
    src/usage.h

SOURCES += \
    src/document.cpp \
    src/highlighter.cpp \
    src/main.cpp \
    src/mainwindow.cpp \
    src/markdown.cpp \
    src/markdownview.cpp \
    src/overlays.cpp \
    src/portalfilepicker.cpp \
    src/theme.cpp \
    src/translator.cpp

RESOURCES += src/resources.qrc
