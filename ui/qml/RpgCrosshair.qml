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
    // The dot describes the centre ray, independently of draw strength.
    readonly property bool onTarget: hud.bowStance ? hud.status_value("aim_candidate_in_range", false) === true : hud.targetInReach
    readonly property color crossColor: onTarget ? hud.ochre : hud.lime
    property real kick: 0
    function loose() {
        recoil.restart();
    }

    function clear() {
        recoil.stop();
        kick = 0;
    }

    NumberAnimation {
        id: recoil
        target: crosshair
        property: "kick"
        from: hud.scaled(8) * Design.A11y.screenEffectIntensity
        to: 0
        duration: 155
        easing.type: Easing.OutQuad
    }

    readonly property real tickGap: Math.max(hud.scaled(6), hud.bowSpreadPixels)

    Behavior on strength  {
        NumberAnimation {
            duration: Design.Motion.fast
        }
    }

    Rectangle {
        anchors.centerIn: parent
        width: Math.max(5, hud.scaled(hud.bowStance && !crosshair.onTarget ? 5 : 7))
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
                height: Math.max(6, hud.scaled(10))
                color: hud.bowStrained ? hud.ember : crosshair.crossColor
                border.color: hud.iron
                radius: 1
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.verticalCenter
                anchors.bottomMargin: crosshair.tickGap + crosshair.kick
            }
        }
    }
}
