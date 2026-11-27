import QtQuick
import QtQuick.Layouts

// Keyboard cheat sheet modal (opened with ?), driven by KeyRouter.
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
        property string keys: ""
        property string label: ""
        Layout.fillWidth: true
        spacing: 12

        Text {
            text: kr.keys
            color: theme.accent
            font.pixelSize: 11
            font.family: "monospace"
            font.bold: true
            Layout.minimumWidth: 116
        }

        Text {
            Layout.fillWidth: true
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
        width: Math.min(parent.width - 56, 780)
        height: Math.min(parent.height - 56, 560)
        radius: Math.max(8, Math.min(12, theme.panelRadius))
        color: theme.surface
        border.color: theme.surfaceBorder
        border.width: 1
        scale: root.open ? 1.0 : 0.96
        Behavior on scale { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

        ColumnLayout {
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

                Text {
                    text: "Esc"
                    font.pixelSize: 11
                    color: theme.uiMuted
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 28

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignTop
                    spacing: 9

                    GroupHeading { label: qsTr("READING") }
                    KeyRow { keys: "Space  →  L"; label: qsTr("Next page") }
                    KeyRow { keys: "⇧Space  ←  H"; label: qsTr("Previous page") }
                    KeyRow { keys: "]  ["; label: qsTr("Next or previous surah") }
                    KeyRow { keys: "}  {"; label: qsTr("Next or previous juz") }
                    KeyRow { keys: "gg  G"; label: qsTr("First or last page") }
                    KeyRow { keys: "42g"; label: qsTr("Jump to page N (e.g. 42g)") }
                    KeyRow { keys: "Ctrl+O  Ctrl+I"; label: qsTr("Jump back or forward in history") }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignTop
                    spacing: 9

                    GroupHeading { label: qsTr("NAVIGATION & TOOLS") }
                    KeyRow { keys: "/  Ctrl+K"; label: qsTr("Omni-search (page, verse, surah, Arabic)") }
                    KeyRow { keys: "S"; label: qsTr("Surah index (114 surahs)") }
                    KeyRow { keys: "B"; label: qsTr("Bookmarks & khatmah progress") }
                    KeyRow { keys: "J  K  ↓  ↑"; label: qsTr("Focus next or previous verse") }
                    KeyRow { keys: "M"; label: qsTr("Toggle bookmark ribbon") }
                    KeyRow { keys: "Y"; label: qsTr("Copy focused verse or current page") }
                    KeyRow { keys: "T"; label: qsTr("Cycle paper palette (Paper / Night / Sepia)") }
                    KeyRow { keys: "C  ⇧T"; label: qsTr("Toggle Tajweed colors") }
                    KeyRow { keys: "R  ⇧C"; label: qsTr("Toggle printed Tajweed legend") }
                    KeyRow { keys: "V"; label: qsTr("Toggle two-page spread / single page") }
                    KeyRow { keys: ",  Ctrl+,"; label: qsTr("Open settings") }
                    KeyRow { keys: "Ctrl+."; label: qsTr("Toggle quick action bar") }
                    KeyRow { keys: "I"; label: qsTr("Show reading status") }
                    KeyRow { keys: "F  F11"; label: qsTr("Toggle fullscreen") }
                    KeyRow { keys: "F3"; label: qsTr("Toggle FPS & performance HUD") }
                    KeyRow { keys: "Q"; label: qsTr("Quit") }
                }
            }
        }
    }
}
