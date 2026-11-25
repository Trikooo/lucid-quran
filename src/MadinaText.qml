import QtQuick

// Renders DigitalKhatt New Madina at >= 40px and scales down when smaller so
// FreeType's CFF2 small-size rasterizer threshold (< 32px) is never hit.
Item {
    id: root
    property string text: ""
    property real pixelSize: 24
    property color color: theme.ink
    property int horizontalAlignment: Text.AlignRight
    property int wrapMode: Text.NoWrap
    property int maximumLineCount: 1
    property int elide: Text.ElideNone

    readonly property int renderSize: Math.max(40, Math.round(pixelSize))
    readonly property real downScale: pixelSize / renderSize

    implicitWidth: inner.implicitWidth * downScale
    implicitHeight: inner.implicitHeight * downScale

    Text {
        id: inner
        anchors.centerIn: parent
        width: root.width > 0 ? root.width / root.downScale : implicitWidth
        text: root.text
        font.family: quranFontFamily
        font.pixelSize: root.renderSize
        color: root.color
        horizontalAlignment: root.horizontalAlignment
        verticalAlignment: Text.AlignVCenter
        wrapMode: root.wrapMode
        maximumLineCount: root.maximumLineCount
        elide: root.elide
        textFormat: Text.PlainText
        scale: root.downScale
        smooth: true
        antialiasing: true
    }
}
