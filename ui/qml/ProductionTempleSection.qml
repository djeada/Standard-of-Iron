import QtQuick 2.15
import QtQuick.Controls 2.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design

Rectangle {
    id: section

    required property var panel
    readonly property var hs: StyleGuide.historical
    property bool has_temple_selected: (panel.selection_tick, (panel.production && panel.production.has_selected_type && panel.production.has_selected_type("temple")))

    width: parent.width
    height: templeContent.height + 16
    color: Design.Theme.backgroundRaised
    radius: Design.Metrics.radiusMedium
    border.color: hs.bronzeDeep
    border.width: 1
    visible: has_temple_selected

    Column {
        id: templeContent

        property var prod: (panel.selection_tick, (panel.production && panel.production.selected_temple_state) ? panel.production.selected_temple_state() : panel.default_production_state())

        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        anchors.margins: 8
        spacing: 8
        width: parent.width - 16

        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 6

            Image {
                id: templeHeaderIcon

                width: Design.Metrics.iconSmall
                height: width
                source: panel.unit_icon_source("temple", templeContent.prod.nation_id)
                fillMode: Image.PreserveAspectFit
                smooth: true
                visible: status === Image.Ready
            }

            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: templeHeaderIcon.visible ? qsTr("TEMPLE") : Design.Icons.unitGlyph("temple") + " " + qsTr("TEMPLE")
                color: hs.bronze
                font.pixelSize: Design.Typography.caption
                font.bold: true
            }
        }

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: qsTr("The sanctuary of your nation, raised in its own architectural style")
            color: Design.Theme.textSecondary
            font.pixelSize: Design.Typography.caption
            wrapMode: Text.WordWrap
            horizontalAlignment: Text.AlignHCenter
            width: parent.width
        }

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: qsTr("Watches over a wide stretch of ground and holds a settlement together")
            color: Design.Theme.textPrimary
            font.pixelSize: Design.Typography.caption
            wrapMode: Text.WordWrap
            horizontalAlignment: Text.AlignHCenter
            width: parent.width
        }

        Rectangle {
            width: parent.width
            height: 1
            color: Design.Theme.borderSubtle
        }

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: qsTr("TAKE VOWS")
            color: hs.bronze
            font.pixelSize: Design.Typography.caption
            font.bold: true
        }

        Text {
            objectName: "templeHealerCount"
            anchors.horizontalCenter: parent.horizontalCenter
            visible: templeContent.prod.has_temple === true && templeContent.prod.healer_limit > 0
            text: qsTr("Healers fielded or in training: %1 / %2").arg(templeContent.prod.healer_count || 0).arg(templeContent.prod.healer_limit || 0)
            color: templeContent.prod.healer_count >= templeContent.prod.healer_limit ? Design.Theme.danger : Design.Theme.textPrimary
            font.pixelSize: Design.Typography.caption
            wrapMode: Text.WordWrap
            horizontalAlignment: Text.AlignHCenter
            width: parent.width
        }

        Rectangle {
            width: parent.width - 20
            height: Math.max(Design.A11y.scaled(20), Design.Typography.label + 6)
            anchors.horizontalCenter: parent.horizontalCenter
            radius: 10
            color: Design.Theme.backgroundDeep
            border.color: Design.Theme.borderSubtle
            border.width: 2
            visible: templeContent.prod.in_progress === true

            Rectangle {
                anchors.left: parent.left
                anchors.verticalCenter: parent.verticalCenter
                anchors.margins: 2
                height: parent.height - 4
                width: {
                    if (!templeContent.prod.in_progress || templeContent.prod.build_time <= 0)
                        return 0;
                    var progress = 1 - (Math.max(0, templeContent.prod.time_remaining) / templeContent.prod.build_time);
                    return Math.max(0, (parent.width - 4) * progress);
                }
                color: panel.workFill
                radius: Design.Metrics.radiusLarge
            }

            Text {
                anchors.centerIn: parent
                text: qsTr("%1s").arg(Math.max(0, templeContent.prod.time_remaining).toFixed(1))
                color: Design.Theme.textPrimary
                font.pixelSize: Design.Typography.caption
                font.bold: true
                style: Text.Outline
                styleColor: Design.Theme.backgroundDeep
            }
        }

        Grid {
            anchors.horizontalCenter: parent.horizontalCenter
            columns: 3
            columnSpacing: 8
            rowSpacing: 8

            Repeater {
                model: panel.temple_recruit_cards

                delegate: RecruitCard {
                    required property var modelData
                    required property int index

                    panel: section.panel
                    prod: templeContent.prod
                    unit_type: modelData.unit_type
                    fallback_name: modelData.fallback_name
                    fallback_build_time: modelData.build_time
                    hotkey_text: index < 9 ? ("Alt+" + (index + 1)) : ""
                    tooltip_text: panel ? panel.recruit_tooltip(unit_info, modelData.fallback_name, modelData.build_time, false) : ""
                    onRecruit_requested: function (unitType) {
                        panel.recruit_unit(unitType);
                    }
                    onDetails_requested: function (unitType, nation) {
                        panel.unit_details_requested(unitType, nation);
                    }
                }
            }
        }

        Design.IronButton {
            objectName: "cancelHealerTraining"
            anchors.horizontalCenter: parent.horizontalCenter
            visible: templeContent.prod.has_temple === true && ((templeContent.prod.in_progress && templeContent.prod.product_type === "healer") || (templeContent.prod.production_queue || []).includes("healer"))
            text: qsTr("Cancel healer training")
            ToolTip.visible: hovered
            ToolTip.text: qsTr("Cancel the latest healer order at this temple and stop repeat training. Canceling forfeits the order's cost.")
            onClicked: {
                if (panel.production && panel.production.cancel_healer_training)
                    panel.production.cancel_healer_training();
            }
        }

        Text {
            objectName: "templeReserveLabel"
            anchors.horizontalCenter: parent.horizontalCenter
            text: qsTr("Temple reserve: %1 / %2").arg(templeContent.prod.manpower_available || 0).arg(templeContent.prod.max_units || 0)
            color: (templeContent.prod.manpower_available <= 0) ? Design.Theme.danger : Design.Theme.accent
            font.pixelSize: Design.Typography.caption
        }

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: qsTr("Deliver civilians here to raise the temple's reserve")
            color: Design.Theme.textSecondary
            font.pixelSize: Design.Typography.caption
            wrapMode: Text.WordWrap
            horizontalAlignment: Text.AlignHCenter
            width: parent.width
        }
    }
}
