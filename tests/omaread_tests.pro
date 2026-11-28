QT += core gui widgets svg dbus testlib

CONFIG += c++17 testcase link_pkgconfig
PKGCONFIG += md4c
TARGET = omaread_tests
TEMPLATE = app

INCLUDEPATH += ../src /usr/include/KF6/KSyntaxHighlighting
LIBS += -lKF6SyntaxHighlighting

QMAKE_CXXFLAGS += -Wall -Wextra

HEADERS += \
    ../src/document.h \
    ../src/filepicker.h \
    ../src/highlighter.h \
    ../src/launchplan.h \
    ../src/mainwindow.h \
    ../src/markdown.h \
    ../src/markdownview.h \
    ../src/overlays.h \
    ../src/portalfilepicker.h \
    ../src/theme.h \
    ../src/translator.h \
    ../src/usage.h

SOURCES += \
    omaread_tests.cpp \
    ../src/document.cpp \
    ../src/highlighter.cpp \
    ../src/mainwindow.cpp \
    ../src/markdown.cpp \
    ../src/markdownview.cpp \
    ../src/overlays.cpp \
    ../src/portalfilepicker.cpp \
    ../src/theme.cpp \
    ../src/translator.cpp

RESOURCES += ../src/resources.qrc
