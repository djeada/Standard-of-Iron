import QtQuick 2.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design

Rectangle {
    id: builderSection

    required property var panel
    readonly property var hs: StyleGuide.historical
    readonly property var card_specs: [{
            "item_type": "home",
            "label": qsTr("Home"),
            "description": qsTr("Residential building\nAdds +50 reserve to the nearest barracks"),
            "tooltip": qsTr("Build Home\n%1\nCost: %2\nBuild time: %3s"),
            "default_build_time": 10
        }, {
            "item_type": "farm",
            "label": qsTr("Farm"),
            "description": qsTr("Grows grain in cycles\nBuilders reap it for the food that recruits civilians"),
            "tooltip": qsTr("Build Farm\n%1\nCost: %2\nBuild time: %3s"),
            "default_build_time": 10
        }, {
            "item_type": "barracks",
            "label": EconomyGuide.item_label("barracks"),
            "description": EconomyGuide.item_purpose("barracks"),
            "tooltip": qsTr("Build Barracks\n%1\nCost: %2\nBuild time: %3s"),
            "default_build_time": 20
        }, {
            "item_type": "marketplace",
            "label": qsTr("Marketplace"),
            "short_label": qsTr("Market"),
            "description": qsTr("Trade building\nBuy or sell resources for gold"),
            "tooltip": qsTr("Build Marketplace\n%1\nCost: %2\nBuild time: %3s"),
            "default_build_time": 10
        }, {
            "item_type": "defense_tower",
            "label": qsTr("Defense Tower"),
            "short_label": qsTr("Tower"),
            "description": qsTr("Stationary defense structure\nShoots arrows at enemies"),
            "tooltip": qsTr("Build Defense Tower\n%1\nCost: %2\nBuild time: %3s"),
            "default_build_time": 20
        }, {
            "item_type": "temple",
            "label": qsTr("Temple"),
            "description": qsTr("Sanctuary of the nation\nWide vision and a durable settlement anchor"),
            "tooltip": qsTr("Build Temple\n%1\nCost: %2\nBuild time: %3s"),
            "default_build_time": 10
        }, {
            "item_type": "wall_segment",
            "label": qsTr("Wall Segment"),
            "short_label": qsTr("Wall"),
            "description": qsTr("Wooden defensive wall\nBlocks enemy movement"),
            "tooltip": qsTr("Build Wall Segment\n%1\nCost: %2\nBuild time: %3s"),
            "default_build_time": 8
        }, {
            "item_type": "wall_gate",
            "label": qsTr("Wall Gate"),
            "short_label": qsTr("Gate"),
            "description": qsTr("Gated opening in a wall\nOpens for your troops and allies"),
            "tooltip": qsTr("Build Wall Gate\n%1\nCost: %2\nBuild time: %3s"),
            "default_build_time": 12
        }, {
            "item_type": "wall_ladder",
            "label": qsTr("Ladder"),
            "description": qsTr("Leans on the town side of your wall\nAnother way up onto the wall walk"),
            "tooltip": qsTr("Build Ladder\n%1\nCost: %2\nBuild time: %3s"),
            "default_build_time": 6
        }, {
            "item_type": "mercenary_camp",
            "label": qsTr("Mercenary Camp"),
            "short_label": qsTr("Mercenaries"),
            "description": qsTr("Hire Gauls, Iberians, Balearic slingers and Numidian horse for gold\nEvery band is paid each minute; also takes in gathered goods"),
            "tooltip": qsTr("Build Mercenary Camp\n%1\nCost: %2\nBuild time: %3s"),
            "default_build_time": 12,
            "nation_building": true
        }, {
            "item_type": "elephant_stables",
            "label": qsTr("Elephant Stables"),
            "short_label": qsTr("Stables"),
            "description": qsTr("The only place war elephants come from\nEach costs gold and food, at most eight alive"),
            "tooltip": qsTr("Build Elephant Stables\n%1\nCost: %2\nBuild time: %3s"),
            "default_build_time": 16,
            "nation_building": true
        }, {
            "item_type": "fabrica",
            "label": qsTr("Fabrica"),
            "description": qsTr("The legion's armoury\nInfantry cost a third less iron; triarii need one"),
            "tooltip": qsTr("Build Fabrica\n%1\nCost: %2\nBuild time: %3s"),
            "default_build_time": 12,
            "nation_building": true
        }, {
            "item_type": "castra",
            "label": qsTr("Castra"),
            "description": qsTr("A marching camp\nTakes in gathered goods and heals troops resting inside"),
            "tooltip": qsTr("Build Castra\n%1\nCost: %2\nBuild time: %3s"),
            "default_build_time": 14,
            "nation_building": true
        }, {
            "item_type": "catapult",
            "label": qsTr("Catapult"),
            "description": qsTr("Long-range siege weapon\nEffective against structures"),
            "tooltip": qsTr("Build Catapult\n%1\nCost: %2\nBuild time: %3s"),
            "default_build_time": 15
        }, {
            "item_type": "ballista",
            "label": qsTr("Ballista"),
            "description": qsTr("Precision siege weapon\nEffective against units"),
            "tooltip": qsTr("Build Ballista\n%1\nCost: %2\nBuild time: %3s"),
            "default_build_time": 12
        }, {
            "item_type": "ram",
            "label": qsTr("Battering Ram"),
            "short_label": qsTr("Ram"),
            "description": qsTr("Gate-breaking siege engine\nImmune to most arrows"),
            "tooltip": qsTr("Build Battering Ram\n%1\nCost: %2\nBuild time: %3s"),
            "default_build_time": 14
        }, {
            "item_type": "siege_tower",
            "label": qsTr("Siege Tower"),
            "description": qsTr("Docks against an enemy wall\nInfantry beside it climb up and cross"),
            "tooltip": qsTr("Build Siege Tower\n%1\nCost: %2\nBuild time: %3s"),
            "default_build_time": 22
        }]
    property bool has_builder: (panel.selection_tick, (panel.production && panel.production.has_selected_type && panel.production.has_selected_type("builder")))

    function visible_specs(nationBuildings) {
        var allowed = nationBuildings || [];
        var out = [];
        for (var i = 0; i < builderSection.card_specs.length; ++i) {
            var spec = builderSection.card_specs[i];
            if (spec.nation_building !== true || allowed.indexOf(spec.item_type) >= 0)
                out.push(spec);
        }
        return out;
    }

    function hotkey_for_item(itemType, nationBuildings, buildModeActive) {
        var list = builderSection.visible_specs(nationBuildings);
        for (var i = 0; i < list.length && i < 9; ++i) {
            if (list[i].item_type === itemType)
                return buildModeActive ? String(i + 1) : ("Alt+" + (i + 1));
        }
        return "";
    }

    width: parent.width
    height: builderProductionContent.height + 8
    color: Design.Theme.backgroundRaised
    radius: Design.Metrics.radiusMedium
    border.color: hs.bronzeDeep
    border.width: 1
    visible: has_builder

    Column {
        id: builderProductionContent

        property var builder_prod: (panel.selection_tick, (panel.production && panel.production.selected_builder_state) ? panel.production.selected_builder_state() : {
                "in_progress": false,
                "build_time": 10,
                "time_remaining": 0,
                "product_type": ""
            })

        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        anchors.margins: 4
        spacing: 4
        width: parent.width - 8

        Rectangle {
            width: parent.width - 20
            height: Math.max(Design.A11y.scaled(16), Design.Typography.caption + 4)
            anchors.horizontalCenter: parent.horizontalCenter
            radius: 10
            color: Design.Theme.backgroundDeep
            border.color: Design.Theme.borderSubtle
            border.width: 2
            visible: builderProductionContent.builder_prod.in_progress === true

            Rectangle {
                anchors.left: parent.left
                anchors.verticalCenter: parent.verticalCenter
                anchors.margins: 2
                height: parent.height - 4
                width: {
                    if (!builderProductionContent.builder_prod.in_progress || builderProductionContent.builder_prod.build_time <= 0)
                        return 0;
                    var progress = 1 - (Math.max(0, builderProductionContent.builder_prod.time_remaining) / builderProductionContent.builder_prod.build_time);
                    return Math.max(0, (parent.width - 4) * progress);
                }
                color: panel.workFill
                radius: Design.Metrics.radiusLarge

                SequentialAnimation on opacity  {
                    running: parent.width > 0 && Design.Motion.allowAmbientLoops
                    loops: Animation.Infinite

                    NumberAnimation {
                        from: 0.8
                        to: 1
                        duration: 600
                    }

                    NumberAnimation {
                        from: 1
                        to: 0.8
                        duration: 600
                    }
                }
            }

            Text {
                anchors.centerIn: parent
                text: builderProductionContent.builder_prod.in_progress ? qsTr("%1 · %2s").arg(builderStatus.text).arg(Math.max(0, builderProductionContent.builder_prod.time_remaining).toFixed(1)) : qsTr("Idle")
                color: Design.Theme.textPrimary
                font.pixelSize: Design.Typography.caption
                font.bold: true
                style: Text.Outline
                styleColor: Design.Theme.backgroundDeep
            }
        }

        Text {
            id: builderStatus

            width: parent.width
            anchors.horizontalCenter: parent.horizontalCenter
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            maximumLineCount: 1
            elide: Text.ElideRight
            text: {
                if (!builderProductionContent.builder_prod.in_progress)
                    return qsTr("Select a structure to build");
                var label = builderProductionContent.builder_prod.product_type;
                var is_collection_task = false;
                if (label === "cut_tree") {
                    is_collection_task = true;
                    label = qsTr("Cut Tree");
                } else if (label === "collect_stone") {
                    is_collection_task = true;
                    label = qsTr("Collect Stone");
                } else if (label === "collect_iron_ore") {
                    is_collection_task = true;
                    label = qsTr("Collect Iron Ore");
                } else if (label === "harvest_grain") {
                    is_collection_task = true;
                    label = qsTr("Harvest Grain");
                } else if (label === "slaughter_sheep") {
                    is_collection_task = true;
                    label = qsTr("Slaughter Sheep");
                } else {
                    for (var i = 0; i < builderSection.card_specs.length; i++) {
                        if (builderSection.card_specs[i].item_type === label) {
                            label = builderSection.card_specs[i].label;
                            break;
                        }
                    }
                }
                var queued = builderProductionContent.builder_prod.queued_sites || 0;
                if (!is_collection_task && queued > 0)
                    return qsTr("Building: %1 (+%2 queued)").arg(label).arg(queued);
                return (is_collection_task ? qsTr("Task: %1") : qsTr("Building: %1")).arg(label);
            }
            color: Design.Theme.textSecondary
            font.pixelSize: Design.Typography.caption
            visible: false
        }

        Text {
            id: busyNote

            objectName: "builderBusyNote"
            readonly property bool busy: builderProductionContent.builder_prod.in_progress === true && builderProductionContent.builder_prod.gathering !== true

            width: parent.width
            anchors.horizontalCenter: parent.horizontalCenter
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            visible: busy
            text: qsTr("The builders are busy. A structure you place now joins their queue and is built in order; hold Shift to place several. Walls wait until they finish.")
            color: Design.Theme.accent
            font.pixelSize: Design.Typography.caption
        }

        Grid {
            id: builderCardGrid

            readonly property int minCardWidth: Design.A11y.scaled(88)
            readonly property int cardWidth: Math.floor((parent.width - (columns - 1) * columnSpacing) / columns)
            readonly property real cardHeight: {
                let compactPanel = panel && panel.height > 0 && panel.height < Design.A11y.scaled(205);
                let requiredHeight = Design.A11y.scaled(compactPanel ? 70 : 84);
                for (let i = 0; i < children.length; ++i) {
                    let card = children[i];
                    if (card.visible)
                        requiredHeight = Math.max(requiredHeight, card.implicitHeight);
                }
                return requiredHeight;
            }

            objectName: "builderCardGrid"

            anchors.horizontalCenter: parent.horizontalCenter

            columns: Math.max(1, Math.min(6, Math.floor((parent.width + columnSpacing) / (minCardWidth + columnSpacing))))
            columnSpacing: Design.Metrics.space4
            rowSpacing: Design.Metrics.space4

            Repeater {
                model: builderSection.card_specs

                delegate: ProductionConstructionCard {
                    required property var modelData

                    panel: builderSection.panel
                    builder_prod: builderProductionContent.builder_prod
                    spec: modelData

                    visible: modelData.nation_building !== true || (builderProductionContent.builder_prod.nation_buildings || []).indexOf(modelData.item_type) >= 0
                    cardWidth: builderCardGrid.cardWidth
                    height: builderCardGrid.cardHeight
                    hotkey_text: builderSection.hotkey_for_item(modelData.item_type, builderProductionContent.builder_prod.nation_buildings, builderSection.panel ? builderSection.panel.build_mode_active === true : false)
                }
            }
        }
    }
}
