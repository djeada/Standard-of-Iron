import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

// What is to be said of the weapon that is picked, beside the wall it hangs on.
Item {
    id: details
    required property var bagPanel
    objectName: "rpgEquipmentDetails"
    readonly property var item: bagPanel.selectedItem
    readonly property color tierColor: item !== null ? bagPanel.tier_color(item.tier) : Design.Theme.rubric
    function reset_scroll() {
        detailScroll.contentY = 0;
    }


    Design.IronDivider {
        vertical: true
        height: parent.height
        x: -bagPanel.s(8)
    }

    Text {
        visible: details.item === null
        anchors.centerIn: parent
        width: parent.width - bagPanel.s(40)
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
        text: qsTranslate("RpgEquipmentPanel", "Pick a weapon to see what it does.")
        color: Design.Theme.inkMuted
        font.family: Design.Typography.family
        font.pixelSize: bagPanel.fs(Design.Typography.body)
    }

    Flickable {
        id: detailScroll
        objectName: "rpgEquipmentDetailScroll"
        visible: details.item !== null
        anchors.fill: parent
        anchors.margins: bagPanel.s(14)
        anchors.bottomMargin: actions.height + bagPanel.s(22)
        contentHeight: detailColumn.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds

        Column {
            id: detailColumn
            width: detailScroll.width
            spacing: bagPanel.s(8)

            Item {
                width: parent.width
                height: bagPanel.s(92)

                WeaponIcon {
                    id: bigIcon
                    objectName: "rpgEquipmentDetailIcon"
                    anchors.centerIn: parent
                    width: bagPanel.s(92)
                    height: bagPanel.s(92)
                    icon: details.item !== null ? details.item.icon : ({})
                }
            }

            Text {
                objectName: "rpgEquipmentDetailName"
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                maximumLineCount: 3
                elide: Text.ElideRight
                text: details.item !== null ? details.item.name : ""
                color: Design.Theme.ink
                font.family: Design.Typography.titleFamily
                font.pixelSize: bagPanel.fs(Design.Typography.subheading)
                font.weight: Design.Typography.bold
                font.capitalization: Font.AllUppercase
                font.hintingPreference: Design.Typography.titleHinting
                font.kerning: true
            }

            Flow {
                width: parent.width
                spacing: bagPanel.s(6)
                layoutDirection: Qt.LeftToRight

                Repeater {
                    model: details.item === null ? [] : [{
                            "text": details.item.tier_label,
                            "color": details.tierColor
                        }, {
                            "text": details.item.family_label,
                            "color": Design.Theme.ink
                        }].concat(String(details.item.magic_label).length > 0 ? [{
                                "text": details.item.magic_label,
                                "color": bagPanel.painted(details.item.magic_color)
                            }] : []).concat([{
                                "text": details.item.equipped ? qsTranslate("RpgEquipmentPanel", "In hand") : qsTranslate("RpgEquipmentPanel", "In pack"),
                                "color": details.item.equipped ? Design.Theme.rubric : Design.Theme.inkMuted
                            }])

                    Design.IronBadge {
                        text: String(modelData.text)
                        tone: modelData.color
                        pixelSize: bagPanel.fs(Design.Typography.caption)
                    }
                }
            }

            Text {
                objectName: "rpgEquipmentMastery"
                visible: text.length > 0
                width: parent.width
                wrapMode: Text.WordWrap
                text: details.item !== null && details.item.mastery ? details.item.mastery : ""
                color: details.item !== null && details.item.favoured === true ? Design.Theme.success : Design.Theme.inkMuted
                font.family: Design.Typography.family
                font.pixelSize: bagPanel.fs(Design.Typography.caption)
                font.weight: Design.Typography.bold
            }

            Text {
                visible: details.item !== null && details.item.compared === true
                width: parent.width
                wrapMode: Text.WordWrap
                text: qsTranslate("RpgEquipmentPanel", "Compared with the weapon in hand")
                color: Design.Theme.inkMuted
                font.family: Design.Typography.family
                font.pixelSize: bagPanel.fs(Design.Typography.caption)
                font.italic: true
            }

            Repeater {
                objectName: "rpgEquipmentStats"
                model: details.item !== null ? details.item.stats : []

                Item {
                    objectName: "rpgEquipmentStat_" + modelData.key
                    width: detailColumn.width
                    height: bagPanel.s(31)

                    Text {
                        id: statLabel
                        anchors.left: parent.left
                        anchors.top: parent.top
                        text: modelData.label
                        color: Design.Theme.inkMuted
                        font.family: Design.Typography.family
                        font.pixelSize: bagPanel.fs(Design.Typography.caption)
                    }

                    Text {
                        id: statDelta
                        anchors.right: parent.right
                        anchors.top: parent.top
                        visible: String(modelData.delta).length > 0
                        text: (modelData.trend > 0 ? "▲ " : (modelData.trend < 0 ? "▼ " : "")) + modelData.delta
                        color: modelData.trend > 0 ? Design.Theme.success : (modelData.trend < 0 ? Design.Theme.danger : Design.Theme.inkMuted)
                        font.family: Design.Typography.family
                        font.pixelSize: bagPanel.fs(Design.Typography.caption)
                        font.weight: Design.Typography.bold
                    }

                    Text {
                        anchors.right: statDelta.visible ? statDelta.left : parent.right
                        anchors.rightMargin: statDelta.visible ? bagPanel.s(8) : 0
                        anchors.top: parent.top
                        text: modelData.value
                        color: Design.Theme.ink
                        font.family: Design.Typography.family
                        font.pixelSize: bagPanel.fs(Design.Typography.label)
                        font.weight: Design.Typography.bold
                    }

                    Design.IronProgressBar {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: bagPanel.s(2)
                        height: Math.max(3, bagPanel.s(4))
                        value: Math.max(0.04, Number(modelData.bar))
                        fillColor: modelData.trend > 0 ? Design.Theme.success : modelData.trend < 0 ? Design.Theme.danger : Design.Theme.inkMuted
                    }
                }
            }

            Text {
                width: parent.width
                visible: text.length > 0
                wrapMode: Text.WordWrap
                text: details.item !== null ? details.item.magic_text : ""
                color: details.item !== null && String(details.item.magic_color).length > 0 ? bagPanel.painted(details.item.magic_color) : Design.Theme.ink
                font.family: Design.Typography.family
                font.pixelSize: bagPanel.fs(Design.Typography.caption)
                font.weight: Design.Typography.bold
            }

            Text {
                width: parent.width
                wrapMode: Text.WordWrap
                text: details.item !== null ? details.item.description : ""
                visible: text.length > 0
                color: Design.Theme.inkMuted
                font.family: Design.Typography.displayFamily
                font.pixelSize: bagPanel.fs(Design.Typography.caption)
                font.italic: true
            }
        }
    }

    // More below: a thin line shows where the view sits.
    Rectangle {
        objectName: "rpgEquipmentDetailScrollbar"
        visible: detailScroll.visible && detailScroll.contentHeight > detailScroll.height + 2
        x: detailScroll.x + detailScroll.width + bagPanel.s(5)
        y: detailScroll.y + detailScroll.visibleArea.yPosition * detailScroll.height
        width: bagPanel.s(3)
        height: Math.max(bagPanel.s(18), detailScroll.visibleArea.heightRatio * detailScroll.height)
        color: Design.Theme.line
    }

    Row {
        id: actions
        visible: details.item !== null
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: bagPanel.s(14)
        height: bagPanel.s(40)
        spacing: bagPanel.s(10)

        Order {
            objectName: "rpgEquipmentEquip"
            blocked: details.item === null || details.item.equipped === true
            tone: "primary"
            width: blocked ? actions.width : (actions.width - actions.spacing) * 0.62
            text: blocked ? qsTranslate("RpgEquipmentPanel", "IN HAND") : qsTranslate("RpgEquipmentPanel", "EQUIP")
            onClicked: bagPanel.try_equip(details.item)
        }

        Order {
            objectName: "rpgEquipmentDrop"
            visible: details.item !== null && details.item.equipped !== true
            tone: "destructive"
            width: (actions.width - actions.spacing) * 0.38
            text: qsTranslate("RpgEquipmentPanel", "DROP")
            onClicked: bagPanel.try_drop(details.item)
        }
    }

    component Order: Design.IronButton {
        height: parent.height
        focusPolicy: Qt.NoFocus
        uiSound: "none"
    }
}
