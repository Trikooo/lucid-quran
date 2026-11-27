import QtQuick
import QtQuick.Layouts

// Keyboard cheat sheet modal (opened with ?), driven by KeyRouter.
// Uses tactile keycap boxes (Kbd) with zero "+" clutter.
Item {
    id: root
    visible: opacity > 0
    opacity: open ? 1 : 0
    z: 120

    property bool open: false
    signal closed()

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

    component KeyRow: RowLayout {
        id: kr
        property var chords: []
        property string label: ""
        Layout.fillWidth: true
        spacing: 12

        Item {
            Layout.preferredWidth: 150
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
        text: label
        color: theme.uiMuted
        font.pixelSize: 10
        font.letterSpacing: 1.4
        font.bold: true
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
        width: Math.min(parent.width - 56, 860)
        height: Math.min(parent.height - 48, mainCol.implicitHeight + 48)
        radius: Math.max(8, Math.min(12, theme.panelRadius))
        color: theme.surface
        border.color: theme.surfaceBorder
        border.width: 1
        scale: root.open ? 1.0 : 0.96
        Behavior on scale { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

        ColumnLayout {
            id: mainCol
            anchors.fill: parent
            anchors.margins: 24
            spacing: 16

            RowLayout {
                Layout.fillWidth: true

                Text {
                    text: qsTr("Keyboard")
                    font.pixelSize: 18
                    font.bold: true
                    color: theme.uiText
                }

                Item { Layout.fillWidth: true }

                Kbd {
                    text: "Esc"
                    compact: true
                    Layout.alignment: Qt.AlignVCenter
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

                    GroupHeading { label: qsTr("READING") }
                    KeyRow { chords: [["Space"], ["→"], ["L"]];      label: qsTr("Next page") }
                    KeyRow { chords: [["⇧", "Space"], ["←"], ["H"]]; label: qsTr("Previous page") }
                    KeyRow { chords: [["]"], ["["]];                 label: qsTr("Next or previous surah") }
                    KeyRow { chords: [["}"], ["{"]];                 label: qsTr("Next or previous juz") }
                    KeyRow { chords: [["g", "g"], ["G"]];            label: qsTr("First or last page") }
                    KeyRow { chords: [["42", "g"]];                  label: qsTr("Jump to page N (e.g. 42g)") }
                    KeyRow { chords: [["Ctrl", "O"], ["Ctrl", "I"]]; label: qsTr("Jump back or forward") }
                    KeyRow { chords: [["J"], ["K"], ["↓"], ["↑"]];   label: qsTr("Focus next or previous verse") }
                    KeyRow { chords: [["Enter"], ["E"]];             label: qsTr("Open Tafsir for focused verse") }
                    KeyRow { chords: [["P"], ["⇧", "P"]];            label: qsTr("Play/pause or stop Al-Minshawi") }
                    KeyRow { chords: [["A"]];                        label: qsTr("Cycle audio mode (Single / Continuous / Repeat)") }
                    KeyRow { chords: [["M"]];                        label: qsTr("Toggle bookmark ribbon") }
                    KeyRow { chords: [["Y"]];                        label: qsTr("Copy focused verse or page") }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignTop
                    spacing: 8

                    GroupHeading { label: qsTr("NAVIGATION & TOOLS") }
                    KeyRow { chords: [["/"], ["Ctrl", "K"]];         label: qsTr("Omni-search (page, verse, surah, Arabic)") }
                    KeyRow { chords: [["S"]];                        label: qsTr("Surah index (114 surahs)") }
                    KeyRow { chords: [["B"]];                        label: qsTr("Bookmarks & khatmah progress") }
                    KeyRow { chords: [["T"]];                        label: qsTr("Cycle theme (Paper / Night / Sepia)") }
                    KeyRow { chords: [["C"], ["⇧", "T"]];            label: qsTr("Toggle Tajweed colors") }
                    KeyRow { chords: [["R"], ["⇧", "C"]];            label: qsTr("Toggle printed Tajweed legend") }
                    KeyRow { chords: [["V"]];                        label: qsTr("Toggle two-page spread / single page") }
                    KeyRow { chords: [[","], ["Ctrl", ","]];         label: qsTr("Open settings") }
                    KeyRow { chords: [["Ctrl", "."]];                label: qsTr("Toggle quick action bar") }
                    KeyRow { chords: [["I"]];                        label: qsTr("Show reading status") }
                    KeyRow { chords: [["F"], ["F11"]];               label: qsTr("Toggle fullscreen") }
                    KeyRow { chords: [["F3"]];                       label: qsTr("Toggle FPS & performance HUD") }
                    KeyRow { chords: [["Q"]];                        label: qsTr("Quit") }
                }
            }
        }
    }
}
