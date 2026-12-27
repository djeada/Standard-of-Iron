import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

RpgPassing {
    id: comboIndicator
    objectName: "rpgComboIndicator"

    required property var hud

    function combo_move(name) {
        switch (name) {
        case "cut":
            return qsTranslate("RpgFpvOverlay", "Cut");
        case "thrust":
            return qsTranslate("RpgFpvOverlay", "Thrust");
        case "sweep":
            return qsTranslate("RpgFpvOverlay", "Sweep");
        case "launch":
            return qsTranslate("RpgFpvOverlay", "Launch");
        case "air":
            return qsTranslate("RpgFpvOverlay", "Air strike");
        case "dive":
            return qsTranslate("RpgFpvOverlay", "Dive");
        case "finish":
            return qsTranslate("RpgFpvOverlay", "Finish");
        default:
            return "";
        }
    }

    says: Number(hud.status_value("combo_step", 0)) > 0 && !hud.bowStance && !hud.equipmentOpen ? {
        "step": Number(hud.status_value("combo_step", 0)),
        "finisher": hud.status_value("finisher_ready", false) === true,
        "remaining": Math.min(1, Math.max(0, Number(hud.status_value("combo_remaining", 0)))),
        "moves": [hud.status_value("combo_light", ""), hud.status_value("combo_heavy", ""), hud.status_value("combo_jump", ""), hud.status_value("combo_special", "")]
    } : null
    readonly property int step: said.step || 0
    readonly property real remaining: said.remaining || 0
    readonly property var moves: said.moves || ["", "", "", ""]
    // A warning takes the place of the offer.
    readonly property bool offered: !hud.guardBroken && !hud.unblockable && !hud.punishActive
    // The blow has landed and its follow-ups are open. Until then they are only announced.
    readonly property bool open: offered && remaining > 0
    readonly property real inset: hud.scaled(16)

    width: Math.min(hud.width - inset * 2, options.implicitWidth + inset * 2)
    height: Math.max(hud.scaled(36), options.implicitHeight + hud.scaled(10))

    RpgSlip {
        edgeSize: hud.scaled(2)
        tone: comboIndicator.said.finisher ? hud.bronzeBright : "transparent"
    }

    Row {
        id: options
        anchors.centerIn: parent
        spacing: hud.scaled(15)
        scale: Math.min(1, (comboIndicator.width - 2 * comboIndicator.inset) / Math.max(1, implicitWidth))

        Row {
            height: hud.scaled(20)
            anchors.verticalCenter: parent ? parent.verticalCenter : undefined
            spacing: hud.scaled(7)

            Repeater {
                model: 4
                delegate: Rectangle {
                    required property int index
                    readonly property bool lit: index < comboIndicator.step
                    width: hud.scaled(index === 3 ? 10 : 8)
                    height: width
                    anchors.verticalCenter: parent ? parent.verticalCenter : undefined
                    rotation: 45
                    radius: 1
                    color: lit ? hud.bronzeBright : hud.shade(hud.bone, 0.18)
                    border.color: lit ? hud.bone : hud.shade(hud.bone, 0.5)
                    antialiasing: true

                    Behavior on color  {
                        ColorAnimation {
                            duration: Design.Motion.fast
                        }
                    }
                }
            }
        }

        Repeater {
            model: 4
            delegate: Row {
                required property int index
                readonly property string move: comboIndicator.moves[index]
                readonly property string action: ["commander.primary_action", "commander.heavy_action", "commander.jump", "commander.special_action"][index]
                readonly property bool both: index === 0 && move === comboIndicator.moves[1]
                readonly property bool repeatMove: index % 2 === 1 && (move === comboIndicator.moves[0] || (index === 3 && move === comboIndicator.moves[1]))
                readonly property string shortcut: both ? hud.combo_key(action) + " / " + hud.combo_key("commander.heavy_action") : hud.combo_key(action)
                objectName: "rpgComboChoice" + index
                visible: comboIndicator.offered && move !== "" && !repeatMove
                opacity: comboIndicator.open ? 1 : 0.45
                anchors.verticalCenter: parent ? parent.verticalCenter : undefined
                spacing: hud.scaled(6)

                Behavior on opacity  {
                    NumberAnimation {
                        duration: Design.Motion.fast
                    }
                }

                Design.IronHotkeyLabel {
                    pixelSize: hud.fontSize(Design.Typography.label)
                    anchors.verticalCenter: parent.verticalCenter
                    text: parent.shortcut
                }

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: comboIndicator.combo_move(parent.move)
                    color: hud.bone
                    font.family: Design.Typography.family
                    font.pixelSize: hud.fontSize(Design.Typography.label)
                    font.weight: Design.Typography.bold
                }
            }
        }
    }

    Rectangle {
        objectName: "rpgComboWindow"
        visible: comboIndicator.open
        anchors.bottom: parent.bottom
        anchors.horizontalCenter: parent.horizontalCenter
        width: parent.width * comboIndicator.remaining
        height: Math.max(2, hud.scaled(3))
        color: hud.bronzeBright
    }
}
