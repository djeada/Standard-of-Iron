import QtQuick 2.15
import QtQuick.Controls 2.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design

Rectangle {
    id: section

    required property var panel
    readonly property var prod: (panel.selection_tick, (panel.production && panel.production.selected_temple_state) ? panel.production.selected_temple_state() : panel.default_production_state())
    readonly property string researchHint: qsTr("Researches building upgrades. Hurls thunderbolts when ordered to attack.")

    width: parent.width
    height: templeContent.implicitHeight + Design.Metrics.space8
    color: "transparent"
    visible: (panel.selection_tick, panel.has_selected_type("temple"))

    Design.IronInlay {
        anchors.fill: parent
        rimWidth: 0
    }

    Column {
        id: templeContent

        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        anchors.topMargin: Design.Metrics.space4
        spacing: Design.Metrics.space2
        width: parent.width - Design.Metrics.space8

        Grid {
            id: header

            anchors.horizontalCenter: parent.horizontalCenter
            columns: section.prod.in_progress && templeContent.width >= Design.A11y.scaled(286) ? 2 : 1
            spacing: Design.Metrics.space4
            verticalItemAlignment: Grid.AlignVCenter
            horizontalItemAlignment: Grid.AlignHCenter

            Row {
                id: reserve

                spacing: Design.Metrics.space4

                Image {
                    id: templeHeaderIcon

                    width: Design.Metrics.iconSmall
                    height: width
                    anchors.verticalCenter: parent.verticalCenter
                    source: section.panel.unit_icon_source("temple", section.prod.nation_id)
                    fillMode: Image.PreserveAspectFit
                    visible: status === Image.Ready
                }

                Text {
                    objectName: "templeReserveLabel"
                    width: Math.min(implicitWidth, templeContent.width / header.columns - templeHeaderIcon.width - parent.spacing)
                    text: (section.prod.in_progress ? qsTr("Reserve %1 / %2") : qsTr("Temple reserve: %1 / %2")).arg(section.prod.manpower_available || 0).arg(section.prod.max_units || 0)
                    color: section.prod.manpower_available <= 0 ? Design.Theme.danger : Design.Theme.accent
                    font.family: Design.Typography.family
                    font.pixelSize: Design.Typography.caption
                    font.bold: true
                    wrapMode: Text.WordWrap
                    horizontalAlignment: Text.AlignHCenter
                }
            }

            Design.IronProgressBar {
                width: header.columns === 1 ? templeContent.width : templeContent.width - reserve.width - header.spacing
                visible: section.prod.in_progress === true
                value: section.prod.build_time > 0 ? 1 - Math.max(0, section.prod.time_remaining) / section.prod.build_time : 0
                fillColor: section.panel.workFill
                label: qsTr("%1 · %2s").arg(EconomyGuide.item_label(section.prod.product_type)).arg(Math.max(0, section.prod.time_remaining || 0).toFixed(1))
            }
        }

        Grid {
            id: recruits

            readonly property bool compact: columns === 1 && width >= Design.A11y.scaled(274)

            width: parent.width
            columns: width >= 2 * Design.A11y.scaled(184) + spacing ? 2 : 1
            spacing: Design.Metrics.space2

            Repeater {
                model: section.panel.temple_recruit_cards

                delegate: Grid {
                    id: recruit

                    required property var modelData
                    required property int index
                    readonly property string type: modelData.unit_type
                    readonly property bool philosopher: type === "philosopher"
                    readonly property int count: section.prod[type + "_count"] || 0
                    readonly property int limit: section.prod[type + "_limit"] || 0
                    readonly property bool ordered: (section.prod.in_progress && section.prod.product_type === type) || (section.prod.production_queue || []).includes(type)

                    width: Math.floor((recruits.width - (recruits.columns - 1) * recruits.spacing) / recruits.columns)
                    columns: recruits.compact ? 2 : 1
                    spacing: Design.Metrics.space2
                    verticalItemAlignment: Grid.AlignVCenter

                    RecruitCard {
                        id: recruitCard

                        objectName: "recruitCard_" + recruit.type
                        width: recruits.compact ? recruit.width - statusColumn.width - recruit.spacing : recruit.width
                        panel: section.panel
                        prod: section.prod
                        unit_type: recruit.type
                        fallback_name: recruit.modelData.fallback_name
                        fallback_build_time: recruit.modelData.build_time
                        tooltip_text: {
                            if (!panel)
                                return "";
                            const cost = panel.format_cost_summary(panel.reserve_cost(unit_info), unit_info.resource_costs || {}, qsTr("reserve"));
                            const time = Math.round(unit_info.build_time || fallback_build_time);
                            const role = recruit.philosopher ? section.researchHint : qsTr("Healers automatically tend nearby wounded allies.");
                            return qsTr("Recruit %1 · %2s").arg(display_name).arg(time) + "\n" + cost + "\n" + role + "\n" + qsTr("Shift-click to fill available slots. Ctrl-click to repeat.");
                        }
                        onRecruit_requested: function (unitType) {
                            section.panel.recruit_unit(unitType);
                        }
                        onDetails_requested: function (unitType, nation) {
                            section.panel.unit_details_requested(unitType, nation);
                        }
                    }

                    Column {
                        id: statusColumn

                        width: recruits.compact ? Design.A11y.scaled(94) : recruit.width
                        spacing: Design.Metrics.space2

                        // Keep the key off the portrait so the philosopher's
                        // headwear remains visible at the smallest HUD width.
                        Row {
                            anchors.horizontalCenter: parent.horizontalCenter
                            spacing: Design.Metrics.space4
                            visible: section.prod.has_temple === true && recruit.limit > 0

                            Design.IronHotkeyLabel {
                                id: shortcut

                                objectName: "templeHotkey_" + recruit.type
                                anchors.verticalCenter: parent.verticalCenter
                                text: "Alt+" + (recruit.index + 1)
                                enabled: recruitCard.is_enabled
                            }

                            Text {
                                objectName: recruit.philosopher ? "templePhilosopherCount" : "templeHealerCount"
                                anchors.verticalCenter: parent.verticalCenter
                                width: Math.min(implicitWidth, statusColumn.width - shortcut.width - parent.spacing)
                                text: (recruits.compact ? qsTr("%1 / %2") : qsTr("%1 / %2 total")).arg(recruit.count).arg(recruit.limit)
                                Accessible.name: (recruit.philosopher ? qsTr("Philosophers fielded or in training: %1 / %2") : qsTr("Healers fielded or in training: %1 / %2")).arg(recruit.count).arg(recruit.limit)
                                color: recruit.count >= recruit.limit ? Design.Theme.accent : Design.Theme.textPrimary
                                font.family: Design.Typography.family
                                font.pixelSize: Design.Typography.caption
                                horizontalAlignment: Text.AlignHCenter
                                wrapMode: Text.WordWrap
                                ToolTip.visible: countHover.hovered
                                ToolTip.text: Accessible.name
                                HoverHandler {
                                    id: countHover
                                }
                            }
                        }

                        Design.IronButton {
                            objectName: recruit.philosopher ? "cancelPhilosopherTraining" : "cancelHealerTraining"
                            anchors.horizontalCenter: parent.horizontalCenter
                            width: Math.min(implicitWidth, parent.width)
                            compact: true
                            visible: section.prod.has_temple === true && recruit.ordered
                            accessibleName: recruit.philosopher ? qsTr("Cancel philosopher") : qsTr("Cancel healer")
                            text: recruits.compact ? qsTr("Cancel") : accessibleName
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("Cancel the latest order for this unit at this temple and stop repeat training. The cost is forfeited.")
                            onClicked: {
                                if (section.panel.production && section.panel.production.cancel_temple_training)
                                    section.panel.production.cancel_temple_training(recruit.type);
                            }
                        }
                    }
                }
            }
        }

        Text {
            width: parent.width
            objectName: "templeResearchHint"
            text: section.prod.reserve_short || section.prod.manpower_available <= 0 ? qsTr("Deliver civilians to refill the temple reserve.") : qsTr("Select a philosopher to start research.")
            font.family: Design.Typography.family
            color: Design.Theme.textSecondary
            font.pixelSize: Design.Typography.caption
            wrapMode: Text.WordWrap
            horizontalAlignment: Text.AlignHCenter
        }
    }
}
