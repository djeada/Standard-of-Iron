import QtQuick 2.15
import QtQuick.Layouts 1.15
import StandardOfIron.Design 1.0 as Design

Column {
    id: section

    required property var panel
    readonly property var hiring: panel.hiring_state
    readonly property bool isCamp: hiring.building_type === "mercenary_camp"
    readonly property var offers: hiring.offers || []
    readonly property var queue: Array.from(hiring.production_queue || [])
    readonly property int queuedCount: (hiring.in_progress ? 1 : 0) + queue.length
    readonly property var activeOffer: offers.find(offer => offer.unit_type === hiring.product_type && offer.nation_id === hiring.product_nation) || ({})

    objectName: "productionHiringSection"
    width: parent.width
    spacing: Design.Metrics.space4
    visible: hiring.has_hiring === true

    ProductionBuildingHeader {
        structure: section.hiring
        detail: section.isCamp ? qsTr("Upkeep %1 gold a minute - trade brings %2").arg(section.hiring.upkeep_per_minute || 0).arg(section.hiring.income_per_minute || 0) : (section.hiring.squad_limit > 0 ? qsTr("Elephants fielded or in training %1 / %2").arg(section.hiring.committed_squads || 0).arg(section.hiring.squad_limit) : "")
    }

    Design.IronPanel {
        width: parent.width
        height: queueContent.implicitHeight + contentPadding * 2
        contentPadding: Design.Metrics.space4
        shieldsWheel: false
        visible: section.queuedCount > 0

        ColumnLayout {
            id: queueContent

            anchors.fill: parent
            spacing: Design.Metrics.space4

            RowLayout {
                Layout.fillWidth: true
                spacing: Design.Metrics.space4

                Repeater {
                    model: section.hiring.in_progress ? [section.hiring.product_type].concat(section.queue) : section.queue

                    Image {
                        required property string modelData
                        required property int index

                        objectName: "hiringQueuePortrait"
                        Layout.preferredWidth: Design.A11y.scaled(24)
                        Layout.preferredHeight: Layout.preferredWidth
                        source: Design.Icons.unit(modelData, index === 0 && section.hiring.in_progress ? section.hiring.product_nation : section.hiring.nation_id)
                        fillMode: Image.PreserveAspectFit
                        smooth: true
                    }
                }

                Text {
                    Layout.fillWidth: true
                    text: qsTr("%1 / %2 queued").arg(section.queuedCount).arg(section.hiring.queue_limit || 0)
                    horizontalAlignment: Text.AlignRight
                    color: Design.Theme.textSecondary
                    font.pixelSize: Design.Typography.caption
                    wrapMode: Text.WordWrap
                }
            }

            Text {
                Layout.fillWidth: true
                visible: section.hiring.in_progress === true
                text: qsTr("%1 · %2s").arg(section.activeOffer.display_name || EconomyGuide.item_label(section.hiring.product_type)).arg(Math.max(0, section.hiring.time_remaining || 0).toFixed(1))
                color: Design.Theme.textPrimary
                font.pixelSize: Design.Typography.caption
                elide: Text.ElideRight
            }

            Design.IronProgressBar {
                Layout.fillWidth: true
                visible: section.hiring.in_progress === true
                value: section.hiring.build_time > 0 ? 1 - Math.min(1, Math.max(0, section.hiring.time_remaining || 0) / section.hiring.build_time) : 0
            }
        }
    }

    Grid {
        id: offersGrid

        readonly property int cardWidth: Math.floor((width - (columns - 1) * spacing) / columns)
        readonly property int cardHeight: Math.max(Design.A11y.scaled(48), Design.Typography.caption * 3 + Design.Metrics.space8)
        readonly property int costColumns: section.offers.reduce((longest, offer) => Math.max(longest, section.panel.cost_entries(section.panel.reserve_cost(offer), offer.resource_costs || {}, true).length), 1)
        readonly property int minCardWidth: Math.max(Design.A11y.scaled(168), cardHeight + Design.Metrics.space4 * 2 + costColumns * Design.A11y.scaled(30))
        readonly property int costPitch: Math.min(Design.A11y.scaled(46), Math.floor((cardWidth - cardHeight - Design.Metrics.space4 * 2) / costColumns))

        width: parent.width
        columns: width >= 2 * minCardWidth + spacing ? 2 : 1
        spacing: Design.Metrics.space4

        Repeater {
            model: section.offers

            RecruitCard {
                required property var modelData
                required property int index

                objectName: "hiringOffer_" + modelData.key
                width: offersGrid.cardWidth
                height: offersGrid.cardHeight
                panel: section.panel
                prod: ({
                        "nation_id": modelData.nation_id
                    })
                unit_type: modelData.unit_type
                unit_info: modelData
                cost_pitch: offersGrid.costPitch
                recruit_key: modelData.key
                hotkey_text: index < 9 ? ("Alt+" + (index + 1)) : ""
                card_state: ({
                        "enabled": modelData.available === true,
                        "reason": modelData.blocked_reason || ""
                    })
                tooltip_text: {
                    let title = qsTr("%1 · %2s").arg(modelData.display_name).arg(Math.round(modelData.build_time || 0));
                    title += "\n" + section.panel.format_cost_summary(0, modelData.resource_costs || {}, "");
                    if (modelData.upkeep_per_minute > 0)
                        title += "\n" + qsTr("%1 gold a minute in upkeep").arg(modelData.upkeep_per_minute);
                    return title;
                }
                onRecruit_requested: function (key) {
                    section.panel.recruit_unit(key);
                }
                onDetails_requested: function (unitType, nation) {
                    section.panel.unit_details_requested(unitType, nation);
                }
            }
        }
    }

    Text {
        width: parent.width
        visible: section.offers.length === 0
        text: qsTr("No recruits available here")
        color: Design.Theme.textSecondary
        font.pixelSize: Design.Typography.caption
        wrapMode: Text.WordWrap
    }
}
