QT += core gui gui-private network multimedia svg qml quick quickcontrols2

CONFIG += c++17 release
TARGET = quran
TEMPLATE = app

HEADERS += \
    src/audioengine.h \
    src/backend.h \
    src/bookcurlitem.h \
    src/keyrouter.h \
    src/mushafrenderer.h \
    src/pagecurlmaterial.h \
    src/qcffontmanager.h \
    src/search_engine.h \
    src/tafsirmanager.h \
    src/theme.h \
    src/translator.h

SOURCES += \
    src/main.cpp \
    src/audioengine.cpp \
    src/backend.cpp \
    src/bookcurlitem.cpp \
    src/keyrouter.cpp \
    src/mushafrenderer.cpp \
    src/pagecurlmaterial.cpp \
    src/qcffontmanager.cpp \
    src/search_engine.cpp \
    src/tafsirmanager.cpp \
    src/theme.cpp \
    src/translator.cpp

INCLUDEPATH += /usr/include/freetype2
LIBS += -lzstd -lfreetype

RESOURCES += src/resources.qrc
