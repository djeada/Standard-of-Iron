import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

// A weapon on the ground close by: what it is, and the key that takes it
// once the commander stands over it.
RpgPassing {
    id: takePrompt
    objectName: "rpgTakePrompt"

    required property var hud
    required property bool suppressed
    required property color tierColor

    // Hold the last weapon through the fade. A change of distance updates
    // the text without invalidating the icon on every poll.
    readonly property var offer: hud.equipment.nearby || ({})
    readonly property bool present: offer.name !== undefined && String(offer.name).length > 0
    says: present ? JSON.stringify(offer) : null
    said: "{}"
    readonly property var nearby: JSON.parse(said)
    readonly property string iconSignature: {
        // QVariantMap and JavaScript enumerate the same icon fields in different orders.
        const icon = nearby.icon || {};
        const ordered = {};
        for (const key of Object.keys(icon).sort())
            ordered[key] = icon[key];
        return JSON.stringify(ordered);
    }
    readonly property var nearbyIcon: JSON.parse(iconSignature)
    readonly property bool inReach: present && nearby.in_reach === true

    width: takeRow.implicitWidth + hud.scaled(28)
    height: takeRow.implicitHeight + hud.scaled(14)
    opacity: present && !suppressed ? (inReach ? 1.0 : 0.78) : 0.0
    goes: Design.Motion.fast

    RpgSlip {
        edgeSize: hud.scaled(2)
        tone: takePrompt.inReach ? takePrompt.tierColor : "transparent"
    }

    Row {
        id: takeRow
        anchors.centerIn: parent
        spacing: hud.scaled(10)

        Design.IronHotkeyLabel {
            pixelSize: hud.fontSize(Design.Typography.label)
            visible: takePrompt.inReach
            anchors.verticalCenter: parent.verticalCenter
            text: hud.key_for("commander.take_weapon")
        }

        WeaponIcon {
            anchors.verticalCenter: parent.verticalCenter
            width: hud.scaled(34)
            height: hud.scaled(34)
            icon: takePrompt.nearbyIcon
        }

        Column {
            anchors.verticalCenter: parent.verticalCenter

            Text {
                text: takePrompt.inReach ? qsTranslate("RpgFpvOverlay", "Take %1").arg(takePrompt.nearby.name) : String(takePrompt.nearby.name)
                color: hud.shade(hud.bone, 0.97)
                font.family: Design.Typography.family
                font.pixelSize: hud.fontSize(Design.Typography.label)
                font.weight: Design.Typography.bold
            }

            Text {
                text: {
                    var parts = [String(takePrompt.nearby.tier_label), String(takePrompt.nearby.family_label)];
                    if (takePrompt.nearby.magic_label !== undefined && String(takePrompt.nearby.magic_label).length > 0)
                        parts.push(String(takePrompt.nearby.magic_label));
                    if (takePrompt.nearby.reserved === true)
                        parts.push(qsTranslate("RpgFpvOverlay", "kept for another side"));
                    else if (!takePrompt.inReach)
                        parts.push(qsTranslate("RpgFpvOverlay", "%1 m away").arg(Number(takePrompt.nearby.distance || 0).toFixed(0)));
                    return parts.join(" \u00b7 ");
                }
                color: takePrompt.tierColor
                font.family: Design.Typography.family
                font.pixelSize: hud.fontSize(Design.Typography.caption)
                font.weight: Design.Typography.bold
            }
        }
    }
}
