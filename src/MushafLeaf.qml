import QtQuick

// One clean, undecorated leaf of the 604-page Madinah mushaf:
// just the surah name, the juz', the 15 calligraphic lines, and the page number.
Item {
    id: root
    property var page: ({})
    property string selectedKey: ""
    property var bookmarkKeys: []
    property string spineSide: "none" // "left", "right", or "none"
    property bool interactive: true
    signal verseClicked(string key)

    readonly property var pageData: page || ({})
    readonly property var lines: pageData.lines || []
    readonly property bool hasPage: (pageData.number || 0) > 0
    readonly property bool opening: pageData.number === 1 || pageData.number === 2
    readonly property real sidePad: Math.round(width * 0.082)
    readonly property real textWidth: Math.max(80, width - sidePad * 2)
    readonly property real baseFont: Math.max(14, opening ? width * 0.064 : width * 0.050)
    readonly property int measureSize: 48

    FontMetrics {
        id: pageMetrics
        font.family: quranFontFamily
        font.pixelSize: root.measureSize
    }

    function displayWord(word) {
        return word.end ? ("\u06DD" + word.text) : word.text
    }

    function arabicDigits(value) {
        if (!value)
            return ""
        const digits = ["٠", "١", "٢", "٣", "٤", "٥", "٦", "٧", "٨", "٩"]
        return String(value).split("").map(c => digits[+c] ?? c).join("")
    }

    // Fit the page's font cleanly inside the margins with breathing room for
    // cursive Arabic overhangs.
    readonly property real fittedFont: {
        let size = root.baseFont
        const available = root.textWidth * 0.94
        const sc = root.baseFont / root.measureSize
        for (let i = 0; i < root.lines.length; ++i) {
            const line = root.lines[i]
            if (line.kind !== "text" || !line.words)
                continue
            let total = 0
            for (let j = 0; j < line.words.length; ++j)
                total += pageMetrics.advanceWidth(root.displayWord(line.words[j])) * sc
            total += root.baseFont * 0.14 * Math.max(0, line.words.length - 1)
            if (total > available)
                size = Math.min(size, root.baseFont * available / total)
        }
        return Math.max(12, size)
    }

    function openingLineHeight(kind) {
        if (kind === "heading")
            return root.fittedFont * 2.15
        if (kind === "basmala")
            return root.fittedFont * 1.85
        return root.fittedFont * 1.80
    }

    // Pure paper surface — no borders or decorative frames.
    Rectangle {
        anchors.fill: parent
        visible: root.hasPage
        gradient: Gradient {
            GradientStop { position: 0.0; color: theme.paper }
            GradientStop { position: 1.0; color: theme.paperEdge }
        }
    }

    // Subtle bookmark ribbon tab at the top edge when the user marks this page (M).
    Rectangle {
        visible: root.hasPage && Boolean(root.pageData.bookmarked)
        anchors.top: parent.top
        x: root.spineSide === "left" ? root.width - root.sidePad - width
         : root.spineSide === "right" ? root.sidePad
         : root.width - root.sidePad - width
        width: 8
        height: 24
        color: theme.accent
        opacity: 0.85
    }

    // Minimal header: just the surah name and the juz'.
    Item {
        id: header
        visible: root.hasPage
        anchors {
            top: parent.top
            left: parent.left
            right: parent.right
            topMargin: Math.round(root.height * 0.030)
            leftMargin: root.sidePad
            rightMargin: root.sidePad
        }
        height: Math.max(26, Math.round(root.height * 0.038))

        MadinaText {
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            text: root.pageData.surahArabic || ""
            pixelSize: Math.max(15, root.width * 0.032)
            color: theme.inkSubtle
            horizontalAlignment: Text.AlignRight
        }

        Row {
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            spacing: 6

            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: root.arabicDigits(root.pageData.juz || 1)
                font.family: "Amiri"
                font.pixelSize: Math.max(15, Math.round(root.width * 0.028))
                color: theme.inkSubtle
                textFormat: Text.PlainText
            }

            MadinaText {
                anchors.verticalCenter: parent.verticalCenter
                text: "الجزء"
                pixelSize: Math.max(15, root.width * 0.032)
                color: theme.inkSubtle
                horizontalAlignment: Text.AlignLeft
            }
        }
    }

    // Opening spread (pages 1–2): clean centered typography, no decorative frame.
    Item {
        visible: root.hasPage && root.opening
        anchors {
            top: header.bottom
            bottom: footer.top
            left: parent.left
            right: parent.right
            leftMargin: root.sidePad
            rightMargin: root.sidePad
        }

        Column {
            id: openingColumn
            anchors.centerIn: parent
            width: parent.width
            spacing: Math.round(root.fittedFont * 0.08)

            Repeater {
                model: root.lines.filter(l => l.kind !== "empty")

                MushafLine {
                    width: openingColumn.width
                    height: root.openingLineHeight(modelData.kind)
                    line: modelData
                    fontSize: root.fittedFont
                    opening: true
                    selectedKey: root.selectedKey
                    bookmarkKeys: root.bookmarkKeys
                    interactive: root.interactive
                    onVerseClicked: (key) => root.verseClicked(key)
                }
            }
        }
    }

    // Standard 15-line Madinah mushaf grid (pages 3–604).
    Item {
        id: body
        visible: root.hasPage && !root.opening
        anchors {
            top: header.bottom
            bottom: footer.top
            left: parent.left
            right: parent.right
            topMargin: Math.round(root.height * 0.012)
            bottomMargin: Math.round(root.height * 0.012)
            leftMargin: root.sidePad
            rightMargin: root.sidePad
        }

        Column {
            anchors.fill: parent

            Repeater {
                model: root.lines

                MushafLine {
                    width: body.width
                    height: body.height / 15
                    line: modelData
                    fontSize: root.fittedFont
                    opening: false
                    selectedKey: root.selectedKey
                    bookmarkKeys: root.bookmarkKeys
                    interactive: root.interactive
                    onVerseClicked: (key) => root.verseClicked(key)
                }
            }
        }
    }

    // Minimal footer: just the page number.
    Item {
        id: footer
        visible: root.hasPage
        anchors {
            bottom: parent.bottom
            left: parent.left
            right: parent.right
            bottomMargin: Math.round(root.height * 0.022)
        }
        height: Math.max(22, Math.round(root.height * 0.032))

        Text {
            anchors.centerIn: parent
            text: root.arabicDigits(root.pageData.number || "")
            font.family: "Amiri"
            font.pixelSize: Math.max(15, Math.round(root.width * 0.028))
            color: theme.inkSubtle
            textFormat: Text.PlainText
        }
    }

    // Natural physical book-gutter shading along the center spine edge.
    Rectangle {
        visible: root.hasPage && root.spineSide === "right"
        anchors { top: parent.top; bottom: parent.bottom; right: parent.right }
        width: Math.max(22, Math.round(root.width * 0.068))
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: "transparent" }
            GradientStop { position: 0.55; color: Qt.rgba(0, 0, 0, theme.paperMode === 1 ? 0.14 : 0.045) }
            GradientStop { position: 0.85; color: Qt.rgba(0, 0, 0, theme.paperMode === 1 ? 0.30 : 0.11) }
            GradientStop { position: 1.0; color: Qt.rgba(0, 0, 0, theme.paperMode === 1 ? 0.44 : 0.18) }
        }
    }

    Rectangle {
        visible: root.hasPage && root.spineSide === "left"
        anchors { top: parent.top; bottom: parent.bottom; left: parent.left }
        width: Math.max(22, Math.round(root.width * 0.068))
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: Qt.rgba(0, 0, 0, theme.paperMode === 1 ? 0.44 : 0.18) }
            GradientStop { position: 0.15; color: Qt.rgba(0, 0, 0, theme.paperMode === 1 ? 0.30 : 0.11) }
            GradientStop { position: 0.45; color: Qt.rgba(0, 0, 0, theme.paperMode === 1 ? 0.14 : 0.045) }
            GradientStop { position: 1.0; color: "transparent" }
        }
    }
}
