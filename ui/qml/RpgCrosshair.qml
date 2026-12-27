import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

RpgPassing {
    id: crosshair
    objectName: "rpgCrosshair"

    required property var hud

    width: hud.scaled(44)
    height: width
    anchors.centerIn: parent
    says: !hud.equipmentOpen && !hud.plantingFlag && (hud.bowStance || !hud.lockedOn)
    goes: Design.Motion.fast

    property real strength: hud.guarding ? 0.44 : 0.96
    readonly property color crossColor: hud.bowStrained ? hud.ember : (hud.bowFullDraw || hud.targetInReach ? hud.bronzeBright : hud.bone)
    readonly property real tickGap: Math.max(hud.scaled(6), hud.bowSpreadPixels)

    Behavior on strength  {
        NumberAnimation {
            duration: Design.Motion.fast
        }
    }

    Rectangle {
        anchors.centerIn: parent
        width: Math.max(5, hud.scaled(hud.bowStance ? 5 : 7))
        height: width
        radius: width / 2
        opacity: crosshair.strength
        color: crosshair.crossColor
        border.color: hud.iron
    }

    Repeater {
        model: hud.bowStance ? 4 : 0

        delegate: Item {
            required property int index

            anchors.fill: parent
            rotation: index * 90
            opacity: crosshair.strength

            Rectangle {
                width: Math.max(3, hud.scaled(4))
                height: hud.scaled(12)
                color: crosshair.crossColor
                border.color: hud.iron
                radius: 1
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.verticalCenter
                anchors.bottomMargin: crosshair.tickGap
            }
        }
    }
}
