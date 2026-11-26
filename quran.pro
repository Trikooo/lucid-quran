QT += core gui qml quick quickcontrols2

CONFIG += c++17 release
TARGET = quran
TEMPLATE = app

HEADERS += \
    src/backend.h \
    src/bookcurlitem.h \
    src/mushafrenderer.h \
    src/theme.h \
    src/translator.h

SOURCES += \
    src/main.cpp \
    src/backend.cpp \
    src/bookcurlitem.cpp \
    src/mushafrenderer.cpp \
    src/theme.cpp \
    src/translator.cpp

RESOURCES += src/resources.qrc
