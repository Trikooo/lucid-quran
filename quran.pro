QT += core gui qml quick quickcontrols2

CONFIG += c++17 release
TARGET = quran
TEMPLATE = app

HEADERS += \
    src/backend.h \
    src/mushafcanvas.h \
    src/theme.h \
    src/translator.h

SOURCES += \
    src/main.cpp \
    src/backend.cpp \
    src/mushafcanvas.cpp \
    src/theme.cpp \
    src/translator.cpp

RESOURCES += src/resources.qrc
