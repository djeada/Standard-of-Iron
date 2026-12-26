import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

// Enchanted steel glows through the plate it lies on.
Rectangle {
    required property var panel
    property string magic: ""

    visible: magic.length > 0
    height: width
    radius: width / 2
    color: visible ? panel.alpha(Qt.color(magic), 0.12 + 0.06 * (panel.host ? panel.host.slowPulse : 0)) : "transparent"
}
