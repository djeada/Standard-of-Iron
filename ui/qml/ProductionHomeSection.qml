import QtQuick 2.15
import QtQuick.Controls 2.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design
import StandardOfIron.Core 1.0

Design.IronPlate {
    required property var panel
    property bool has_home: (panel.selection_tick, (panel.production && panel.production.has_selected_type && panel.production.has_selected_type("home")))

    width: parent.width
    height: homeProductionContent.height + 12
    fill: Design.Theme.panelLeather
    chamfer: Design.Metrics.chamferSmall
    visible: has_home

    Column {
        id: homeProductionContent

        property var prod: (panel.selection_tick, (panel.production && panel.production.selected_home_state) ? panel.production.selected_home_state() : panel.default_production_state())

        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        anchors.margins: 6
        spacing: 5
        width: parent.width - 12

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: homeProductionContent.prod.upgraded ? qsTr("HOME  ·  UPGRADED") : qsTr("HOME RECRUITMENT")
            color: homeProductionContent.prod.upgraded ? Design.Theme.accent : Design.Theme.textSecondary
            font.pixelSize: Design.Typography.caption
            font.bold: true
        }

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: {
                var info = panel.get_unit_production_info("civilian", homeProductionContent.prod.nation_id);
                var cost = Math.max(1, info.cost || 1);
                var ready = Math.floor((homeProductionContent.prod.manpower_available || 0) / cost);
                return qsTr("Available civilians: %1 / %2").arg(ready).arg(homeProductionContent.prod.max_units || 0);
            }
            color: Theme.textSubLite
            font.pixelSize: Design.Typography.caption
        }

        Rectangle {
            id: civilianCard

            property int queue_total: (homeProductionContent.prod.in_progress ? 1 : 0) + (homeProductionContent.prod.queue_size || 0)
            property var unit_info: panel.get_unit_production_info("civilian", homeProductionContent.prod.nation_id)
            property int committed_total: (homeProductionContent.prod.produced_count || 0) + queue_total
            property bool has_capacity: committed_total < (homeProductionContent.prod.max_units || 0)
            property bool has_families: (homeProductionContent.prod.manpower_available || 0) >= panel.reserve_cost(unit_info)
            property var recruit_state: panel.recruit_card_state(homeProductionContent.prod, unit_info, queue_total)
            property bool is_enabled: homeProductionContent.prod.has_home === true && has_capacity && recruit_state.enabled === true
            property bool is_hovered: civilianMouseArea.containsMouse

            width: 108
            height: 70
            anchors.horizontalCenter: parent.horizontalCenter
            color: "transparent"
            opacity: is_enabled ? 1 : 0.5

            Design.IronRowFace {
                anchors.fill: parent
                hovered: parent.is_hovered && parent.is_enabled
            }

            Image {
                id: civilianRecruitIcon

                anchors.horizontalCenter: parent.horizontalCenter
                anchors.top: parent.top
                width: Math.min(Design.Metrics.iconMedium * 2, parent.height)
                height: width
                fillMode: Image.PreserveAspectFit
                smooth: true
                source: panel.unit_icon_source("civilian", homeProductionContent.prod.nation_id)
                visible: source !== ""
                opacity: parent.is_enabled ? 1 : 0.35
            }

            Text {
                anchors.centerIn: parent
                visible: !civilianRecruitIcon.visible
                text: panel.unit_icon_emoji("civilian")
                color: parent.is_enabled ? Theme.textMain : Theme.textHint
                font.pixelSize: Design.Typography.glyph
                opacity: parent.is_enabled ? 0.9 : 0.4
            }

            Design.IronHotkeyLabel {
                anchors.top: parent.top
                anchors.right: parent.right
                anchors.margins: 4
                text: "Alt+1"
            }

            Flow {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.margins: 4
                spacing: 4

                Repeater {
                    model: panel.cost_entries(panel.reserve_cost(civilianCard.unit_info), civilianCard.unit_info.resource_costs || {}, true)

                    delegate: Design.IronWell {
                        width: civilianCostRow.implicitWidth + 8
                        height: civilianCostRow.implicitHeight + 6
                        fillOpacity: civilianCard.is_enabled ? 0.85 : 0.5

                        Row {
                            id: civilianCostRow

                            anchors.centerIn: parent
                            spacing: 3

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
                                color: civilianCard.is_enabled ? Theme.textMain : Theme.textDim
                                font.pixelSize: Design.Typography.caption
                                font.bold: true
                            }
                        }
                    }
                }
            }

            MouseArea {
                id: civilianMouseArea

                anchors.fill: parent
                hoverEnabled: true
                onClicked: {
                    if (parent.is_enabled) {
                        panel.recruit_unit("civilian");
                    } else {
                        Design.UiSound.warning();
                    }
                }
                cursorShape: parent.is_enabled ? Qt.PointingHandCursor : Qt.ForbiddenCursor
                ToolTip.visible: containsMouse
                ToolTip.text: parent.is_enabled ? qsTr("Recruit %1\nCost: %2\nBuild time: %3s\nCivilians walk to a barracks with room and add to its reserve.").arg(parent.unit_info.display_name || "Civilian").arg(panel.format_cost_summary(panel.reserve_cost(parent.unit_info), parent.unit_info.resource_costs || {}, qsTr("families"))).arg((parent.unit_info.build_time || 5).toFixed(0)) : (!civilianCard.has_capacity ? qsTr("This home has raised all %1 of its civilians").arg(homeProductionContent.prod.max_units || 0) : civilianCard.recruit_state.reason)
                ToolTip.delay: 300
            }
        }

        Text {
            visible: homeProductionContent.prod.has_home === true && !homeProductionContent.prod.upgraded
            width: parent.width
            text: qsTr("Research Housing with a philosopher to raise up to %1 civilians here.").arg(homeProductionContent.prod.upgraded_capacity || 0)
            color: Design.Theme.textSecondary
            font.pixelSize: Design.Typography.caption
            wrapMode: Text.WordWrap
            horizontalAlignment: Text.AlignHCenter
        }

        Design.IronCheckBox {
            id: reportingToggle

            anchors.horizontalCenter: parent.horizontalCenter
            text: qsTr("Raise and send civilians")
            checked: homeProductionContent.prod.reports_to_barracks !== false
            accessibleName: text
            description: qsTr("This home raises its civilians while food allows, and they walk to a barracks with room on their own")
            ToolTip.visible: hovered
            ToolTip.text: checked ? qsTr("On: this home raises its civilians while food allows, and they walk to a barracks with room on their own. Untick to recruit and deliver them yourself.") : qsTr("Off: this home waits for you. Recruit civilians here and send them to a barracks with Deliver.")
            ToolTip.delay: 300
            onToggled: {
                if (panel.production && panel.production.set_home_reporting)
                    panel.production.set_home_reporting(checked);
                checked = Qt.binding(function () {
                        return homeProductionContent.prod.reports_to_barracks !== false;
                    });
            }
        }
    }
}
