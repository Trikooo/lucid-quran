QT += core gui gui-private svg qml quick quickcontrols2 testlib

CONFIG += c++17 testcase
TARGET = quran_tests
TEMPLATE = app

INCLUDEPATH += ../src /usr/include/freetype2

HEADERS += \
    ../src/backend.h \
    ../src/bookcurlitem.h \
    ../src/keyrouter.h \
    ../src/mushafrenderer.h \
    ../src/pagecurlmaterial.h \
    ../src/qcffontmanager.h \
    ../src/search_engine.h \
    ../src/theme.h \
    ../src/translator.h

SOURCES += \
    quran_tests.cpp \
    ../src/backend.cpp \
    ../src/bookcurlitem.cpp \
    ../src/keyrouter.cpp \
    ../src/mushafrenderer.cpp \
    ../src/pagecurlmaterial.cpp \
    ../src/qcffontmanager.cpp \
    ../src/search_engine.cpp \
    ../src/theme.cpp \
    ../src/translator.cpp

LIBS += -lzstd -lfreetype

RESOURCES += ../src/resources.qrc
