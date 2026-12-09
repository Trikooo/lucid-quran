QT += core gui gui-private network multimedia svg qml quick quickcontrols2

CONFIG += c++17 release
TARGET = quran
TEMPLATE = app

HEADERS += \
    src/audioengine.h \
    src/backend.h \
    src/bookcurlitem.h \
    src/bookframetextures.h \
    src/booklighting.h \
    src/keyrouter.h \
    src/macosmenu.h \
    src/mushafrenderer.h \
    src/pagecurlmaterial.h \
    src/qcffontmanager.h \
    src/search_engine.h \
    src/tafsirmanager.h \
    src/theme.h \
    src/translator.h \
    src/updatemanager.h

SOURCES += \
    src/main.cpp \
    src/audioengine.cpp \
    src/backend.cpp \
    src/bookcurlitem.cpp \
    src/bookframetextures.cpp \
    src/keyrouter.cpp \
    src/mushafrenderer.cpp \
    src/pagecurlmaterial.cpp \
    src/qcffontmanager.cpp \
    src/search_engine.cpp \
    src/tafsirmanager.cpp \
    src/theme.cpp \
    src/translator.cpp \
    src/updatemanager.cpp

linux {
    INCLUDEPATH += /usr/include/freetype2
    LIBS += -lzstd -lfreetype
}

macx {
    CONFIG += app_bundle
    ICON = assets/icon/quran.icns
    QMAKE_INFO_PLIST = assets/Info.plist
    OBJECTIVE_SOURCES += src/macosmenu.mm
    LIBS += -framework AppKit
    exists(/opt/homebrew/include) {
        INCLUDEPATH += /opt/homebrew/include /opt/homebrew/include/freetype2
        LIBS += -L/opt/homebrew/lib -lzstd -lfreetype
    } else {
        INCLUDEPATH += /usr/local/include /usr/local/include/freetype2
        LIBS += -L/usr/local/lib -lzstd -lfreetype
    }
}

win32 {
    RC_ICONS = assets/icon/quran.ico
    CONFIG += link_pkgconfig
    PKGCONFIG += libzstd freetype2
}

RESOURCES += src/resources.qrc
