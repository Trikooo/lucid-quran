import QtQuick
import QtQuick.Layouts

// Keyboard & Mouse cheat sheet modal (opened with ?), driven by KeyRouter.
// Dynamically reflects user-customized shortcuts and includes mouse right-click / deselect.
Item {
    id: root
    visible: opacity > 0
    enabled: open
    opacity: open ? 1 : 0
    z: 120

    property bool open: false
    signal closed()
    signal customizeRequested()

    Behavior on opacity { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

    function show() {
        open = true
    }

    function close() {
        if (!open)
            return
        open = false
        closed()
    }

    function k(actionId, fallback) {
        // Touch shortcutEntries so QML re-evaluates whenever shortcuts change.
        const _ = keyRouter.shortcutEntries.length
        const res = keyRouter.keysFor(actionId)
        return (res && res.length > 0) ? res : fallback
    }

    component KeyRow: RowLayout {
        id: kr
        property var chords: []
        property string label: ""
        Layout.fillWidth: true
        spacing: 12

        Item {
            Layout.preferredWidth: 158
            Layout.preferredHeight: kbd.implicitHeight

            Kbd {
                id: kbd
                anchors.left: parent.left
                anchors.verticalCenter: parent.verticalCenter
                chords: kr.chords
                compact: true
            }
        }

        Text {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignVCenter
            text: kr.label
            color: theme.uiText
            font.pixelSize: 12
            wrapMode: Text.Wrap
        }
    }

    component GroupHeading: Text {
        property string label: ""
        Layout.fillWidth: true
        text: label
        color: theme.uiMuted
        font.pixelSize: 10
        font.letterSpacing: translator.isRtl ? 0 : 1.4
        font.bold: true
        horizontalAlignment: Text.AlignLeft
    }

    Rectangle {
        anchors.fill: parent
        color: theme.scrim
        opacity: 0.56

        MouseArea {
            anchors.fill: parent
            onClicked: root.close()
        }
    }

    Rectangle {
        anchors.centerIn: parent
        width: Math.min(parent.width - 56, 880)
        height: Math.min(parent.height - 48, mainCol.implicitHeight + 48)
        radius: Math.max(10, Math.min(12, theme.panelRadius))
        color: theme.surface
        border.color: theme.surfaceBorder
        border.width: 1
        scale: root.open ? 1.0 : 0.96
        Behavior on scale { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

        ColumnLayout {
            id: mainCol
            anchors.fill: parent
            anchors.margins: 22
            spacing: 14

            RowLayout {
                Layout.fillWidth: true

                Text {
                    text: qsTr("Shortcuts")
                    font.pixelSize: 18
                    font.bold: true
                    color: theme.uiText
                }

                Item { Layout.fillWidth: true }

                Rectangle {
                    width: custLbl.implicitWidth + 18
                    height: 28
                    radius: 7
                    color: custH.hovered ? theme.surfaceRaised : "transparent"
                    border.color: theme.surfaceBorder
                    border.width: 1
                    HoverHandler { id: custH }

                    Text {
                        id: custLbl
                        anchors.centerIn: parent
                        text: qsTr("Customize…")
                        color: theme.uiText
                        font.pixelSize: 11
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.customizeRequested()
                    }
                }

                Rectangle {
                    width: 28; height: 28; radius: 7
                    color: closeH.hovered ? theme.surfaceRaised : "transparent"
                    border.color: closeH.hovered ? theme.surfaceBorder : "transparent"
                    border.width: 1
                    HoverHandler { id: closeH }
                    UiIcon { anchors.centerIn: parent; name: "close"; size: 12; color: closeH.hovered ? theme.uiText : theme.uiMuted }
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: root.close() }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: theme.surfaceBorder
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 28

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignTop
                    spacing: 8

                    GroupHeading { label: qsTr("READING & STUDY") }
                    KeyRow { chords: [["Space"], ["→"], ["L"]];                            label: qsTr("Next page") }
                    KeyRow { chords: [["⇧", "Space"], ["←"], ["H"]];                       label: qsTr("Previous page") }
                    KeyRow { chords: [["]"], ["["]];                                       label: qsTr("Next or previous surah") }
                    KeyRow { chords: [["}"], ["{"]];                                       label: qsTr("Next or previous juz") }
                    KeyRow { chords: [["g", "g"], ["G"]];                                  label: qsTr("First or last page") }
                    KeyRow { chords: [["42", "g"]];                                        label: qsTr("Jump to page N (e.g. 42g)") }
                    KeyRow { chords: [["Ctrl", "O"], ["Ctrl", "I"]];                       label: qsTr("Jump back or forward") }
                    KeyRow { chords: [["J"], ["K"], ["↓"], ["↑"]];                         label: qsTr("Focus next or previous verse") }
                    KeyRow { chords: [["Enter"], root.k("openTafsir", ["E"])];             label: qsTr("Open Tafsir for focused verse") }
                    KeyRow { chords: [root.k("toggleAudio", ["P"]), root.k("stopAudio", ["⇧", "P"])]; label: qsTr("Play/pause or stop Al-Minshawi") }
                    KeyRow { chords: [root.k("cycleAudioMode", ["A"])];                    label: qsTr("Cycle recitation mode") }
                    KeyRow { chords: [root.k("toggleBookmark", ["M"])];                    label: qsTr("Bookmark verse or page") }
                    KeyRow { chords: [root.k("copyVerse", ["Y"])];                         label: qsTr("Copy focused verse or page") }
                    KeyRow { chords: [["Esc"], ["Click"]];                                 label: qsTr("Deselect verse (click empty space)") }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignTop
                    spacing: 8

                    GroupHeading { label: qsTr("NAVIGATION & TOOLS") }
                    KeyRow { chords: [root.k("openSearch", ["/"]), ["Ctrl", "K"]];         label: qsTr("Omni-search (page, verse, surah, Arabic)") }
                    KeyRow { chords: [root.k("openSurahs", ["S"])];                        label: qsTr("Surah index (114 surahs)") }
                    KeyRow { chords: [root.k("openBookmarks", ["B"])];                     label: qsTr("Bookmarks & khatmah progress") }
                    KeyRow { chords: [root.k("cycleTheme", ["T"])];                        label: qsTr("Cycle theme (Paper / Night / Sepia)") }
                    KeyRow { chords: [root.k("toggleTajweed", ["C"]), ["⇧", "T"]];         label: qsTr("Toggle Tajweed colors") }
                    KeyRow { chords: [root.k("toggleTajweedLegend", ["R"]), ["⇧", "C"]];   label: qsTr("Toggle printed Tajweed legend") }
                    KeyRow { chords: [root.k("toggleViewMode", ["V"])];                    label: qsTr("Toggle two-page spread / single page") }
                    KeyRow { chords: [root.k("openSettings", [","]), ["Ctrl", ","]];       label: qsTr("Open settings") }
                    KeyRow { chords: [root.k("toggleQuickHud", ["Ctrl", "."]), ["Right Click"]]; label: qsTr("Toggle quick action bar") }
                    KeyRow { chords: [root.k("toggleStatus", ["I"])];                      label: qsTr("Show reading status") }
                    KeyRow { chords: [root.k("toggleFullscreen", ["F"]), ["F11"]];         label: qsTr("Toggle fullscreen") }
                    KeyRow { chords: [root.k("togglePerfHud", ["F3"])];                    label: qsTr("Toggle FPS & performance HUD") }
                    KeyRow { chords: [["Q"]];                                              label: qsTr("Quit") }
                }
            }
        }
    }
}
