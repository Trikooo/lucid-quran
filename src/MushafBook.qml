import QtQuick

// Full-window open-book Mushaf spanning the entire window edge-to-edge, with a
// silky 3D spine-hinged page-turn animation, dynamic paper lighting, and shadows.
Item {
    id: book
    property string selectedKey: ""
    property var bookmarkKeys: []
    signal verseClicked(string key)

    readonly property bool singleMode: backend.singlePage
    readonly property real leafWidth: singleMode ? width : width * 0.5
    readonly property real leafHeight: height

    property var curRight: ({})
    property var curLeft: ({})
    property var oldRight: ({})
    property var oldLeft: ({})
    property var newRight: ({})
    property var newLeft: ({})

    property bool flipping: false
    property int flipDir: 1 // +1 forward (next), -1 backward (previous)
    property real flipProgress: 0.0
    property int flipDuration: 460
    property bool previewFrozen: false

    function syncImmediate() {
        flipAnim.stop()
        flipping = false
        previewFrozen = false
        flipProgress = 0.0
        const sp = backend.spread
        curRight = sp.right || ({})
        curLeft = sp.left || ({})
    }

    function startFlip(fromPage, toPage, direction) {
        if (previewFrozen)
            return

        const rapid = flipping
        if (rapid) {
            flipAnim.stop()
            curRight = newRight
            curLeft = newLeft
        }

        if (singleMode) {
            oldRight = rapid ? curRight : backend.pageData(fromPage)
            newRight = backend.pageData(toPage)
            oldLeft = ({})
            newLeft = ({})
        } else {
            const oldStart = backend.spreadStartFor(fromPage)
            const newStart = backend.spreadStartFor(toPage)
            if (oldStart === newStart) {
                syncImmediate()
                return
            }
            oldRight = rapid ? curRight : backend.pageData(oldStart)
            oldLeft = rapid ? curLeft : (oldStart + 1 <= backend.totalPages ? backend.pageData(oldStart + 1) : ({}))
            newRight = backend.pageData(newStart)
            newLeft = newStart + 1 <= backend.totalPages ? backend.pageData(newStart + 1) : ({})
        }

        flipDir = direction >= 0 ? 1 : -1
        flipDuration = rapid ? 240 : 460
        flipProgress = 0.0
        flipping = true
        flipAnim.restart()
    }

    function previewFlipAt(t) {
        const curStart = backend.spreadStartFor(backend.page)
        const nextStart = Math.min(backend.totalPages - 1, curStart + 2)
        if (singleMode) {
            oldRight = backend.pageData(backend.page)
            newRight = backend.pageData(Math.min(backend.totalPages, backend.page + 1))
        } else {
            oldRight = backend.pageData(curStart)
            oldLeft = backend.pageData(curStart + 1)
            newRight = backend.pageData(nextStart)
            newLeft = backend.pageData(nextStart + 1)
        }
        flipAnim.stop()
        previewFrozen = true
        flipDir = 1
        flipping = true
        flipProgress = Math.max(0.0, Math.min(1.0, t))
    }

    NumberAnimation {
        id: flipAnim
        target: book
        property: "flipProgress"
        from: 0.0
        to: 1.0
        duration: book.flipDuration
        easing.type: Easing.InOutCubic
        onFinished: {
            book.curRight = book.newRight
            book.curLeft = book.newLeft
            book.flipping = false
            book.flipProgress = 0.0
        }
    }

    Component.onCompleted: syncImmediate()

    Connections {
        target: backend
        function onTurned(fromPage, toPage, direction) {
            book.startFlip(fromPage, toPage, direction)
        }
        function onViewModeChanged() {
            book.syncImmediate()
        }
        function onBookmarksChanged() {
            if (!book.flipping)
                book.syncImmediate()
        }
    }

    // Physical book layout never mirrors: odd page on right, even page on left.
    Item {
        id: stage
        anchors.fill: parent
        clip: true
        LayoutMirroring.enabled: false
        LayoutMirroring.childrenInherit: true

        // ==================== TWO-PAGE OPEN-BOOK SPREAD ====================
        Item {
            id: spreadView
            anchors.fill: parent
            visible: !book.singleMode

            MushafLeaf {
                id: baseLeft
                x: 0
                y: 0
                width: book.leafWidth
                height: book.leafHeight
                spineSide: "right"
                page: !book.flipping ? book.curLeft
                    : (book.flipDir > 0 ? book.newLeft : book.oldLeft)
                selectedKey: book.flipping ? "" : book.selectedKey
                bookmarkKeys: book.bookmarkKeys
                interactive: !book.flipping
                onVerseClicked: (key) => book.verseClicked(key)
            }

            Rectangle {
                id: leftShade
                visible: book.flipping
                x: 0
                y: 0
                width: book.leafWidth
                height: book.leafHeight
                z: 5
                readonly property real shade: book.flipDir > 0
                    ? Math.max(0, 1.0 - book.flipProgress * 2.15) * 0.34
                    : Math.max(0, (book.flipProgress - 0.45) * 1.85) * 0.32
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: Qt.rgba(0, 0, 0, leftShade.shade * 0.12) }
                    GradientStop { position: 0.55; color: Qt.rgba(0, 0, 0, leftShade.shade * 0.52) }
                    GradientStop { position: 1.0; color: Qt.rgba(0, 0, 0, leftShade.shade) }
                }
            }

            MushafLeaf {
                id: baseRight
                x: book.leafWidth
                y: 0
                width: book.leafWidth
                height: book.leafHeight
                spineSide: "left"
                page: !book.flipping ? book.curRight
                    : (book.flipDir > 0 ? book.oldRight : book.newRight)
                selectedKey: book.flipping ? "" : book.selectedKey
                bookmarkKeys: book.bookmarkKeys
                interactive: !book.flipping
                onVerseClicked: (key) => book.verseClicked(key)
            }

            Rectangle {
                id: rightShade
                visible: book.flipping
                x: book.leafWidth
                y: 0
                width: book.leafWidth
                height: book.leafHeight
                z: 5
                readonly property real shade: book.flipDir > 0
                    ? Math.max(0, (book.flipProgress - 0.45) * 1.85) * 0.32
                    : Math.max(0, 1.0 - book.flipProgress * 2.15) * 0.34
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: Qt.rgba(0, 0, 0, rightShade.shade) }
                    GradientStop { position: 0.45; color: Qt.rgba(0, 0, 0, rightShade.shade * 0.52) }
                    GradientStop { position: 1.0; color: Qt.rgba(0, 0, 0, rightShade.shade * 0.12) }
                }
            }

            // 3D turning leaf hinged at the center spine.
            Item {
                id: turningLeaf
                visible: book.flipping
                z: 20

                readonly property bool firstHalf: book.flipProgress < 0.5
                readonly property bool onLeftSide: (book.flipDir > 0 && firstHalf) || (book.flipDir < 0 && !firstHalf)

                x: onLeftSide ? 0 : book.leafWidth
                y: 0
                width: book.leafWidth
                height: book.leafHeight

                readonly property real rotAngle: {
                    if (book.flipDir > 0)
                        return firstHalf ? (book.flipProgress * 180.0) : (-(1.0 - book.flipProgress) * 180.0)
                    return firstHalf ? (-book.flipProgress * 180.0) : ((1.0 - book.flipProgress) * 180.0)
                }

                readonly property real liftCurve: Math.sin(book.flipProgress * Math.PI)

                transform: [
                    Scale {
                        origin.x: turningLeaf.onLeftSide ? book.leafWidth : 0
                        origin.y: book.leafHeight / 2
                        xScale: 1.0 - 0.12 * turningLeaf.liftCurve
                        yScale: 1.0 - 0.16 * turningLeaf.liftCurve
                    },
                    Rotation {
                        origin.x: turningLeaf.onLeftSide ? book.leafWidth : 0
                        origin.y: book.leafHeight / 2
                        axis { x: 0; y: 1; z: 0 }
                        angle: turningLeaf.rotAngle
                    }
                ]

                MushafLeaf {
                    anchors.fill: parent
                    spineSide: turningLeaf.onLeftSide ? "right" : "left"
                    page: {
                        if (book.flipDir > 0)
                            return turningLeaf.firstHalf ? book.oldLeft : book.newRight
                        return turningLeaf.firstHalf ? book.oldRight : book.newLeft
                    }
                    bookmarkKeys: book.bookmarkKeys
                    interactive: false
                }

                Rectangle {
                    id: leafSheen
                    anchors.fill: parent
                    readonly property real intensity: turningLeaf.liftCurve
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop {
                            position: 0.0
                            color: turningLeaf.onLeftSide
                                   ? Qt.rgba(1, 0.99, 0.95, leafSheen.intensity * 0.12)
                                   : Qt.rgba(0, 0, 0, leafSheen.intensity * 0.22)
                        }
                        GradientStop {
                            position: 0.45
                            color: Qt.rgba(1, 0.99, 0.96, leafSheen.intensity * 0.08)
                        }
                        GradientStop {
                            position: 1.0
                            color: turningLeaf.onLeftSide
                                   ? Qt.rgba(0, 0, 0, leafSheen.intensity * 0.22)
                                   : Qt.rgba(1, 0.99, 0.95, leafSheen.intensity * 0.12)
                        }
                    }
                }

                Rectangle {
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    x: turningLeaf.onLeftSide ? 0 : parent.width - 2
                    width: 2
                    color: theme.paperMode === 1 ? "#3a3d47" : "#cbbda0"
                    opacity: turningLeaf.liftCurve * 0.85
                }
            }

            // Center hairline crease at the spine.
            Rectangle {
                x: book.leafWidth - 1
                y: 0
                width: 2
                height: book.leafHeight
                z: 25
                color: theme.spineShade
                opacity: theme.paperMode === 1 ? 0.55 : 0.20
            }
        }

        // ==================== SINGLE FULL-WINDOW PAGE MODE ====================
        Item {
            id: singleView
            anchors.fill: parent
            visible: book.singleMode

            MushafLeaf {
                id: singleBase
                anchors.fill: parent
                spineSide: "none"
                page: !book.flipping ? book.curRight
                    : (book.flipDir > 0 ? book.newRight : book.oldRight)
                selectedKey: book.flipping ? "" : book.selectedKey
                bookmarkKeys: book.bookmarkKeys
                interactive: !book.flipping
                onVerseClicked: (key) => book.verseClicked(key)
                scale: book.flipping
                       ? (book.flipDir > 0 ? 0.988 + 0.012 * book.flipProgress : 1.0 - 0.012 * book.flipProgress)
                       : 1.0
            }

            Rectangle {
                id: singleShade
                anchors.fill: parent
                visible: book.flipping
                z: 5
                readonly property real shade: book.flipDir > 0
                    ? (1.0 - book.flipProgress) * 0.34
                    : book.flipProgress * 0.34
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: Qt.rgba(0, 0, 0, singleShade.shade * 0.25) }
                    GradientStop { position: 1.0; color: Qt.rgba(0, 0, 0, singleShade.shade) }
                }
            }

            Item {
                id: singleTurnLeaf
                anchors.fill: parent
                visible: book.flipping
                z: 20

                readonly property real angleValue: book.flipDir > 0
                    ? book.flipProgress * 92.0
                    : (1.0 - book.flipProgress) * 92.0
                readonly property real curve: Math.sin((angleValue / 92.0) * Math.PI * 0.5)

                transform: [
                    Scale {
                        origin.x: book.leafWidth
                        origin.y: book.leafHeight / 2
                        xScale: 1.0 - 0.10 * singleTurnLeaf.curve
                        yScale: 1.0 - 0.14 * singleTurnLeaf.curve
                    },
                    Rotation {
                        origin.x: book.leafWidth
                        origin.y: book.leafHeight / 2
                        axis { x: 0; y: 1; z: 0 }
                        angle: singleTurnLeaf.angleValue
                    }
                ]

                MushafLeaf {
                    anchors.fill: parent
                    spineSide: "right"
                    page: book.flipDir > 0 ? book.oldRight : book.newRight
                    bookmarkKeys: book.bookmarkKeys
                    interactive: false
                }

                Rectangle {
                    anchors.fill: parent
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.0; color: Qt.rgba(1, 0.99, 0.95, singleTurnLeaf.curve * 0.12) }
                        GradientStop { position: 1.0; color: Qt.rgba(0, 0, 0, singleTurnLeaf.curve * 0.28) }
                    }
                }
            }
        }
    }
}
