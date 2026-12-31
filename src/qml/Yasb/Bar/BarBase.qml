import QtQuick
import QtQuick.Controls
import Yasb
import Yasb.Themes

Item {
    id: base

    required property BarContext context
    // The context stores the theme as a QObject, because C++ doesn't know the Theme type
    readonly property Theme theme: context.theme as Theme

    readonly property bool dark: theme.dark
    readonly property string name: context.name
    readonly property string screenName: context.screenName
    readonly property string edge: context.edge
    readonly property bool vertical: edge === "left" || edge === "right"
    // Whether there is a maximized window on the bar's monitor
    property bool hasMaximizedWindow: false

    property alias background: surface
    property alias color: surface.color
    property alias gradient: surface.gradient
    property alias radius: surface.radius
    property alias border: surface.border
    // The areas where the backdrop is blurred, as {x, y, width, height, radius} in coordinates of the bar
    property var backdropShapes: [{ x: 0, y: 0, width: width, height: height, radius: radius }]
    // An SVG path for a custom shape. It can include parts outside of this item.
    property string backdropPath: ""

    property int padding: 12
    property int leftPadding: vertical ? 0 : padding
    property int rightPadding: vertical ? 0 : padding
    property int topPadding: vertical ? padding : 0
    property int bottomPadding: vertical ? padding : 0
    property int spacing: 12
    property real contentImplicitLength: longestContent()
    property list<string> slotNames: []
    property list<WidgetSlot> slots: []

    // The menu for a right-click on the bar. Set it to null to disable the menu, or to a custom Component with the same
    // properties.
    property Component contextMenu: Component {
        BarMenu {}
    }
    property Window openedMenu: null
    // Whether the last click on the bar was on a widget. Windows requests the menu when the button is released. At that
    // time a widget that has changed its size may no longer be under the mouse.
    property bool pressedOnWidget: false

    default property alias content: contentArea.data

    function longestContent(): real {
        let longest = 0
        for (let index = 0; index < contentArea.children.length; ++index) {
            const child = contentArea.children[index]
            longest = Math.max(longest, vertical ? child.implicitHeight : child.implicitWidth)
        }
        return longest
    }

    function addSlot(slot: WidgetSlot) {
        slots = [...slots, slot]
        slotNames = [...slotNames, slot.name]
    }

    // Whether there is a widget at this position in the window
    function widgetAt(position: point): bool {
        for (const slot of slots) {
            for (const widget of slot.content.children) {
                if (widget.visible && widget.contains(widget.mapFromItem(null, position)))
                    return true
            }
        }
        return false
    }

    function openContextMenu(position: point) {
        openedMenu?.close()
        if (contextMenu)
            openedMenu = contextMenu.createObject(null, {
                bar: base,
                position: mapToGlobal(position),
                area: Qt.rect(Screen.virtualX, Screen.virtualY, Screen.width, Screen.height)
            })
    }

    implicitWidth: vertical ? 0 : leftPadding + rightPadding + contentImplicitLength
    implicitHeight: vertical ? topPadding + bottomPadding + contentImplicitLength : 0

    ContextMenu.onRequested: position => {
        if (!pressedOnWidget)
            base.openContextMenu(position)
        pressedOnWidget = false
    }

    // The bar window emits this before its items receive the event
    Connections {
        target: base.Window.window
        ignoreUnknownSignals: true

        function onPressed(position: point) {
            base.pressedOnWidget = base.widgetAt(position)
        }
    }

    TapHandler {
        acceptedButtons: Qt.LeftButton | Qt.MiddleButton
        onTapped: base.openedMenu?.close()
    }

    Rectangle {
        id: surface

        anchors.fill: parent
        color: base.theme.bar.background
        border.width: 0
        border.color: base.theme.bar.border
    }

    // Use a Control, so that all labels in the widgets inherit the bar font of the theme. Widgets can override single
    // properties of the font.
    Control {
        id: contentArea

        font: base.theme.bar.font
        anchors.fill: parent
        anchors.leftMargin: base.leftPadding
        anchors.rightMargin: base.rightPadding
        anchors.topMargin: base.topPadding
        anchors.bottomMargin: base.bottomPadding
    }
}
