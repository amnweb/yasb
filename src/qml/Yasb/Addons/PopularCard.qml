pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb.AppWindow

// An addon in the "Popular this week" row of the Home page
ItemDelegate {
    id: card

    required property AddonsState host
    required property var addon
    property real raised: hovered ? 1 : 0
    readonly property real lift: 2 * raised

    Behavior on raised {
        NumberAnimation {
            duration: 250
            easing.type: Easing.BezierSpline
            easing.bezierCurve: card.host.glide
        }
    }

    implicitHeight: 120
    topPadding: 12 - lift
    bottomPadding: 12 + lift
    topInset: -lift
    bottomInset: lift
    leftInset: 0
    rightInset: 0
    hoverEnabled: true

    background: CardBackground {
        raised: card.raised
        color: "transparent"
        border.width: 0

        Rectangle {
            anchors.fill: parent
            radius: 8
            color: Colors.cardFill
            border.color: Colors.cardStroke
            layer.enabled: true
            layer.format: ShaderEffectSource.RGBA16F

            Rectangle {
                anchors.fill: parent
                anchors.margins: 1
                radius: 7
                gradient: Gradient {
                    orientation: Gradient.Horizontal

                    GradientStop {
                        position: 0
                        color: Qt.alpha(sampler.tint, 0.6 * sampler.tone.a)
                    }

                    // The color of the card. Fading to transparent would leave stripes, because the noise doesn't
                    // help with the steps of the opacity.
                    GradientStop {
                        position: 1
                        color: Qt.alpha(Colors.dark ? "#323232" : "#fdfdfd", 0.6 * sampler.tone.a)
                    }
                }
            }

            Noise {
                anchors.fill: parent
            }
        }
    }

    CoverTone {
        id: sampler

        cover: card.addon.cover
    }

    contentItem: RowLayout {
        spacing: 14

        RoundedImage {
            Layout.preferredWidth: 96
            Layout.preferredHeight: 96
            radius: 6
            source: card.addon.cover
            fill: Colors.subtleFill
            glyph: card.host.typeGlyph(card.addon.type)
            glyphSize: 32
            glyphColor: Colors.secondaryText
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: false
            Layout.alignment: Qt.AlignTop
            spacing: 6

            Label {
                Layout.fillWidth: true
                text: card.addon.title
                font.pixelSize: 18
                font.weight: Font.DemiBold
                elide: Text.ElideRight
            }

            Label {
                Layout.fillWidth: true
                text: card.addon.description
                font.pixelSize: 12
                color: Colors.secondaryText
                wrapMode: Text.Wrap
                maximumLineCount: 3
                elide: Text.ElideRight
            }
        }
    }
}
