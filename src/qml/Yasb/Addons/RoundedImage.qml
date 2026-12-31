pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Effects

// An image with rounded corners that shows a glyph until it is loaded
Item {
    id: root

    property alias source: image.source
    property real radius: 4
    property bool roundBottom: true
    property string glyph
    property int glyphSize: 16
    property color fill
    property color glyphColor
    // A fixed texture size, so that the image isn't rendered again for every frame while its size is animated
    property size textureSize
    readonly property real imageWidth: image.implicitWidth
    readonly property real imageHeight: image.implicitHeight

    Rectangle {
        anchors.fill: parent
        topLeftRadius: root.radius
        topRightRadius: root.radius
        bottomLeftRadius: root.roundBottom ? root.radius : 0
        bottomRightRadius: root.roundBottom ? root.radius : 0
        color: root.fill

        Glyph {
            anchors.centerIn: parent
            visible: image.status !== Image.Ready
            text: root.glyph
            font.pixelSize: root.glyphSize
            color: root.glyphColor
        }
    }

    Item {
        id: picture

        anchors.fill: parent
        visible: image.status === Image.Ready
        // Don't bind this to visible. Images are reloaded when the scale of the screen changes, and toggling the layer
        // at that moment crashes Qt.
        layer.enabled: true
        layer.smooth: true
        layer.textureSize: root.textureSize
        layer.effect: MultiEffect {
            maskEnabled: true
            maskSource: mask
            maskThresholdMin: 0.5
            maskSpreadAtMin: 1
        }

        Image {
            id: image

            anchors.fill: parent
            // Don't set sourceSize, because the image would be downloaded again whenever the size changes
            fillMode: Image.PreserveAspectCrop
            mipmap: true
            asynchronous: true
        }
    }

    Rectangle {
        id: mask

        anchors.fill: parent
        topLeftRadius: root.radius
        topRightRadius: root.radius
        bottomLeftRadius: root.roundBottom ? root.radius : 0
        bottomRightRadius: root.roundBottom ? root.radius : 0
        visible: false
        layer.enabled: true
        layer.smooth: true
        layer.textureSize: root.textureSize
    }
}
