import QtQuick 2.15
import ".." as Design

Rectangle {
    id: root

    property bool raised: false
    property string accessibleName: ""
    property bool shieldsBackground: true
    property bool shieldsWheel: true

    property bool translucent: false
    property bool castsShadow: true
    property int contentPadding: Design.Metrics.panelPadding
    default property alias content: contentHost.data

    // A raised panel is a heavier plate than a plain one. The
    // Rectangle itself draws nothing: the plate does, so the corners are cut
    // and the edge is a bevel rather than a line.
    property color plateColor: raised ? Qt.lighter(Design.Theme.panelIron, 1.1) : Design.Theme.panelIron
    property var chamfer: raised ? Design.Metrics.chamferLarge : Design.Metrics.chamferMedium
    property bool rivets: false
    // A sheet of parchment instead of a plate, for what is told to the player during a
    // battle. What lies on it writes in ink (Theme.on_paper, Theme.written).
    property bool paper: Design.Theme.on_paper(parent)
    // A state colour painted round the inside of the plate (danger, a nation).
    property color markColor: "transparent"
    // A panel can stand bare (letters straight on whatever is behind it) and
    // take its plate only when it has something to say, like the order banner.
    property bool plated: true
    // Painted once and shown as a picture until something in it changes. For the
    // panels that stand over a battle all the time; see IronStill.
    property bool still: false

    color: "transparent"
    border.width: 0
    radius: 0
    opacity: 1
    Accessible.name: accessibleName

    Design.IronStill {
        anchors.fill: parent
        active: root.still
        reach: shadow.visible ? Math.ceil(shadow.spread + shadow.lift) : 0

        Design.IronShadow {
            id: shadow

            chamfer: root.chamfer
            strength: root.castsShadow && root.plated ? (root.raised ? 1 : 0.72) : 0
        }

        Design.IronPlate {
            anchors.fill: parent
            visible: root.plated && !root.paper
            fill: root.plateColor
            fillOpacity: root.translucent ? 0.94 : 1
            chamfer: root.chamfer
            rivets: root.rivets
            edge: root.markColor
            edgeWidth: root.markColor.a > 0 ? Design.Metrics.borderFocus : 0
        }

        Loader {
            anchors.fill: parent
            active: root.plated && root.paper

            sourceComponent: Design.IronParchment {
            }
        }

        MouseArea {
            id: backgroundShield

            anchors.fill: parent
            enabled: root.shieldsBackground
            visible: enabled
            acceptedButtons: Qt.AllButtons
            hoverEnabled: enabled
            onWheel: function (wheel) {
                wheel.accepted = root.shieldsWheel;
            }
        }

        Item {
            id: contentHost

            anchors.fill: parent
            anchors.margins: root.contentPadding
        }
    }
}
