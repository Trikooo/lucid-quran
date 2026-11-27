import QtQuick
import QtQuick.Layouts

// Simple, beginner-friendly floating Quick Action HUD toggled with Ctrl+.
// Uses clean labels and self-evident symbols only where genuinely helpful,
// plus an explicit Hide button so users can dismiss it at any time.
Item {
    id: root
    visible: opacity > 0
    opacity: open ? 1 : 0
    z: 92

    property bool open: false
    property bool pageBookmarked: false
    property bool tafsirOpen: false
    property bool audioPlaying: false

    signal previousPageRequested()
    signal nextPageRequested()
    signal searchRequested()
    signal surahsRequested()
    signal bookmarksRequested()
    signal bookmarkToggleRequested()
    signal tafsirRequested()
    signal listenRequested()
    signal tajweedToggleRequested()
    signal viewModeToggleRequested()
    signal paperCycleRequested()
    signal settingsRequested()
    signal shortcutsRequested()
    signal hideRequested()

    Behavior on opacity { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

    component HudDivider: Rectangle {
        width: 1
        height: 20
        anchors.verticalCenter: parent.verticalCenter
        color: theme.surfaceBorder
    }

    component HudButton: Rectangle {
        id: btn
        property string label: ""
        property string iconText: ""
        property bool active: false
        property bool subtle: false
        property color swatchColor: "transparent"
        property bool showSwatch: false
        signal clicked()

        width: contentRow.implicitWidth + (label !== "" ? 18 : 14)
        height: 30
        anchors.verticalCenter: parent.verticalCenter
        radius: Math.max(5, Math.min(8, theme.panelRadius - 3))
        color: active ? theme.accent
             : (hover.hovered ? theme.surfaceRaised : "transparent")
        border.color: active ? theme.accent
                    : (hover.hovered ? theme.surfaceBorder : "transparent")
        border.width: 1

        HoverHandler { id: hover }

        Row {
            id: contentRow
            anchors.centerIn: parent
            spacing: 5

            Rectangle {
                visible: btn.showSwatch
                width: 9
                height: 9
                radius: 4.5
                anchors.verticalCenter: parent.verticalCenter
                color: btn.swatchColor
                border.color: theme.surfaceBorder
                border.width: 1
            }

            Text {
                visible: btn.iconText !== ""
                anchors.verticalCenter: parent.verticalCenter
                text: btn.iconText
                color: btn.active ? theme.accentForeground
                     : (btn.subtle ? theme.uiMuted : theme.uiText)
                font.pixelSize: 13
                font.bold: btn.active
            }

            Text {
                visible: btn.label !== ""
                anchors.verticalCenter: parent.verticalCenter
                text: btn.label
                color: btn.active ? theme.accentForeground
                     : (btn.subtle ? theme.uiMuted : theme.uiText)
                font.pixelSize: 12
                font.bold: btn.active
            }
        }

        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: btn.clicked()
        }
    }

    Rectangle {
        id: bar
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: root.open ? 10 : 4
        width: Math.min(parent.width - 28, barRow.implicitWidth + 16)
        height: 40
        radius: Math.max(8, Math.min(12, theme.panelRadius))
        color: theme.surface
        border.color: theme.surfaceBorder
        border.width: 1

        Behavior on anchors.bottomMargin { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

        // Swallow stray clicks on the HUD bar so clicking between buttons never turns a page.
        MouseArea {
            anchors.fill: parent
            onClicked: (mouse) => { mouse.accepted = true }
        }

        Row {
            id: barRow
            anchors.centerIn: parent
            spacing: 4

            // Page navigation
            HudButton {
                iconText: "←"
                onClicked: root.previousPageRequested()
            }

            Rectangle {
                width: Math.min(110, pageLabelTxt.implicitWidth + 16)
                height: 28
                anchors.verticalCenter: parent.verticalCenter
                radius: Math.max(5, Math.min(7, theme.panelRadius - 3))
                color: pgHover.hovered ? theme.surfaceRaised : "transparent"

                HoverHandler { id: pgHover }

                Text {
                    id: pageLabelTxt
                    anchors.centerIn: parent
                    text: qsTr("Page %1").arg(backend.pageLabel)
                    color: theme.uiText
                    font.pixelSize: 12
                    font.bold: true
                }

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.searchRequested()
                }
            }

            HudButton {
                iconText: "→"
                onClicked: root.nextPageRequested()
            }

            HudDivider {}

            // Reading navigation & bookmarks
            HudButton {
                label: qsTr("Search")
                onClicked: root.searchRequested()
            }

            HudButton {
                label: qsTr("Surahs")
                onClicked: root.surahsRequested()
            }

            HudButton {
                label: qsTr("Bookmarks")
                onClicked: root.bookmarksRequested()
            }

            HudButton {
                iconText: root.pageBookmarked ? "★" : "☆"
                active: root.pageBookmarked
                onClicked: root.bookmarkToggleRequested()
            }

            HudDivider {}

            // Study & recitation
            HudButton {
                label: qsTr("Tafsir")
                active: root.tafsirOpen
                onClicked: root.tafsirRequested()
            }

            HudButton {
                iconText: root.audioPlaying ? "❚❚" : "▸"
                label: root.audioPlaying ? qsTr("Pause") : qsTr("Listen")
                active: root.audioPlaying
                onClicked: root.listenRequested()
            }

            HudDivider {}

            // Reading appearance & tools
            HudButton {
                label: qsTr("Tajweed")
                active: backend.tajweed
                onClicked: root.tajweedToggleRequested()
            }

            HudButton {
                label: backend.singlePage ? qsTr("1 Page") : qsTr("2 Pages")
                onClicked: root.viewModeToggleRequested()
            }

            HudButton {
                showSwatch: true
                swatchColor: theme.paper
                label: qsTr("Theme")
                onClicked: root.paperCycleRequested()
            }

            HudButton {
                label: qsTr("Settings")
                onClicked: root.settingsRequested()
            }

            HudButton {
                iconText: "?"
                onClicked: root.shortcutsRequested()
            }

            HudDivider {}

            // Explicit Hide button requested for dismissing the HUD cleanly.
            HudButton {
                label: qsTr("Hide")
                iconText: "×"
                subtle: true
                onClicked: root.hideRequested()
            }
        }
    }
}
