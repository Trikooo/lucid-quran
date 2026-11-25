import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Bookmarks and Khatmah progress sheet (opened with B).
Item {
    id: root
    visible: opacity > 0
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
            keyCatcher.forceActiveFocus()
            list.positionViewAtBeginning()
        })
    }

    function close() {
        open = false
        currentIndex = -1
        closed()
    }

    function activate(index) {
        if (index < 0 || index >= items.length)
            return
        const item = items[index]
        if (item.kind === "page")
            backend.goToPage(item.page)
        else
            backend.goToVerse(item.key)
        const msg = item.reference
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

    Rectangle {
        anchors.fill: parent
        color: "#000000"
        opacity: 0.56

        MouseArea {
            anchors.fill: parent
            onClicked: root.close()
        }
    }

    Rectangle {
        id: panel
        anchors.centerIn: parent
        width: Math.min(parent.width - 64, 640)
        height: Math.min(parent.height - 64, 560)
        radius: Math.max(0, Math.min(10, theme.radius))
        color: theme.surface
        border.color: theme.surfaceBorder
        border.width: 1
        scale: root.open ? 1.0 : 0.96
        Behavior on scale { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 20
            spacing: 14

            RowLayout {
                Layout.fillWidth: true

                Text {
                    text: qsTr("Bookmarks")
                    font.pixelSize: 17
                    font.bold: true
                    color: theme.uiText
                }

                Item { Layout.fillWidth: true }

                Text {
                    text: qsTr("%n saved", "", root.items.length)
                    font.pixelSize: 11
                    color: theme.uiMuted
                }
            }

            // Clean Khatmah reading progress bar.
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 52
                radius: Math.min(6, theme.radius)
                color: theme.surfaceRaised
                border.color: theme.surfaceBorder
                border.width: 1

                ColumnLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 14
                    anchors.rightMargin: 14
                    anchors.topMargin: 9
                    anchors.bottomMargin: 9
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
                            width: parent.width * backend.progress
                            height: parent.height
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
                    spacing: 2
                    model: root.items
                    currentIndex: root.currentIndex
                    boundsBehavior: Flickable.StopAtBounds

                    delegate: Rectangle {
                        width: ListView.view.width
                        height: modelData.kind === "verse" ? 78 : 54
                        radius: Math.min(4, theme.radius)
                        color: "transparent"

                        HoverHandler { id: rowHover }

                        Rectangle {
                            anchors.fill: parent
                            radius: parent.radius
                            color: ListView.isCurrentItem ? theme.accent : theme.uiText
                            opacity: ListView.isCurrentItem ? 0.14 : (rowHover.hovered ? 0.05 : 0)
                        }

                        Rectangle {
                            anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
                            width: 2
                            color: theme.accent
                            visible: ListView.isCurrentItem
                        }

                        ColumnLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 14
                            anchors.rightMargin: 44
                            anchors.topMargin: 7
                            anchors.bottomMargin: 7
                            spacing: 2

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8

                                Text {
                                    text: modelData.reference || ""
                                    color: theme.accent
                                    font.pixelSize: 12
                                    font.bold: true
                                }

                                Item { Layout.fillWidth: true }

                                Text {
                                    text: qsTr("page %1").arg(modelData.page)
                                    color: theme.uiMuted
                                    font.pixelSize: 10
                                }
                            }

                            MadinaText {
                                Layout.fillWidth: true
                                Layout.preferredHeight: modelData.kind === "verse" ? 44 : 26
                                text: modelData.snippet || ""
                                pixelSize: 21
                                color: theme.uiText
                                horizontalAlignment: Text.AlignRight
                                wrapMode: Text.Wrap
                                maximumLineCount: modelData.kind === "verse" ? 2 : 1
                                elide: Text.ElideRight
                            }
                        }

                        Rectangle {
                            anchors { right: parent.right; verticalCenter: parent.verticalCenter; rightMargin: 6 }
                            width: 30
                            height: 30
                            color: "transparent"

                            Text {
                                anchors.centerIn: parent
                                text: "×"
                                font.pixelSize: 18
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
                            anchors.rightMargin: 38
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

            Text {
                Layout.fillWidth: true
                text: qsTr("↑ ↓ move · ↵ open · del remove")
                color: theme.uiMuted
                font.pixelSize: 10
                horizontalAlignment: Text.AlignHCenter
            }
        }
    }

    Item {
        id: keyCatcher
        anchors.fill: parent
        focus: root.open
        Keys.onPressed: (event) => {
            if (event.key === Qt.Key_Down || event.key === Qt.Key_J) {
                if (root.items.length > 0) {
                    root.currentIndex = Math.min(root.currentIndex + 1, root.items.length - 1)
                    list.positionViewAtIndex(root.currentIndex, ListView.Contain)
                }
                event.accepted = true
            } else if (event.key === Qt.Key_Up || event.key === Qt.Key_K) {
                if (root.items.length > 0) {
                    root.currentIndex = Math.max(root.currentIndex - 1, 0)
                    list.positionViewAtIndex(root.currentIndex, ListView.Contain)
                }
                event.accepted = true
            } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                root.activate(root.currentIndex)
                event.accepted = true
            } else if (event.key === Qt.Key_Delete || event.key === Qt.Key_Backspace || event.key === Qt.Key_X) {
                root.remove(root.currentIndex)
                event.accepted = true
            } else if (event.key === Qt.Key_Escape || event.key === Qt.Key_B) {
                root.close()
                event.accepted = true
            }
        }
    }
}
