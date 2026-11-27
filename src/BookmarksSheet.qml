import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Bookmarks and Khatmah progress sheet (opened with B), driven by KeyRouter.
Item {
    id: root
    visible: opacity > 0
    enabled: open
    opacity: open ? 1 : 0
    z: 120

    property bool open: false
    property int currentIndex: -1
    readonly property var items: backend.bookmarks

    signal closed()
    signal jumped(string message)

    Behavior on opacity { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

    function show() {
        open = true
        currentIndex = items.length > 0 ? 0 : -1
        Qt.callLater(function() {
            if (root.open)
                list.positionViewAtBeginning()
        })
    }

    function close() {
        if (!open)
            return
        open = false
        currentIndex = -1
        closed()
    }

    function moveSelection(delta) {
        if (items.length === 0)
            return
        if (currentIndex < 0)
            currentIndex = 0
        else
            currentIndex = Math.max(0, Math.min(items.length - 1, currentIndex + delta))
        list.positionViewAtIndex(currentIndex, ListView.Contain)
    }

    function activate(index) {
        if (index < 0 || index >= items.length)
            return
        const item = items[index]
        if (item.kind === "page")
            backend.goToPage(item.page)
        else
            backend.goToVerse(item.key)
        const msg = (translator.arabic && item.referenceArabic) ? item.referenceArabic : item.reference
        close()
        jumped(msg)
    }

    function remove(index) {
        if (index < 0 || index >= items.length)
            return
        const item = items[index]
        if (item.kind === "page")
            backend.togglePageBookmark(item.page)
        else
            backend.toggleBookmark(item.key)
        currentIndex = items.length === 0 ? -1 : Math.min(index, items.length - 1)
    }

    Connections {
        target: keyRouter
        enabled: root.open
        function onModalMove(delta) { root.moveSelection(delta) }
        function onModalActivate()  { root.activate(root.currentIndex) }
        function onModalDelete()    { root.remove(root.currentIndex) }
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
        id: panel
        anchors.centerIn: parent
        width: Math.min(parent.width - 56, 680)
        height: Math.min(parent.height - 56, 600)
        radius: Math.max(8, Math.min(12, theme.panelRadius))
        color: theme.surface
        border.color: theme.surfaceBorder
        border.width: 1
        scale: root.open ? 1.0 : 0.96
        Behavior on scale { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 22
            spacing: 14

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Text {
                    text: qsTr("Bookmarks")
                    font.pixelSize: 18
                    font.bold: true
                    color: theme.uiText
                }

                Item { Layout.fillWidth: true }

                Text {
                    text: qsTr("%n saved", "", root.items.length)
                    font.pixelSize: 11
                    color: theme.uiMuted
                }

                Rectangle {
                    Layout.preferredWidth: 28
                    Layout.preferredHeight: 28
                    radius: 7
                    color: closeH.hovered ? theme.surfaceRaised : "transparent"
                    border.color: closeH.hovered ? theme.surfaceBorder : "transparent"
                    border.width: 1
                    HoverHandler { id: closeH }
                    UiIcon { anchors.centerIn: parent; name: "close"; size: 12; color: closeH.hovered ? theme.uiText : theme.uiMuted }
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: root.close() }
                }
            }

            // Clean Khatmah reading progress bar.
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 54
                radius: Math.max(6, Math.min(8, theme.panelRadius - 2))
                color: theme.surfaceRaised
                border.color: theme.surfaceBorder
                border.width: 1

                ColumnLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 14
                    anchors.rightMargin: 14
                    anchors.topMargin: 10
                    anchors.bottomMargin: 10
                    spacing: 6

                    RowLayout {
                        Layout.fillWidth: true

                        Text {
                            text: qsTr("Khatmah progress")
                            color: theme.uiMuted
                            font.pixelSize: 11
                        }

                        Item { Layout.fillWidth: true }

                        Text {
                            text: qsTr("Page %1 of %2").arg(backend.page).arg(backend.totalPages)
                                  + " · " + Math.round(backend.progress * 100) + "%"
                            color: theme.uiText
                            font.pixelSize: 11
                            font.bold: true
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        height: 4
                        radius: 2
                        color: theme.surfaceBorder

                        Rectangle {
                            anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
                            width: parent.width * backend.progress
                            radius: 2
                            color: theme.accent
                        }
                    }
                }
            }

            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                ListView {
                    id: list
                    anchors.fill: parent
                    clip: true
                    spacing: 4
                    model: root.items
                    currentIndex: root.currentIndex
                    keyNavigationEnabled: false
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                    delegate: Rectangle {
                        id: row
                        readonly property bool isCurrent: index === root.currentIndex
                        x: translator.isRtl ? 8 : 0
                        width: list.width - 8
                        height: modelData.kind === "verse" ? 96 : 64
                        radius: Math.max(6, Math.min(8, theme.panelRadius - 2))
                        color: "transparent"

                        HoverHandler { id: rowHover }

                        Rectangle {
                            anchors.fill: parent
                            radius: parent.radius
                            color: row.isCurrent ? theme.accent : theme.uiText
                            opacity: row.isCurrent ? 0.16 : (rowHover.hovered ? 0.06 : 0)
                        }

                        Rectangle {
                            anchors { left: parent.left; top: parent.top; bottom: parent.bottom; topMargin: 8; bottomMargin: 8 }
                            width: 3
                            radius: 1.5
                            color: theme.accent
                            visible: row.isCurrent
                        }

                        ColumnLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 16
                            anchors.rightMargin: 44
                            anchors.topMargin: 9
                            anchors.bottomMargin: 9
                            spacing: 5

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8

                                Text {
                                    text: (translator.arabic && modelData.referenceArabic)
                                          ? modelData.referenceArabic
                                          : (modelData.reference || "")
                                    color: theme.accent
                                    font.pixelSize: 13
                                    font.bold: true
                                    horizontalAlignment: Text.AlignLeft
                                }

                                Item { Layout.fillWidth: true }

                                Text {
                                    text: qsTr("page %1").arg(modelData.page)
                                    color: theme.uiMuted
                                    font.pixelSize: 11
                                }
                            }

                            MadinaText {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                text: modelData.snippet || ""
                                pixelSize: 20
                                lineHeight: 0.78
                                color: theme.uiText
                                horizontalAlignment: Text.AlignRight
                                wrapMode: Text.Wrap
                                maximumLineCount: modelData.kind === "verse" ? 2 : 1
                                elide: Text.ElideRight
                            }
                        }

                        Rectangle {
                            anchors { right: parent.right; verticalCenter: parent.verticalCenter; rightMargin: 8 }
                            width: 28
                            height: 28
                            radius: 7
                            color: delHover.hovered ? theme.surfaceRaised : "transparent"
                            border.color: delHover.hovered ? theme.surfaceBorder : "transparent"
                            border.width: 1

                            UiIcon {
                                anchors.centerIn: parent
                                name: "close"
                                size: 12
                                color: delHover.hovered ? theme.uiText : theme.uiMuted
                            }

                            HoverHandler { id: delHover }
                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: root.remove(index)
                            }
                        }

                        MouseArea {
                            anchors.fill: parent
                            anchors.rightMargin: 40
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                root.currentIndex = index
                                root.activate(index)
                            }
                        }
                    }
                }

                Column {
                    anchors.centerIn: parent
                    width: parent.width - 48
                    spacing: 8
                    visible: root.items.length === 0

                    Text {
                        width: parent.width
                        text: qsTr("No bookmarks yet")
                        color: theme.uiText
                        font.pixelSize: 16
                        horizontalAlignment: Text.AlignHCenter
                    }

                    Text {
                        width: parent.width
                        text: qsTr("Press M to place a ribbon on the current page, or focus a verse with J / K and press M.")
                        color: theme.uiMuted
                        font.pixelSize: 12
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.Wrap
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: theme.surfaceBorder
                opacity: 0.7
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 12

                Row {
                    spacing: 5
                    Kbd { keys: ["↑", "↓"]; compact: true; anchors.verticalCenter: parent.verticalCenter }
                    Text { text: qsTr("Move"); color: theme.uiMuted; font.pixelSize: 11; anchors.verticalCenter: parent.verticalCenter }
                }

                Row {
                    spacing: 5
                    Kbd { text: "Enter"; compact: true; anchors.verticalCenter: parent.verticalCenter }
                    Text { text: qsTr("Open"); color: theme.uiMuted; font.pixelSize: 11; anchors.verticalCenter: parent.verticalCenter }
                }

                Row {
                    spacing: 5
                    Kbd { text: "Del"; compact: true; anchors.verticalCenter: parent.verticalCenter }
                    Text { text: qsTr("Remove"); color: theme.uiMuted; font.pixelSize: 11; anchors.verticalCenter: parent.verticalCenter }
                }

                Item { Layout.fillWidth: true }

                Kbd { text: "Esc"; compact: true }
            }
        }
    }
}
