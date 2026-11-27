import QtQuick
import QtQuick.Layouts

// Simple, beginner-friendly floating Quick Action HUD toggled with Ctrl+. or Right-Click.
// Uses uniform crisp vector UiIcon symbols and matches AudioMiniPlayer styling identically.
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
        height: 18
        anchors.verticalCenter: parent.verticalCenter
        color: theme.surfaceBorder
        opacity: 0.85
    }

    component HudButton: Rectangle {
        id: btn
        property string label: ""
        property string iconName: ""
        property string iconText: ""
        property int iconSize: 12
        property bool active: false
        property bool subtle: false
        property color swatchColor: "transparent"
        property bool showSwatch: false
        signal clicked()

        readonly property color fgColor: btn.active ? theme.accentForeground
                                       : (btn.subtle ? theme.uiMuted : theme.uiText)

        width: label !== "" ? (contentRow.implicitWidth + 16) : 28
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

            UiIcon {
                visible: btn.iconName !== ""
                anchors.verticalCenter: parent.verticalCenter
                name: btn.iconName
                size: btn.iconSize
                color: btn.fgColor
            }

            Text {
                visible: btn.iconText !== ""
                anchors.verticalCenter: parent.verticalCenter
                text: btn.iconText
                color: btn.fgColor
                font.pixelSize: 12
                font.bold: true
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
        anchors.bottomMargin: root.open ? 10 : 4
        width: Math.min(parent.width - 28, barRow.implicitWidth + 16)
        height: 42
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

            // Page navigation
            HudButton {
                iconName: "arrow-left"
                iconSize: 13
                onClicked: root.previousPageRequested()
            }

            Rectangle {
                width: Math.min(110, pageLabelTxt.implicitWidth + 16)
                height: 28
                anchors.verticalCenter: parent.verticalCenter
                radius: 7
                color: pgHover.hovered ? theme.surfaceRaised : "transparent"
                border.color: pgHover.hovered ? theme.surfaceBorder : "transparent"
                border.width: 1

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
                iconName: "arrow-right"
                iconSize: 13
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
                iconName: root.pageBookmarked ? "star-filled" : "star"
                iconSize: 13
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
                iconName: root.audioPlaying ? "pause" : "play"
                iconSize: 11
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

            // Explicit Hide button
            HudButton {
                iconName: "close"
                iconSize: 11
                label: qsTr("Hide")
                subtle: true
                onClicked: root.hideRequested()
            }
        }
    }
}
