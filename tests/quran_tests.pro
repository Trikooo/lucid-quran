QT += core gui qml quick quickcontrols2 testlib

CONFIG += c++17 testcase
TARGET = quran_tests
TEMPLATE = app

INCLUDEPATH += ../src

HEADERS += \
    ../src/backend.h \
    ../src/mushafcanvas.h \
    ../src/theme.h \
    ../src/translator.h

SOURCES += \
    quran_tests.cpp \
    ../src/backend.cpp \
    ../src/mushafcanvas.cpp \
    ../src/theme.cpp \
    ../src/translator.cpp

RESOURCES += ../src/resources.qrc
