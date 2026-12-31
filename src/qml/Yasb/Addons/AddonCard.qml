pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Yasb.AppWindow

// An addon in the grid
ItemDelegate {
    id: card

    required property AddonsState host
    required property var addon
    property bool previewed: false
    property bool held: false
    // Only the content is raised. If the whole card moved, its bottom edge would move away from the mouse and the hover
    // would end.
    property real raised: hovered || held ? 1 : 0
    readonly property real lift: 2 * raised

    Behavior on raised {
        NumberAnimation {
            duration: 250
            easing.type: Easing.BezierSpline
            easing.bezierCurve: card.host.glide
        }
    }

    topPadding: -lift
    bottomPadding: lift
    leftPadding: 0
    rightPadding: 0
    topInset: -lift
    bottomInset: lift
    leftInset: 0
    rightInset: 0
    hoverEnabled: true
    opacity: previewed ? 0 : 1

    HoverHandler {
        onPointChanged: if (hovered)
            card.host.mouseMoved(card, point.scenePosition)
    }

    background: CardBackground {
        raised: card.raised
    }

    contentItem: ColumnLayout {
        spacing: 0

        RoundedImage {
            Layout.fillWidth: true
            Layout.preferredHeight: 158
            Layout.margins: 1
            radius: 7
            roundBottom: false
            source: card.addon.cover
            fill: Colors.subtleFill
            glyph: card.host.typeGlyph(card.addon.type)
            glyphSize: 40
            glyphColor: Colors.secondaryText
        }

        Label {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.leftMargin: 12
            Layout.rightMargin: 12
            Layout.topMargin: 10
            Layout.bottomMargin: 12
            text: card.addon.title
            font.pixelSize: 14
            font.weight: Font.DemiBold
            wrapMode: Text.Wrap
            maximumLineCount: 2
            elide: Text.ElideRight
        }
    }
}
