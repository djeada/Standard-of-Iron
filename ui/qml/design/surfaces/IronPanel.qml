import QtQuick 2.15
import ".." as Design


// A slip of parchment for what is told to the player, and the guard that keeps what is
// done on it from reaching the battle beneath.
Item {
    id: root

    property string accessibleName: ""
    property bool shieldsBackground: true
    property bool shieldsWheel: true

    property bool castsShadow: true
    property int contentPadding: Design.Metrics.panelPadding
    default property alias content: contentHost.data

    // A panel can stand bare (letters straight on whatever is behind it) and
    // take its slip only when it has something to say, like the order banner.
    property bool plated: true
    // Painted once and shown as a picture until something in it changes. For the
    // panels that stand over a battle all the time; see IronStill.
    property bool still: false

    Accessible.name: accessibleName

    Design.IronStill {
        anchors.fill: parent
        active: root.still
        reach: shadow.visible ? Math.ceil(shadow.spread + shadow.lift) : 0

        Design.IronShadow {
            id: shadow

            strength: root.castsShadow && root.plated ? 1 : 0
        }

        Loader {
            anchors.fill: parent
            active: root.plated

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
