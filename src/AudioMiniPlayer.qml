import QtQuick

// Minimalist floating recitation dock for Sheikh Al-Minshawi (Murattal, Hafs 'an 'Asim).
// Uses crisp vector UiIcon symbols and a properly inset rounded progress bar that never
// overflows the card's rounded corners.
Item {
    id: root
    visible: opacity > 0
    enabled: shown
    opacity: shown ? 1 : 0
    z: 94

    property bool shown: false
    property bool tafsirOpen: false
    property bool tafsirWideSpread: false
    property bool tafsirSingleSplit: false
    property bool tafsirDockRight: false
    property int tafsirPanelWidth: 0
    property bool verseBookmarked: false

    signal jumpToActiveAyah()
    signal tafsirRequested()
    signal bookmarkRequested()

    readonly property int barWidth: Math.min(availableZoneWidth - 24, Math.max(240, row.implicitWidth + 24))
    readonly property int availableZoneWidth: tafsirOpen && tafsirWideSpread
                                              ? Math.round(width * 0.5)
                                              : (tafsirOpen && tafsirSingleSplit
                                                 ? Math.max(360, width - tafsirPanelWidth - 24)
                                                 : width)
    readonly property int zoneCenterX: tafsirOpen && tafsirWideSpread
                                       ? (tafsirDockRight ? Math.round(width * 0.25) : Math.round(width * 0.75))
                                       : (tafsirOpen && tafsirSingleSplit
                                          ? Math.round(tafsirPanelWidth + 16 + (width - tafsirPanelWidth - 16) * 0.5)
                                          : Math.round(width * 0.5))

    Behavior on opacity { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }

    Rectangle {
        id: dock
        LayoutMirroring.enabled: false
        LayoutMirroring.childrenInherit: true
        x: Math.max(12, Math.min(parent.width - width - 12, root.zoneCenterX - width * 0.5))
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 12
        width: root.barWidth
        height: 46
        radius: Math.max(10, Math.min(12, theme.panelRadius))
        color: theme.surface
        border.color: theme.surfaceBorder
        border.width: 1
        clip: true

        Behavior on x { NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }

        // Swallow clicks so they don't pass through to the Mushaf underneath.
        MouseArea {
            anchors.fill: parent
            onClicked: (mouse) => { mouse.accepted = true }
        }

        Row {
            id: row
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.verticalCenter: parent.verticalCenter
            anchors.verticalCenterOffset: -2
            spacing: 6

            // Previous Ayah
            Rectangle {
                width: 28; height: 28; radius: 7
                anchors.verticalCenter: parent.verticalCenter
                color: prevH.hovered ? theme.surfaceRaised : "transparent"
                border.color: prevH.hovered ? theme.surfaceBorder : "transparent"
                border.width: 1
                HoverHandler { id: prevH }
                UiIcon {
                    anchors.centerIn: parent
                    name: "chevron-left"
                    size: 13
                    color: theme.uiText
                }
                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: audio.playPreviousAyah() }
            }

            // Primary Play / Pause / Loading circular button
            Rectangle {
                width: 30; height: 30; radius: 15
                anchors.verticalCenter: parent.verticalCenter
                color: theme.accent
                UiIcon {
                    anchors.centerIn: parent
                    name: audio.loading ? "loading" : (audio.playing ? "pause" : "play")
                    size: audio.loading ? 15 : 14
                    color: theme.accentForeground
                }
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: audio.togglePlayPause(audio.currentKey)
                }
            }

            // Next Ayah
            Rectangle {
                width: 28; height: 28; radius: 7
                anchors.verticalCenter: parent.verticalCenter
                color: nextH.hovered ? theme.surfaceRaised : "transparent"
                border.color: nextH.hovered ? theme.surfaceBorder : "transparent"
                border.width: 1
                HoverHandler { id: nextH }
                UiIcon {
                    anchors.centerIn: parent
                    name: "chevron-right"
                    size: 13
                    color: theme.uiText
                }
                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: audio.playNextAyah() }
            }

            Rectangle { width: 1; height: 18; anchors.verticalCenter: parent.verticalCenter; color: theme.surfaceBorder; opacity: 0.85 }

            // Active Ayah + Reciter readout (clickable to jump back if user flipped away)
            Rectangle {
                width: infoRow.implicitWidth + 12
                height: 28
                radius: 7
                anchors.verticalCenter: parent.verticalCenter
                color: infoH.hovered ? theme.surfaceRaised : "transparent"
                HoverHandler { id: infoH }

                Row {
                    id: infoRow
                    anchors.centerIn: parent
                    spacing: 6

                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: audio.error !== ""
                              ? audio.error
                              : (translator.arabic && audio.currentArabicReference !== ""
                                 ? audio.currentArabicReference
                                 : (audio.currentReference !== "" ? audio.currentReference : audio.currentKey))
                        color: audio.error !== "" ? "#c44536" : theme.uiText
                        font.pixelSize: 12
                        font.bold: true
                    }

                    Text {
                        visible: audio.error === "" && root.availableZoneWidth >= 620
                        anchors.verticalCenter: parent.verticalCenter
                        text: "· " + audio.reciterName
                        color: theme.uiMuted
                        font.pixelSize: 11
                    }

                    // Quiet Surah caching counter (disappears once Surah is cached on disk!)
                    Text {
                        visible: audio.cachingSurah && audio.error === ""
                        anchors.verticalCenter: parent.verticalCenter
                        text: "· " + audio.cachingDone + "/" + audio.cachingTotal
                        color: theme.accent
                        font.family: "monospace"
                        font.pixelSize: 10
                    }
                }

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.jumpToActiveAyah()
                }
            }

            Rectangle { width: 1; height: 18; anchors.verticalCenter: parent.verticalCenter; color: theme.surfaceBorder; opacity: 0.85 }

            // Playback mode pill: Single Ayah / Continuous / Repeat
            Rectangle {
                width: modeTxt.implicitWidth + 14
                height: 26
                radius: 7
                anchors.verticalCenter: parent.verticalCenter
                color: audio.playbackMode !== 0 ? theme.surfaceRaised : (modeH.hovered ? theme.surfaceRaised : "transparent")
                border.color: audio.playbackMode !== 0 ? theme.accent : (modeH.hovered ? theme.surfaceBorder : "transparent")
                border.width: 1
                HoverHandler { id: modeH }

                Text {
                    id: modeTxt
                    anchors.centerIn: parent
                    text: audio.playbackModeLabel
                    color: audio.playbackMode !== 0 ? theme.accent : theme.uiMuted
                    font.pixelSize: 11
                    font.bold: audio.playbackMode !== 0
                }

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: audio.cyclePlaybackMode()
                }
            }

            Rectangle { width: 1; height: 18; anchors.verticalCenter: parent.verticalCenter; color: theme.surfaceBorder; opacity: 0.85 }

            // Single-slot Tafsir button (so ayahActionPill never needs to stack above AudioMiniPlayer!)
            Rectangle {
                width: tafTxt.implicitWidth + 14
                height: 26
                radius: 7
                anchors.verticalCenter: parent.verticalCenter
                color: root.tafsirOpen ? theme.accent : (tafH.hovered ? theme.surfaceRaised : "transparent")
                border.color: root.tafsirOpen ? theme.accent : (tafH.hovered ? theme.surfaceBorder : "transparent")
                border.width: 1
                HoverHandler { id: tafH }

                Text {
                    id: tafTxt
                    anchors.centerIn: parent
                    text: qsTr("Tafsir")
                    color: root.tafsirOpen ? theme.accentForeground : theme.uiText
                    font.pixelSize: 11
                    font.bold: root.tafsirOpen
                }

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.tafsirRequested()
                }
            }

            // Bookmark active verse
            Rectangle {
                width: 28; height: 28; radius: 7
                anchors.verticalCenter: parent.verticalCenter
                color: root.verseBookmarked ? theme.surfaceRaised : (bmH.hovered ? theme.surfaceRaised : "transparent")
                border.color: root.verseBookmarked ? theme.accent : (bmH.hovered ? theme.surfaceBorder : "transparent")
                border.width: 1
                HoverHandler { id: bmH }
                UiIcon {
                    anchors.centerIn: parent
                    name: root.verseBookmarked ? "star-filled" : "star"
                    size: 13
                    color: root.verseBookmarked ? theme.accent : theme.uiMuted
                }
                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: root.bookmarkRequested() }
            }

            // Stop & close button
            Rectangle {
                width: 28; height: 28; radius: 7
                anchors.verticalCenter: parent.verticalCenter
                color: stopH.hovered ? theme.surfaceRaised : "transparent"
                border.color: stopH.hovered ? theme.surfaceBorder : "transparent"
                border.width: 1
                HoverHandler { id: stopH }
                UiIcon {
                    anchors.centerIn: parent
                    name: "close"
                    size: 12
                    color: stopH.hovered ? theme.uiText : theme.uiMuted
                }
                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: audio.stop() }
            }
        }

        // Inset rounded progress bar that stays strictly inside the rounded card corners!
        Item {
            id: progressTrack
            anchors {
                left: parent.left
                right: parent.right
                bottom: parent.bottom
                leftMargin: dock.radius
                rightMargin: dock.radius
                bottomMargin: 4
            }
            height: 3

            Rectangle {
                anchors.fill: parent
                radius: 1.5
                color: theme.surfaceBorder
                opacity: 0.55
            }

            Rectangle {
                anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
                width: Math.max(0, Math.min(parent.width, parent.width * audio.progress))
                radius: 1.5
                color: theme.accent
                Behavior on width {
                    enabled: audio.positionMs > 0
                    NumberAnimation { duration: 75 }
                }
            }
        }

        MouseArea {
            anchors {
                left: progressTrack.left
                right: progressTrack.right
                bottom: parent.bottom
            }
            height: 10
            cursorShape: Qt.PointingHandCursor
            onClicked: (mouse) => {
                if (width > 0)
                    audio.seekFraction(mouse.x / width)
            }
        }
    }
}
