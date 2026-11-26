import QtQuick
import Quran 1.0

// Lightweight wrapper around C++ MushafCanvas (one clean, undecorated Madinah leaf).
Item {
    id: root
    property var page: ({})
    property string selectedKey: ""
    property var bookmarkKeys: []
    property string spineSide: "none"
    property bool interactive: true
    signal verseClicked(string key)

    MushafCanvas {
        id: canvas
        anchors.fill: parent
        page: root.page || ({})
        fontFamily: quranFontFamily
        spineSide: root.spineSide
        selectedKey: root.selectedKey
        bookmarkKeys: root.bookmarkKeys
        paperColor: theme.paper
        paperEdgeColor: theme.paperEdge
        inkColor: theme.ink
        subtleColor: theme.inkSubtle
        accentColor: theme.accent
        darkPaper: theme.paperMode === 1
    }

    MouseArea {
        anchors.fill: parent
        enabled: root.interactive
        onClicked: (mouse) => {
            const key = canvas.verseAt(mouse.x, mouse.y)
            if (key !== "")
                root.verseClicked(key)
        }
    }
}
