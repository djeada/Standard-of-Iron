import QtQuick 2.15
import QtQuick.Controls 2.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design
import StandardOfIron.Core 1.0

Rectangle {
    id: card

    required property var panel
    required property var builder_prod
    required property var spec
    property int cardWidth: 150
    property string hotkey_text: ""

    readonly property bool compact: cardWidth < Design.A11y.scaled(110)
    readonly property bool compactHeight: panel !== null && panel.height > 0 && panel.height < Design.A11y.scaled(205)
    readonly property string item_type: spec.item_type

    property var construction_info: panel ? panel.get_construction_info(item_type) : ({})
    property var card_state: panel ? panel.construction_card_state(builder_prod, construction_info, item_type) : ({
            "enabled": false,
            "reason": ""
        })
    property bool is_enabled: card_state.enabled
    property bool is_hovered: cardMouseArea.containsMouse

    function tooltip_text() {
        if (!panel)
            return "";
        if (!card.is_enabled)
            return card.card_state.reason;
        var description = spec.description;
        var crewRequired = card.construction_info.crew_required || 0;
        if (crewRequired > 0)
            description += "\n" + qsTr("%1 builders join the crew when construction finishes.").arg(crewRequired);
        return spec.tooltip.arg(description).arg(panel.format_cost_summary(0, card.construction_info.resource_costs || {}, qsTr("reserve"))).arg((card.construction_info.build_time || spec.default_build_time).toFixed(0));
    }

    objectName: "constructionCard_" + item_type
    width: cardWidth
    implicitHeight: Math.max(Design.A11y.scaled(card.compactHeight ? 70 : 84), cardContent.implicitHeight + Design.Metrics.space4 * 2)
    height: implicitHeight
    color: "transparent"
    opacity: is_enabled ? 1 : 0.65

    Design.IronRowFace {
        anchors.fill: parent
        hovered: card.is_hovered && card.is_enabled
    }

    Column {
        id: cardContent

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: Design.Metrics.space4
        spacing: Design.Metrics.space2

        Item {
            anchors.horizontalCenter: parent.horizontalCenter
            width: Math.min(parent.width, Design.A11y.scaled(card.compactHeight ? 28 : 40))
            height: width

            Image {
                id: cardIcon

                objectName: "constructionPortrait"
                anchors.fill: parent
                fillMode: Image.PreserveAspectFit
                smooth: true
                source: panel ? panel.unit_icon_source(card.item_type, card.builder_prod.nation_id) : ""
                visible: status === Image.Ready
            }

            Text {
                anchors.centerIn: parent
                visible: !cardIcon.visible
                text: panel ? panel.unit_icon_emoji(card.item_type) : ""
                color: card.is_enabled ? Design.Theme.textPrimary : Design.Theme.textDisabled
                font.pixelSize: Design.Typography.glyphSmall
            }
        }

        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
            text: card.compact && spec.short_label ? spec.short_label : spec.label
            color: card.is_enabled ? Design.Theme.accent : Design.Theme.textDisabled
            font.pixelSize: Design.Typography.caption
            font.bold: true
            fontSizeMode: card.compact ? Text.HorizontalFit : Text.FixedSize
            minimumPixelSize: Design.Typography.caption - 3
        }

        Flow {
            objectName: "constructionCostRow"
            width: parent.width
            spacing: Design.Metrics.space2

            Repeater {
                model: panel ? panel.cost_entries(0, card.construction_info.resource_costs || {}, false) : []

                delegate: Design.IronWell {
                    width: costRow.implicitWidth + Design.Metrics.space4
                    height: costRow.implicitHeight + Design.Metrics.space2
                    fillOpacity: card.is_enabled ? 0.85 : 0.5

                    Row {
                        id: costRow

                        anchors.centerIn: parent
                        spacing: Design.Metrics.space2

                        Image {
                            anchors.verticalCenter: parent.verticalCenter
                            width: Design.Metrics.iconCost
                            height: width
                            fillMode: Image.PreserveAspectFit
                            smooth: true
                            mipmap: true
                            source: panel.cost_icon_source(modelData.key)
                        }

                        Text {
                            text: modelData.amount
                            color: card.is_enabled ? Theme.textMain : Theme.textDim
                            font.pixelSize: Design.Typography.caption
                            font.bold: true
                        }
                    }
                }
            }
        }
    }

    MouseArea {
        id: cardMouseArea

        anchors.fill: parent
        hoverEnabled: true
        onClicked: {
            if (parent.is_enabled) {
                panel.builder_construction(item_type);
            } else {
                Design.UiSound.warning();
            }
        }
        cursorShape: parent.is_enabled ? Qt.PointingHandCursor : Qt.ForbiddenCursor
        ToolTip.visible: containsMouse
        ToolTip.text: card.tooltip_text()
        ToolTip.delay: 300
    }

    Rectangle {
        anchors.fill: parent
        color: Design.Theme.textPrimary
        opacity: cardMouseArea.pressed ? 0.2 : 0
        radius: parent.radius
    }

    Design.IronHotkeyLabel {
        objectName: "constructionHotkeyBadge"
        visible: card.hotkey_text !== ""
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.margins: Design.Metrics.space2
        text: card.hotkey_text
    }

    Behavior on color  {
        ColorAnimation {
            duration: 150
        }
    }

    Behavior on border.color  {
        ColorAnimation {
            duration: 150
        }
    }

    Behavior on scale  {
        NumberAnimation {
            duration: 100
        }
    }
}
