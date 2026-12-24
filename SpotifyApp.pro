QT += core gui qml quick network

TEMPLATE = app
TARGET = SpotifyApp

CONFIG += c++11
CONFIG -= app_bundle

INCLUDEPATH += $$PWD/../../include

LIBS += -llaf-core -llaf-window

SOURCES += \
    src/main.cpp \
    src/SpotifyBackend.cpp \
    src/SpotifyTls.cpp

HEADERS += \
    src/SpotifyBackend.h \
    src/SpotifyTls.h \
    src/QrCodeGen.h

RESOURCES += \
    qml.qrc
