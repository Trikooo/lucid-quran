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
    src/qcffontmanager.h \
    src/search_engine.h \
    src/theme.h \
    src/translator.h

SOURCES += \
    src/main.cpp \
    src/backend.cpp \
    src/bookcurlitem.cpp \
    src/keyrouter.cpp \
    src/mushafrenderer.cpp \
    src/pagecurlmaterial.cpp \
    src/qcffontmanager.cpp \
    src/search_engine.cpp \
    src/theme.cpp \
    src/translator.cpp

INCLUDEPATH += /usr/include/freetype2
LIBS += -lzstd -lfreetype

RESOURCES += src/resources.qrc
