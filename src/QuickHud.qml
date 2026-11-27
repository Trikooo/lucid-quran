import QtQuick

// Lean, actionable floating Quick Action HUD toggled with Ctrl+. or Right-Click.
// Strictly follows Hick's Law & Miller's Law: only immediate mid-reading actions,
// grouped in 3 tight visual chunks (Navigate | Current Spot | Settings/Dismiss).
// Set-and-forget preferences (Theme, Layout, Tajweed) live cleanly in Settings.
Item {
    id: root
    visible: opacity > 0
    enabled: open
    opacity: open ? 1 : 0
    z: 92

    property bool open: false
    property bool pageBookmarked: false
    property bool tafsirOpen: false
    property bool audioPlaying: false

    signal searchRequested()
    signal surahsRequested()
    signal bookmarksRequested()
    signal bookmarkToggleRequested()
    signal tafsirRequested()
    signal listenRequested()
    signal settingsRequested()
    signal hideRequested()

    Behavior on opacity { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

    component HudDivider: Rectangle {
        width: 1
        height: 18
        anchors.verticalCenter: parent.verticalCenter
        color: theme.surfaceBorder
        opacity: 0.85
    }

    component HudButton: Rectangle {
        id: btn
        property string label: ""
        property string iconName: ""
        property int iconSize: 12
        property bool active: false
        property bool subtle: false
        signal clicked()

        readonly property color fgColor: btn.active ? theme.accentForeground
                                       : (btn.subtle ? theme.uiMuted : theme.uiText)

        width: label !== "" ? (contentRow.implicitWidth + 18) : 28
        height: 28
        anchors.verticalCenter: parent.verticalCenter
        radius: 7
        color: active ? theme.accent
             : (hover.hovered ? theme.surfaceRaised : "transparent")
        border.color: active ? theme.accent
                    : (hover.hovered ? theme.surfaceBorder : "transparent")
        border.width: 1

        HoverHandler { id: hover }

        Row {
            id: contentRow
            anchors.centerIn: parent
            spacing: 6

            UiIcon {
                visible: btn.iconName !== ""
                anchors.verticalCenter: parent.verticalCenter
                name: btn.iconName
                size: btn.iconSize
                color: btn.fgColor
            }

            Text {
                visible: btn.label !== ""
                anchors.verticalCenter: parent.verticalCenter
                text: btn.label
                color: btn.fgColor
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
        anchors.bottomMargin: root.open ? 12 : 6
        width: Math.min(parent.width - 28, barRow.implicitWidth + 18)
        height: 44
        radius: Math.max(10, Math.min(12, theme.panelRadius))
        color: theme.surface
        border.color: theme.surfaceBorder
        border.width: 1

        Behavior on anchors.bottomMargin { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

        MouseArea {
            anchors.fill: parent
            onClicked: (mouse) => { mouse.accepted = true }
        }

        Row {
            id: barRow
            anchors.centerIn: parent
            spacing: 4

            // Chunk 1: Navigate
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

            HudDivider {}

            // Chunk 2: Act on current spot
            HudButton {
                iconName: root.pageBookmarked ? "star-filled" : "star"
                iconSize: 13
                active: root.pageBookmarked
                onClicked: root.bookmarkToggleRequested()
            }

            HudButton {
                label: qsTr("Tafsir")
                active: root.tafsirOpen
                onClicked: root.tafsirRequested()
            }

            HudButton {
                iconName: root.audioPlaying ? "pause" : "play"
                iconSize: 11
                label: root.audioPlaying ? qsTr("Pause") : qsTr("Listen")
                active: root.audioPlaying
                onClicked: root.listenRequested()
            }

            HudDivider {}

            // Chunk 3: Configure & dismiss
            HudButton {
                label: qsTr("Settings")
                onClicked: root.settingsRequested()
            }

            HudButton {
                iconName: "close"
                iconSize: 12
                subtle: true
                onClicked: root.hideRequested()
            }
        }
    }
}
