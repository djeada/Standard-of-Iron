import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

Column {
    id: handsColumn
    required property var bagPanel
    required property real available
    objectName: "rpgEquipmentHands"
    spacing: bagPanel.s(12)
    readonly property real slotHeight: Math.min(bagPanel.s(150), (available - handsTitle.height - 2 * spacing) / 2)

    Text {
        id: handsTitle
        text: qsTranslate("RpgEquipmentPanel", "IN HAND")
        color: bagPanel.alpha(bagPanel.bone, 0.7)
        font.family: Design.Typography.family
        font.pixelSize: bagPanel.fs(Design.Typography.label)
        font.weight: Design.Typography.bold
    }

    Repeater {
        model: bagPanel.hands

        Item {
            id: handCard
            objectName: "rpgEquipmentHand_" + modelData.slot
            readonly property var item: modelData.filled ? modelData.item : null
            readonly property bool selected: item !== null && item.key === bagPanel.selectedKey
            readonly property color tierColor: item !== null ? bagPanel.tier_color(item.tier) : bagPanel.alpha(bagPanel.bone, 0.3)

            width: handsColumn.width
            height: handsColumn.slotHeight

            RpgWeaponSlot {
                scaled: bagPanel.s
                filled: handCard.item !== null
                selected: handCard.selected
                hovered: handArea.containsMouse
                grade: handCard.tierColor
            }

            RpgMagicGlow {
                panel: bagPanel
                anchors.centerIn: handIcon
                width: handIcon.width * 0.8
                magic: handCard.item !== null ? String(handCard.item.magic_color) : ""
            }

            WeaponIcon {
                id: handIcon
                anchors.left: parent.left
                anchors.leftMargin: bagPanel.s(8)
                anchors.verticalCenter: parent.verticalCenter
                width: Math.min(bagPanel.s(118), parent.width * 0.4, parent.height * 0.8)
                height: width
                icon: handCard.item !== null ? handCard.item.icon : ({
                        "kind": modelData.slot === "ranged" ? "bow" : "sword"
                    })
                dimmed: handCard.item === null
            }

            Column {
                anchors.left: handIcon.right
                anchors.leftMargin: bagPanel.s(6)
                anchors.right: parent.right
                anchors.rightMargin: bagPanel.s(10)
                anchors.verticalCenter: parent.verticalCenter
                spacing: bagPanel.s(4)

                Text {
                    width: parent.width
                    elide: Text.ElideRight
                    text: String(modelData.slot_label)
                    color: bagPanel.alpha(bagPanel.bone, 0.55)
                    font.family: Design.Typography.family
                    font.pixelSize: bagPanel.fs(Design.Typography.eyebrow)
                }

                Text {
                    width: parent.width
                    text: handCard.item !== null ? handCard.item.name : (modelData.usable ? qsTranslate("RpgEquipmentPanel", "Empty") : qsTranslate("RpgEquipmentPanel", "Not carried"))
                    color: handCard.item !== null ? bagPanel.bone : bagPanel.alpha(bagPanel.bone, 0.45)
                    wrapMode: Text.WordWrap
                    maximumLineCount: handsColumn.slotHeight < bagPanel.s(120) ? 2 : 3
                    elide: Text.ElideRight
                    font.family: Design.Typography.family
                    font.pixelSize: bagPanel.fs(Design.Typography.label)
                    font.weight: Design.Typography.bold
                }

                Text {
                    visible: handCard.item !== null && handsColumn.slotHeight >= bagPanel.s(120)
                    width: parent.width
                    elide: Text.ElideRight
                    text: handCard.item !== null ? [handCard.item.tier_label, handCard.item.magic_label].filter(part => String(part).length > 0).join(", ") : ""
                    color: handCard.tierColor
                    font.family: Design.Typography.family
                    font.pixelSize: bagPanel.fs(Design.Typography.caption)
                    font.weight: Design.Typography.bold
                }

                Text {
                    visible: handCard.item === null && !modelData.usable && handsColumn.slotHeight >= bagPanel.s(140) && !bagPanel.narrow
                    width: parent.width
                    wrapMode: Text.WordWrap
                    text: qsTranslate("RpgEquipmentPanel", "This commander fights without a bow.")
                    color: bagPanel.alpha(bagPanel.bone, 0.45)
                    font.family: Design.Typography.family
                    font.pixelSize: bagPanel.fs(Design.Typography.caption)
                }
            }

            MouseArea {
                id: handArea
                anchors.fill: parent
                hoverEnabled: true
                enabled: handCard.item !== null
                cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                onClicked: bagPanel.select(handCard.item.key)
            }
        }
    }

    Text {
        width: handsColumn.width
        visible: handsTitle.height + 2 * handsColumn.slotHeight + 3 * handsColumn.spacing + implicitHeight <= handsColumn.available
        wrapMode: Text.WordWrap
        text: qsTranslate("RpgEquipmentPanel", "A commander always holds a weapon: taking one from the pack puts the one in hand in its place.")
        color: bagPanel.alpha(bagPanel.bone, 0.45)
        font.family: Design.Typography.family
        font.pixelSize: bagPanel.fs(Design.Typography.caption)
    }
}
