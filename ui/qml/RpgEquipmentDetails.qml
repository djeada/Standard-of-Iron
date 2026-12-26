import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

Design.IronWell {
    id: details
    required property var bagPanel
    objectName: "rpgEquipmentDetails"
    readonly property var item: bagPanel.selectedItem
    readonly property color tierColor: item !== null ? bagPanel.tier_color(item.tier) : bagPanel.bronze
    function reset_scroll() {
        detailScroll.contentY = 0;
    }

    chamfer: bagPanel.s(8)

    Text {
        visible: details.item === null
        anchors.centerIn: parent
        width: parent.width - bagPanel.s(40)
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
        text: qsTranslate("RpgEquipmentPanel", "Pick a weapon to see what it does.")
        color: bagPanel.alpha(bagPanel.bone, 0.5)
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

                RpgMagicGlow {
                    panel: bagPanel
                    anchors.centerIn: bigIcon
                    width: bigIcon.width * 0.85
                    magic: details.item !== null ? String(details.item.magic_color) : ""
                }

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
                color: bagPanel.bone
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
                            "color": bagPanel.bone
                        }].concat(String(details.item.magic_label).length > 0 ? [{
                                "text": details.item.magic_label,
                                "color": Qt.color(details.item.magic_color)
                            }] : []).concat([{
                                "text": details.item.equipped ? qsTranslate("RpgEquipmentPanel", "In hand") : qsTranslate("RpgEquipmentPanel", "In pack"),
                                "color": details.item.equipped ? bagPanel.bronzeBright : bagPanel.alpha(bagPanel.bone, 0.7)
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
                color: details.item !== null && details.item.favoured === true ? Design.Theme.success : bagPanel.alpha(bagPanel.bone, 0.68)
                font.family: Design.Typography.family
                font.pixelSize: bagPanel.fs(Design.Typography.caption)
                font.weight: Design.Typography.bold
            }

            Text {
                visible: details.item !== null && details.item.compared === true
                width: parent.width
                wrapMode: Text.WordWrap
                text: qsTranslate("RpgEquipmentPanel", "Compared with the weapon in hand")
                color: bagPanel.alpha(bagPanel.bone, 0.5)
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
                        color: bagPanel.alpha(bagPanel.bone, 0.78)
                        font.family: Design.Typography.family
                        font.pixelSize: bagPanel.fs(Design.Typography.caption)
                    }

                    Text {
                        id: statDelta
                        anchors.right: parent.right
                        anchors.top: parent.top
                        visible: String(modelData.delta).length > 0
                        text: (modelData.trend > 0 ? "▲ " : (modelData.trend < 0 ? "▼ " : "")) + modelData.delta
                        color: modelData.trend > 0 ? Design.Theme.success : (modelData.trend < 0 ? Design.Theme.danger : bagPanel.alpha(bagPanel.bone, 0.6))
                        font.family: Design.Typography.family
                        font.pixelSize: bagPanel.fs(Design.Typography.caption)
                        font.weight: Design.Typography.bold
                    }

                    Text {
                        anchors.right: statDelta.visible ? statDelta.left : parent.right
                        anchors.rightMargin: statDelta.visible ? bagPanel.s(8) : 0
                        anchors.top: parent.top
                        text: modelData.value
                        color: bagPanel.bone
                        font.family: Design.Typography.family
                        font.pixelSize: bagPanel.fs(Design.Typography.label)
                        font.weight: Design.Typography.bold
                    }

                    RpgMeter {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: bagPanel.s(2)
                        height: Math.max(6, bagPanel.s(7))
                        value: Math.max(0.04, Number(modelData.bar))
                        fillColor: modelData.trend > 0 ? Design.Theme.success : (modelData.trend < 0 ? Design.Theme.danger : details.tierColor)
                        crest: false
                    }
                }
            }

            Design.IronPlate {
                visible: details.item !== null && String(details.item.magic_text).length > 0
                width: parent.width
                height: magicText.implicitHeight + bagPanel.s(16)
                fill: visible ? Qt.tint(Design.Theme.panelIron, bagPanel.alpha(Qt.color(details.item.magic_color), 0.14)) : Design.Theme.panelIron
                chamfer: bagPanel.s(4)

                Text {
                    id: magicText
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.margins: bagPanel.s(8)
                    wrapMode: Text.WordWrap
                    text: details.item !== null ? details.item.magic_text : ""
                    color: details.item !== null && String(details.item.magic_color).length > 0 ? Qt.lighter(Qt.color(details.item.magic_color), 1.25) : bagPanel.bone
                    font.family: Design.Typography.family
                    font.pixelSize: bagPanel.fs(Design.Typography.caption)
                    font.weight: Design.Typography.bold
                }
            }

            Text {
                width: parent.width
                wrapMode: Text.WordWrap
                text: details.item !== null ? details.item.description : ""
                visible: text.length > 0
                color: bagPanel.alpha(bagPanel.bone, 0.68)
                font.family: Design.Typography.displayFamily
                font.pixelSize: bagPanel.fs(Design.Typography.caption)
                font.italic: true
            }
        }
    }

    // More below: the last lines fade out and a thin bar shows where the
    // view sits, so a long weapon's text is not mistaken for cut off.
    Rectangle {
        visible: detailScroll.visible && detailScroll.contentY + detailScroll.height < detailScroll.contentHeight - 2
        anchors.left: detailScroll.left
        anchors.right: detailScroll.right
        anchors.bottom: detailScroll.bottom
        height: bagPanel.s(28)
        gradient: Gradient {
            GradientStop {
                position: 0.0
                color: "transparent"
            }
            GradientStop {
                position: 1.0
                color: Qt.rgba(bagPanel.plate.r, bagPanel.plate.g, bagPanel.plate.b, 0.92)
            }
        }
    }

    Rectangle {
        objectName: "rpgEquipmentDetailScrollbar"
        visible: detailScroll.visible && detailScroll.contentHeight > detailScroll.height + 2
        x: detailScroll.x + detailScroll.width + bagPanel.s(5)
        y: detailScroll.y + detailScroll.visibleArea.yPosition * detailScroll.height
        width: bagPanel.s(3)
        height: Math.max(bagPanel.s(18), detailScroll.visibleArea.heightRatio * detailScroll.height)
        color: Design.Theme.borderStrong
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

        OrderButton {
            objectName: "rpgEquipmentEquip"
            blocked: details.item === null || details.item.equipped === true
            width: blocked ? actions.width : (actions.width - actions.spacing) * 0.62
            caption: blocked ? qsTranslate("RpgEquipmentPanel", "IN HAND") : qsTranslate("RpgEquipmentPanel", "EQUIP")
            readonly property color order: Qt.darker(Design.Theme.selection, Design.Theme.highContrast ? 2.4 : 1.25)
            background: containsMouse && !pressed ? Qt.lighter(order, 1.22) : order
            ink: bagPanel.bronzeBright
            onClicked: bagPanel.try_equip(details.item)
        }

        OrderButton {
            objectName: "rpgEquipmentDrop"
            visible: details.item !== null && details.item.equipped !== true
            width: (actions.width - actions.spacing) * 0.38
            caption: qsTranslate("RpgEquipmentPanel", "DROP")
            background: containsMouse ? Qt.darker(Design.Theme.danger, 3.2) : Qt.lighter(Design.Theme.panelIron, 1.16)
            ink: containsMouse ? Qt.lighter(Design.Theme.danger, 1.8) : bagPanel.bone
            onClicked: bagPanel.try_drop(details.item)
        }
    }

    component OrderButton: MouseArea {
        id: button

        required property string caption
        required property color background
        required property color ink
        property bool blocked: false

        height: parent.height
        hoverEnabled: true
        cursorShape: blocked ? Qt.ForbiddenCursor : Qt.PointingHandCursor

        Design.IronPlate {
            anchors.fill: parent
            fill: button.blocked ? Design.Theme.surfaceDisabled : button.background
            bevel: button.blocked ? 0.4 : 1
            recessed: button.pressed && !button.blocked
            chamfer: bagPanel.s(4)
        }

        Text {
            anchors.centerIn: parent
            text: button.caption
            color: button.blocked ? bagPanel.alpha(bagPanel.bone, 0.45) : button.ink
            font.family: Design.Typography.displayFamily
            font.pixelSize: bagPanel.fs(Design.Typography.label)
            font.weight: Design.Typography.bold
        }
    }
}
