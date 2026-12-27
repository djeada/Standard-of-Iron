import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

// A word on the painted line that can be chosen: its key first, in ochre, then the
// word. The one in force is underlined with the brush; one that is not to be had
// yet stands on bare plaster inside the red line of the drawing.
Item {
    id: root

    property string key: ""
    property string text: ""
    property real unit: 1
    property bool in_force: false
    property bool painted: true
    property bool main: false
    readonly property int size: Math.round((main ? 26 : 23) * unit)
    property string about: ""
    readonly property bool lit: mouse.containsMouse || activeFocus

    signal chosen

    function choose() {
        if (!root.painted)
            return;
        Design.UiSound.activate();
        root.chosen();
    }

    implicitWidth: words.width
    implicitHeight: 30 * unit
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: root.text
    Accessible.description: root.about
    Accessible.onPressAction: root.choose()
    Keys.onSpacePressed: root.choose()
    Keys.onReturnPressed: root.choose()
    Keys.onEnterPressed: root.choose()

    BorderImage {
        anchors.fill: parent
        anchors.topMargin: -3 * root.unit
        anchors.leftMargin: -15 * root.unit
        anchors.rightMargin: -15 * root.unit
        visible: !root.painted
        source: "qrc:/assets/ui/bare_cell.png"
        border.left: 8
        border.right: 8
        border.top: 8
    }

    Row {
        id: words

        spacing: 6 * root.unit

        Text {
            y: 22.5 * root.unit - baselineOffset
            visible: root.key.length > 0
            text: root.key
            color: root.painted ? "#ffdb8c" : "#a83f26"
            font.family: Design.Typography.family
            font.bold: true
            font.pixelSize: root.size
        }

        Text {
            id: word

            y: 22.5 * root.unit - baselineOffset
            text: root.text
            color: root.painted ? "#f6ecd6" : "#a83f26"
            font.family: Design.Typography.family
            font.bold: true
            font.pixelSize: root.size
        }
    }

    Image {
        x: words.x + word.x - 3 * root.unit
        y: 23.6 * root.unit
        width: word.width + 6 * root.unit
        height: 7 * root.unit
        source: "qrc:/assets/ui/brush_mark.png"
        visible: root.in_force || (root.lit && root.painted)
        opacity: root.in_force ? 1 : 0.55
        mipmap: true
    }

    MouseArea {
        id: mouse

        anchors.fill: parent
        anchors.leftMargin: -8 * root.unit
        anchors.rightMargin: -8 * root.unit
        hoverEnabled: true
        cursorShape: root.painted ? Qt.PointingHandCursor : Qt.ArrowCursor
        onContainsMouseChanged: {
            if (containsMouse)
                Design.UiSound.hover();
        }
        onClicked: root.choose()
    }
}
