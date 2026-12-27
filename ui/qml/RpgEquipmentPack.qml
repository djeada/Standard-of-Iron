import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

Item {
    id: packArea
    required property var bagPanel
    readonly property alias columns: packGrid.columns

    function reveal(index) {
        packGrid.positionViewAtIndex(index, GridView.Contain);
    }

    Text {
        id: packTitle
        text: qsTranslate("RpgEquipmentPanel", "PACK")
        color: bagPanel.alpha(bagPanel.bone, 0.7)
        font.family: Design.Typography.family
        font.pixelSize: bagPanel.fs(Design.Typography.label)
        font.weight: Design.Typography.bold
    }

    GridView {
        id: packGrid
        objectName: "rpgEquipmentPack"
        anchors.top: packTitle.bottom
        anchors.topMargin: bagPanel.s(8)
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        readonly property int columns: Math.max(1, Math.floor(width / bagPanel.s(128)))
        cellWidth: Math.floor(width / columns)
        // Shrunk a little when that shows every slot without scrolling.
        readonly property int fittedHeight: Math.floor(height / Math.max(1, Math.ceil(count / columns)))
        cellHeight: fittedHeight >= bagPanel.s(136) ? Math.min(bagPanel.s(156), fittedHeight) : bagPanel.s(156)
        model: Math.max(bagPanel.capacity, bagPanel.bag.length)

        delegate: Item {
            width: packGrid.cellWidth
            height: packGrid.cellHeight
            readonly property var item: index < bagPanel.bag.length ? bagPanel.bag[index] : null

            Item {
                id: card
                objectName: item !== null ? "rpgEquipmentCard_" + index : "rpgEquipmentEmpty_" + index
                readonly property bool selected: parent.item !== null && parent.item.key === bagPanel.selectedKey
                readonly property color tierColor: parent.item !== null ? bagPanel.tier_color(parent.item.tier) : bagPanel.alpha(bagPanel.bone, 0.2)

                anchors.fill: parent
                anchors.margins: bagPanel.s(4)

                RpgWeaponSlot {
                    scaled: bagPanel.s
                    filled: card.parent.item !== null
                    selected: card.selected
                    hovered: cardArea.containsMouse
                    grade: card.tierColor
                }

                RpgMagicGlow {
                    panel: bagPanel
                    anchors.centerIn: cardIcon
                    width: cardIcon.width * 0.78
                    magic: card.parent.item !== null ? String(card.parent.item.magic_color) : ""
                }

                WeaponIcon {
                    id: cardIcon
                    visible: card.parent.item !== null
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.top: parent.top
                    anchors.topMargin: bagPanel.s(8)
                    width: Math.min(parent.width - bagPanel.s(16), bagPanel.s(86))
                    height: width
                    icon: card.parent.item !== null ? card.parent.item.icon : ({})
                }

                Text {
                    visible: card.parent.item !== null
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    anchors.margins: bagPanel.s(6)
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                    text: card.parent.item !== null ? card.parent.item.name : ""
                    color: bagPanel.bone
                    font.family: Design.Typography.family
                    font.pixelSize: bagPanel.fs(Design.Typography.eyebrow)
                    font.weight: Design.Typography.bold
                }

                // New since the pack was last opened.
                Design.IronBadge {
                    objectName: "rpgEquipmentNewBadge"
                    visible: card.parent.item !== null && card.parent.item.is_new === true
                    anchors.top: parent.top
                    anchors.right: parent.right
                    anchors.margins: bagPanel.s(6)
                    text: qsTranslate("RpgEquipmentPanel", "NEW")
                    tone: bagPanel.bronzeBright
                    pixelSize: Math.max(Design.Typography.minimumSize, bagPanel.fs(Design.Typography.eyebrow) - 1)
                }

                // The magic's colour as a gem in the corner.
                Rectangle {
                    visible: card.parent.item !== null && String(card.parent.item.magic_color).length > 0
                    anchors.top: parent.top
                    anchors.left: parent.left
                    anchors.margins: bagPanel.s(8)
                    width: bagPanel.s(12)
                    height: bagPanel.s(12)
                    rotation: 45
                    color: visible ? Qt.color(card.parent.item.magic_color) : "transparent"
                    border.width: 1
                    border.color: bagPanel.plate
                }

                MouseArea {
                    id: cardArea
                    anchors.fill: parent
                    hoverEnabled: true
                    enabled: card.parent.item !== null
                    cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    onClicked: function (mouse) {
                        if (mouse.button === Qt.RightButton)
                            bagPanel.try_drop(card.parent.item);
                        else
                            bagPanel.select(card.parent.item.key);
                    }
                    onDoubleClicked: function (mouse) {
                        if (mouse.button !== Qt.LeftButton)
                            return;
                        bagPanel.select(card.parent.item.key);
                        bagPanel.try_equip(card.parent.item);
                    }
                }

                Item {
                    objectName: "rpgEquipmentCardDrop"
                    visible: card.parent.item !== null && (card.selected || cardArea.containsMouse || cardDropArea.containsMouse)
                    anchors.top: parent.top
                    anchors.right: parent.right
                    anchors.margins: bagPanel.s(6)
                    anchors.topMargin: bagPanel.s(28)
                    width: bagPanel.s(22)
                    height: bagPanel.s(22)

                    Design.IronPlate {
                        anchors.fill: parent
                        fill: cardDropArea.containsMouse ? Qt.darker(Design.Theme.danger, 1.8) : Qt.lighter(Design.Theme.panelIron, 1.16)
                        chamfer: bagPanel.s(3)
                    }

                    Text {
                        anchors.centerIn: parent
                        text: "✕"
                        color: bagPanel.bone
                        font.pixelSize: bagPanel.fs(Design.Typography.caption)
                        font.weight: Design.Typography.bold
                    }

                    MouseArea {
                        id: cardDropArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: bagPanel.try_drop(card.parent.item)
                    }
                }
            }
        }
    }

    Text {
        objectName: "rpgEquipmentEmptyPack"
        visible: bagPanel.bag.length === 0
        anchors.centerIn: packGrid
        width: packGrid.width * 0.8
        height: Math.min(implicitHeight, packGrid.height - bagPanel.s(28))
        elide: Text.ElideRight
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
        text: qsTranslate("RpgEquipmentPanel", "The pack is empty. Fallen commanders leave their weapons where they fall, and broken shrines give up what they guarded.")
        color: bagPanel.alpha(bagPanel.bone, 0.75)
        font.family: Design.Typography.family
        font.pixelSize: bagPanel.fs(Design.Typography.body)

        Design.IronPlate {
            z: -1
            anchors.fill: parent
            anchors.margins: -bagPanel.s(14)
            chamfer: bagPanel.s(6)
        }
    }
}
