import QtQuick
import QtQuick.Effects
import Yasb.AppWindow

// The blurred picture at the top of a page
Item {
    id: hero

    property alias source: image.source
    required property real scrolled
    readonly property color base: Colors.dark ? "#202020" : "#f3f3f3"

    visible: image.status === Image.Ready

    CoverTone {
        id: sampler

        cover: hero.source
    }

    // Rendered at a small size and scaled up, which makes the blur stronger
    Item {
        id: picture

        width: hero.width / 6
        height: hero.height / 6
        visible: false
        layer.enabled: true
        layer.smooth: true

        Image {
            id: image

            anchors.fill: parent
            fillMode: Image.PreserveAspectCrop
            mipmap: true
            asynchronous: true
        }

        // Darkens the picture, so that the text stays readable
        Rectangle {
            readonly property real lightness: sampler.tone.hslLightness

            anchors.fill: parent
            color: Qt.alpha(hero.base, 0.3 + 0.5 * (Colors.dark ? lightness : 1 - lightness))
        }
    }

    Item {
        id: shape

        anchors.fill: parent
        visible: false
        layer.enabled: true

        Rectangle {
            id: visiblePart

            y: Math.min(hero.scrolled, hero.height)
            width: parent.width
            height: parent.height - y
            topLeftRadius: 7
            gradient: Gradient {
                GradientStop {
                    position: Math.max(0, 1 - 120 / visiblePart.height)
                    color: "#ffffff"
                }

                GradientStop {
                    position: 1
                    color: "transparent"
                }
            }
        }
    }

    MultiEffect {
        width: picture.width
        height: picture.height
        scale: 6
        transformOrigin: Item.TopLeft
        opacity: 0.6 * sampler.tone.a
        source: picture
        autoPaddingEnabled: false
        blurEnabled: true
        blurMax: 64
        blur: 1
        maskEnabled: true
        maskSource: shape
        maskThresholdMin: 0.5
        maskSpreadAtMin: 1
    }
}
