import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Native-style About Lucid Quran popup window (launched on macOS from
// "Lucid Quran -> About Lucid Quran" in the top menu bar, and also testable
// via --overlay about-window).
Window {
    id: aboutWin
    objectName: "aboutWindow"

    property Window hostWindow: null
    readonly property int targetHeight: Math.max(368, Math.min(540, rootCol.implicitHeight + 44))

    title: qsTr("About Lucid Quran")
    width: 376
    minimumWidth: 376
    maximumWidth: 376
    height: targetHeight
    minimumHeight: targetHeight
    maximumHeight: targetHeight
    visible: false
    color: theme.surface
    flags: Qt.Window | Qt.WindowTitleHint | Qt.WindowCloseButtonHint | Qt.CustomizeWindowHint

    function openCentered() {
        if (hostWindow) {
            x = Math.round(hostWindow.x + (hostWindow.width - width) * 0.5)
            y = Math.round(hostWindow.y + (hostWindow.height - height) * 0.42)
        }
        show()
        raise()
        requestActivate()
    }

    Shortcut {
        sequence: "Escape"
        onActivated: aboutWin.close()
    }

    ColumnLayout {
        id: rootCol
        anchors {
            left: parent.left
            right: parent.right
            top: parent.top
            margins: 22
        }
        spacing: 12

        // Centered squircle app icon
        Image {
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: 2
            Layout.preferredWidth: 76
            Layout.preferredHeight: 76
            source: "qrc:/assets/app_icon.svg"
            sourceSize: Qt.size(152, 152)
            smooth: true
            mipmap: true
            fillMode: Image.PreserveAspectFit
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 5

            Text {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                text: qsTr("Lucid Quran")
                color: theme.uiText
                font.pixelSize: 18
                font.bold: true
            }

            Row {
                Layout.alignment: Qt.AlignHCenter
                spacing: 8

                Rectangle {
                    width: verTxt.implicitWidth + 14
                    height: 20
                    radius: 10
                    anchors.verticalCenter: parent.verticalCenter
                    color: theme.surfaceRaised
                    border.color: theme.surfaceBorder
                    border.width: 1

                    Text {
                        id: verTxt
                        anchors.centerIn: parent
                        text: qsTr("Version %1").arg(updater.currentVersion)
                        color: theme.uiText
                        font.family: "monospace"
                        font.pixelSize: 11
                    }
                }

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: updater.platformLabel
                    color: theme.uiMuted
                    font.pixelSize: 11
                }
            }

            Text {
                Layout.fillWidth: true
                Layout.topMargin: 1
                horizontalAlignment: Text.AlignHCenter
                text: qsTr("Fullscreen Madinah mushaf reader")
                color: theme.uiMuted
                font.pixelSize: 12
            }
        }

        // Software update inset card
        Rectangle {
            Layout.fillWidth: true
            Layout.topMargin: 4
            Layout.preferredHeight: updateCardCol.implicitHeight + 24
            radius: 10
            color: updater.updateAvailable
                   ? Qt.alpha(theme.accent, theme.isDark ? 0.11 : 0.08)
                   : (theme.isDark ? Qt.rgba(1, 1, 1, 0.03) : Qt.rgba(0, 0, 0, 0.025))
            border.color: updater.updateAvailable ? Qt.alpha(theme.accent, 0.45) : theme.surfaceBorder
            border.width: 1

            ColumnLayout {
                id: updateCardCol
                anchors {
                    left: parent.left
                    right: parent.right
                    top: parent.top
                    margins: 12
                }
                spacing: 10

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    UiIcon {
                        visible: updater.status === "checking" || updater.status === "installing"
                        name: "loading"
                        size: 13
                        color: theme.accent
                        Layout.alignment: Qt.AlignVCenter
                    }

                    Rectangle {
                        visible: updater.status !== "checking" && updater.status !== "installing"
                        width: 8
                        height: 8
                        radius: 4
                        Layout.alignment: Qt.AlignVCenter
                        color: updater.status === "error" ? "#c44536"
                             : (updater.status === "upToDate" || updater.status === "readyToRestart") ? "#3b9a68"
                             : updater.updateAvailable ? theme.accent
                             : theme.uiMuted
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 1

                        Text {
                            Layout.fillWidth: true
                            text: updater.status === "checking"
                                  ? qsTr("Checking for updates…")
                                  : updater.status === "downloading"
                                    ? qsTr("Downloading v%1…").arg(updater.latestVersion)
                                    : updater.status === "readyToRestart"
                                      ? qsTr("Update v%1 is ready").arg(updater.latestVersion)
                                      : updater.status === "installing"
                                        ? qsTr("Installing update & relaunching…")
                                        : updater.updateAvailable
                                          ? qsTr("Version %1 is available").arg(updater.latestVersion)
                                          : updater.status === "upToDate"
                                            ? qsTr("You're up to date")
                                            : updater.status === "error"
                                              ? qsTr("Update check failed")
                                              : qsTr("Software updates")
                            color: theme.uiText
                            font.pixelSize: 13
                            font.bold: true
                            elide: Text.ElideRight
                        }

                        Text {
                            Layout.fillWidth: true
                            text: updater.status === "error" && updater.errorMessage !== ""
                                  ? updater.errorMessage
                                  : updater.status === "readyToRestart"
                                    ? qsTr("Downloaded inside app — relaunch to finish updating")
                                    : updater.updateAvailable && updater.assetSizeLabel !== ""
                                      ? updater.assetName + " · " + updater.assetSizeLabel
                                      : updater.lastCheckedLabel
                            color: updater.status === "error" ? "#c44536" : theme.uiMuted
                            font.pixelSize: 11
                            wrapMode: Text.Wrap
                            maximumLineCount: 2
                            elide: Text.ElideRight
                        }
                    }
                }

                // Download progress bar
                ColumnLayout {
                    visible: updater.status === "downloading" || updater.status === "installing"
                    Layout.fillWidth: true
                    spacing: 4

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 5
                        radius: 3
                        color: theme.surfaceRaised
                        clip: true

                        Rectangle {
                            width: Math.max(8, parent.width * updater.downloadProgress)
                            height: parent.height
                            radius: 3
                            color: theme.accent
                            Behavior on width { NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Text {
                            Layout.fillWidth: true
                            text: updater.downloadDetail
                            color: theme.uiMuted
                            font.family: "monospace"
                            font.pixelSize: 10
                            elide: Text.ElideRight
                        }
                        Text {
                            text: Math.round(updater.downloadProgress * 100) + "%"
                            color: theme.accent
                            font.family: "monospace"
                            font.pixelSize: 10
                            font.bold: true
                        }
                    }
                }

                // Release notes preview
                Rectangle {
                    visible: updater.updateAvailable && updater.releaseNotes !== ""
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.min(110, notesText.implicitHeight + 16)
                    radius: 7
                    color: theme.surface
                    border.color: theme.surfaceBorder
                    border.width: 1
                    clip: true

                    Flickable {
                        anchors.fill: parent
                        anchors.margins: 8
                        contentHeight: notesText.implicitHeight
                        boundsBehavior: Flickable.StopAtBounds
                        clip: true

                        Text {
                            id: notesText
                            width: parent.width
                            text: updater.releaseNotes
                            color: theme.uiText
                            font.pixelSize: 11
                            lineHeight: 1.35
                            wrapMode: Text.Wrap
                        }
                    }
                }

                // Primary action buttons
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Rectangle {
                        id: primaryBtn
                        Layout.fillWidth: true
                        Layout.preferredHeight: 32
                        radius: 7
                        enabled: updater.status !== "checking" && updater.status !== "installing"
                        opacity: enabled ? 1.0 : 0.65
                        color: updater.status === "downloading"
                               ? theme.surfaceRaised
                               : updater.updateAvailable
                                 ? (primaryHover.hovered ? Qt.lighter(theme.accent, 1.08) : theme.accent)
                                 : (primaryHover.hovered ? theme.surfaceRaised : theme.surface)
                        border.color: updater.updateAvailable && updater.status !== "downloading"
                                      ? theme.accent
                                      : theme.surfaceBorder
                        border.width: 1

                        HoverHandler { id: primaryHover }

                        Text {
                            anchors.centerIn: parent
                            text: updater.status === "downloading"
                                  ? qsTr("Cancel Download")
                                  : updater.primaryActionLabel
                            color: updater.updateAvailable && updater.status !== "downloading"
                                   ? theme.accentForeground
                                   : theme.uiText
                            font.pixelSize: 12
                            font.bold: true
                        }

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: primaryBtn.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                            onClicked: {
                                if (updater.status === "downloading")
                                    updater.cancelDownload()
                                else
                                    updater.startUpdate()
                            }
                        }
                    }

                    Rectangle {
                        visible: updater.updateAvailable || updater.status === "error"
                        Layout.preferredWidth: relBtnText.implicitWidth + 20
                        Layout.preferredHeight: 32
                        radius: 7
                        color: relHover.hovered ? theme.surfaceRaised : "transparent"
                        border.color: theme.surfaceBorder
                        border.width: 1

                        HoverHandler { id: relHover }

                        Text {
                            id: relBtnText
                            anchors.centerIn: parent
                            text: qsTr("Notes")
                            color: theme.uiMuted
                            font.pixelSize: 12
                        }

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: updater.openReleasePage()
                        }
                    }
                }
            }
        }

        // Quiet footer links
        RowLayout {
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: 2
            spacing: 10

            Text {
                text: qsTr("GitHub")
                color: ghHover.hovered ? theme.accent : theme.uiMuted
                font.pixelSize: 11
                HoverHandler { id: ghHover }
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: updater.openRepoPage()
                }
            }

            Text {
                text: "·"
                color: theme.uiMuted
                font.pixelSize: 11
            }

            Text {
                text: qsTr("Releases")
                color: rlsHover.hovered ? theme.accent : theme.uiMuted
                font.pixelSize: 11
                HoverHandler { id: rlsHover }
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: updater.openReleasePage()
                }
            }

            Text {
                text: "·"
                color: theme.uiMuted
                font.pixelSize: 11
            }

            Text {
                text: qsTr("MIT License")
                color: theme.uiMuted
                font.pixelSize: 11
            }
        }
    }
}
