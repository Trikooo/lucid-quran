import QtQuick

// One of the 15 lines on a Madinah mushaf page. Renders DigitalKhatt New Madina
// calligraphy word-by-word right-to-left, justified like the printed mushaf,
// with zero decorative boxes or ornaments.
Item {
    id: root
    property var line: ({})
    property real fontSize: 28
    property bool opening: false
    property string selectedKey: ""
    property var bookmarkKeys: []
    property bool interactive: true
    signal verseClicked(string key)

    readonly property bool isText: line && line.kind === "text"
    readonly property int measureSize: 48
    readonly property real fontScale: fontSize / measureSize

    function displayWord(word) {
        if (!word)
            return ""
        return word.end ? ("\u06DD" + word.text) : word.text
    }

    FontMetrics {
        id: metrics
        font.family: quranFontFamily
        font.pixelSize: root.measureSize
    }

    readonly property var layout: {
        if (!root.isText)
            return { xs: [], ws: [] }
        const words = root.line.words || []
        const count = words.length
        if (count === 0)
            return { xs: [], ws: [] }

        const size = root.fontSize
        const sc = root.fontScale
        let widths = []
        let total = 0
        for (let i = 0; i < count; ++i) {
            const w = metrics.advanceWidth(root.displayWord(words[i])) * sc
            widths.push(w)
            total += w
        }

        const baseGap = size * 0.14
        const available = root.width
        let gap = baseGap
        const natural = total + baseGap * Math.max(0, count - 1)
        const shouldJustify = count > 1 && natural >= available * (root.opening ? 0.56 : 0.68)

        if (count > 1) {
            if (shouldJustify && natural < available)
                gap = baseGap + (available - natural) / (count - 1)
            else if (natural > available)
                gap = Math.max(size * 0.03, baseGap - (natural - available) / (count - 1))
        }

        const used = total + gap * Math.max(0, count - 1)
        const rightEdge = shouldJustify ? available : (available + used) / 2
        let xs = []
        let cursor = rightEdge
        for (let i = 0; i < count; ++i) {
            cursor -= widths[i]
            xs.push(cursor)
            cursor -= gap
        }
        return { xs: xs, ws: widths }
    }

    // Plain calligraphic surah heading — no frame or ornament.
    MadinaText {
        anchors.centerIn: parent
        visible: root.line.kind === "heading"
        text: root.line.text || ""
        pixelSize: Math.max(15, root.opening ? root.fontSize * 1.14 : root.fontSize * 0.94)
        color: theme.ink
        horizontalAlignment: Text.AlignHCenter
    }

    // Plain centered basmala — no flanking diamonds or ornaments.
    MadinaText {
        anchors.centerIn: parent
        visible: root.line.kind === "basmala"
        text: root.line.text || ""
        pixelSize: Math.max(14, root.opening ? root.fontSize * 0.90 : root.fontSize * 0.86)
        color: theme.ink
        horizontalAlignment: Text.AlignHCenter
    }

    Item {
        anchors.fill: parent
        visible: root.isText

        Repeater {
            model: root.line.words || []

            Item {
                id: wordItem
                property var word: root.line.words[index]
                property bool selected: word && word.key === root.selectedKey
                property bool bookmarked: word && root.bookmarkKeys.indexOf(word.key) >= 0

                x: root.layout.xs[index] !== undefined ? root.layout.xs[index] : 0
                y: 0
                width: root.layout.ws[index] !== undefined ? root.layout.ws[index] : 0
                height: root.height

                Rectangle {
                    anchors.fill: parent
                    anchors.leftMargin: -3
                    anchors.rightMargin: -3
                    anchors.topMargin: 2
                    anchors.bottomMargin: 2
                    radius: 3
                    color: theme.accent
                    opacity: wordItem.selected ? 0.16 : (root.interactive && wordHover.hovered ? 0.05 : 0)
                    Behavior on opacity { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
                }

                Rectangle {
                    visible: wordItem.word && wordItem.word.end && wordItem.bookmarked
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: 1
                    width: Math.max(10, parent.width * 0.55)
                    height: 2
                    radius: 1
                    color: theme.accent
                    opacity: 0.78
                }

                MadinaText {
                    anchors.centerIn: parent
                    text: root.displayWord(wordItem.word)
                    pixelSize: root.fontSize
                    color: wordItem.word && wordItem.word.end && wordItem.selected
                           ? theme.accent
                           : theme.ink
                    horizontalAlignment: Text.AlignHCenter
                }

                HoverHandler {
                    id: wordHover
                    enabled: root.interactive
                }

                MouseArea {
                    anchors.fill: parent
                    enabled: root.interactive
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        if (wordItem.word)
                            root.verseClicked(wordItem.word.key)
                    }
                }
            }
        }
    }
}
