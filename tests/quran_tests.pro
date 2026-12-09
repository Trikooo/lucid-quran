QT += core gui gui-private network multimedia svg qml quick quickcontrols2 testlib

CONFIG += c++17 testcase
TARGET = quran_tests
TEMPLATE = app

INCLUDEPATH += ../src /usr/include/freetype2

HEADERS += \
    ../src/audioengine.h \
    ../src/backend.h \
    ../src/bookcurlitem.h \
    ../src/bookframetextures.h \
    ../src/booklighting.h \
    ../src/keyrouter.h \
    ../src/mushafrenderer.h \
    ../src/pagecurlmaterial.h \
    ../src/qcffontmanager.h \
    ../src/search_engine.h \
    ../src/tafsirmanager.h \
    ../src/theme.h \
    ../src/translator.h \
    ../src/updatemanager.h

SOURCES += \
    quran_tests.cpp \
    ../src/audioengine.cpp \
    ../src/backend.cpp \
    ../src/bookcurlitem.cpp \
    ../src/bookframetextures.cpp \
    ../src/keyrouter.cpp \
    ../src/mushafrenderer.cpp \
    ../src/pagecurlmaterial.cpp \
    ../src/qcffontmanager.cpp \
    ../src/search_engine.cpp \
    ../src/tafsirmanager.cpp \
    ../src/theme.cpp \
    ../src/translator.cpp \
    ../src/updatemanager.cpp

LIBS += -lzstd -lfreetype

RESOURCES += ../src/resources.qrc
