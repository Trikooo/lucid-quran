QT += core gui gui-private svg qml quick quickcontrols2

CONFIG += c++17 release
TARGET = quran
TEMPLATE = app

HEADERS += \
    src/backend.h \
    src/bookcurlitem.h \
    src/keyrouter.h \
    src/mushafrenderer.h \
    src/pagecurlmaterial.h \
    src/theme.h \
    src/translator.h

SOURCES += \
    src/main.cpp \
    src/backend.cpp \
    src/bookcurlitem.cpp \
    src/keyrouter.cpp \
    src/mushafrenderer.cpp \
    src/pagecurlmaterial.cpp \
    src/theme.cpp \
    src/translator.cpp

RESOURCES += src/resources.qrc
