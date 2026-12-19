import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design
import StandardOfIron.Core 1.0

Rectangle {
    id: productionPanel

    property int selection_tick: 0
    property bool build_mode_active: false
    property var production: null
    property var placement: null
    property var player_state: null
    // Work under way - a levy training, a wall going up, grain growing - is
    // one colour in every section, and follows the theme's colour-vision modes.
    readonly property color workFill: Qt.darker(Design.Theme.success, 1.5)
    readonly property bool has_barracks_selection: (productionPanel.selection_tick, productionPanel.has_selected_type("barracks"))
    readonly property var structure_state: (selection_tick, production && production.selected_structure_state ? production.selected_structure_state() : ({}))
    readonly property var hiring_state: (selection_tick, production && production.selected_hiring_state ? production.selected_hiring_state() : ({}))
    readonly property var research_state: (selection_tick, production && production.selected_research_state ? production.selected_research_state() : ({}))
    readonly property bool has_content: (selection_tick, !!research_state.housing || has_barracks_selection || !!structure_state.building_type || hiring_state.has_hiring === true || has_selected_type("builder") || has_selected_type("home") || has_selected_type("marketplace") || has_selected_type("temple") || has_selected_type("farm"))
    readonly property var barracks_state: (productionPanel.selection_tick, (productionPanel.production && productionPanel.production.selected_state) ? productionPanel.production.selected_state() : productionPanel.default_production_state())
    readonly property var barracks_ally_call: (productionPanel.selection_tick, (productionPanel.has_barracks_selection && productionPanel.production && productionPanel.production.ally_call_state) ? productionPanel.production.ally_call_state(productionPanel.production.selected_building_id()) : ({}))

    signal recruit_unit(string unit_type)
    signal rally_mode_toggled
    signal build_tower
    signal builder_construction(string item_type)

    function has_selected_type(type) {
        return !!(productionPanel.production && productionPanel.production.has_selected_type && productionPanel.production.has_selected_type(type));
    }

    function trigger_hotkey_slot(slotIndex, bareDigit) {
        if (slotIndex < 0 || !productionPanel.production)
            return false;
        if (bareDigit === true) {
            if (!productionPanel.build_mode_active || !productionPanel.has_selected_type("builder"))
                return false;
        }
        if (!bareDigit && productionPanel.has_barracks_selection) {
            var bCards = barracksView.cards || [];
            if (slotIndex >= bCards.length)
                return false;
            var bEntry = bCards[slotIndex];
            var bInfo = productionPanel.get_unit_production_info(bEntry.unit_type, productionPanel.barracks_state.nation_id);
            var bQueue = (productionPanel.barracks_state.in_progress ? 1 : 0) + (productionPanel.barracks_state.queue_size || 0);
            var bState = productionPanel.recruit_card_state(productionPanel.barracks_state, bInfo, bQueue, bEntry.unit_type);
            var bRepeating = productionPanel.barracks_state.repeat_product === bEntry.unit_type;
            if (bState.enabled || bRepeating) {
                Design.UiSound.activate();
                productionPanel.recruit_unit(bEntry.unit_type);
            } else {
                Design.UiSound.warning();
            }
            return true;
        }
        if (!bareDigit && productionPanel.hiring_state.has_hiring === true) {
            var offers = productionPanel.hiring_state.offers || [];
            if (slotIndex >= offers.length)
                return false;
            var offer = offers[slotIndex];
            if (offer.available === true) {
                Design.UiSound.activate();
                productionPanel.recruit_unit(offer.key);
            } else {
                Design.UiSound.warning();
            }
            return true;
        }
        if (!bareDigit && researchSection.visible && researchSection.trigger(slotIndex))
            return true;
        if (!bareDigit && productionPanel.has_selected_type("temple")) {
            if (slotIndex >= productionPanel.temple_recruit_cards.length)
                return false;
            var tEntry = productionPanel.temple_recruit_cards[slotIndex];
            var tProd = (productionPanel.production && productionPanel.production.selected_temple_state) ? productionPanel.production.selected_temple_state() : productionPanel.default_production_state();
            var tInfo = productionPanel.get_unit_production_info(tEntry.unit_type, tProd.nation_id);
            var tQueue = (tProd.in_progress ? 1 : 0) + (tProd.queue_size || 0);
            var tState = productionPanel.recruit_card_state(tProd, tInfo, tQueue, tEntry.unit_type);
            if (tState.enabled || tProd.repeat_product === tEntry.unit_type) {
                Design.UiSound.activate();
                productionPanel.recruit_unit(tEntry.unit_type);
            } else {
                Design.UiSound.warning();
            }
            return true;
        }
        if (!bareDigit && productionPanel.has_selected_type("home")) {
            if (slotIndex !== 0)
                return false;
            var hProd = (productionPanel.production && productionPanel.production.selected_home_state) ? productionPanel.production.selected_home_state() : productionPanel.default_production_state();
            var hInfo = productionPanel.get_unit_production_info("civilian", hProd.nation_id);
            var hQueue = (hProd.in_progress ? 1 : 0) + (hProd.queue_size || 0);
            var hCap = ((hProd.produced_count || 0) + hQueue) < (hProd.max_units || 0);
            var hState = productionPanel.recruit_card_state(hProd, hInfo, hQueue, "civilian");
            if (hProd.has_home === true && hCap && hState.enabled) {
                Design.UiSound.activate();
                productionPanel.recruit_unit("civilian");
            } else {
                Design.UiSound.warning();
            }
            return true;
        }
        if (productionPanel.has_selected_type("builder")) {
            var builderProd = (productionPanel.production && productionPanel.production.selected_builder_state) ? productionPanel.production.selected_builder_state() : ({});
            var itemType = builderSectionItem.visible_items[slotIndex];
            if (!itemType)
                return false;
            var cInfo = productionPanel.get_construction_info(itemType);
            var cState = productionPanel.construction_card_state(builderProd, cInfo, itemType);
            if (cState.enabled) {
                Design.UiSound.activate();
                productionPanel.builder_construction(itemType);
            } else {
                Design.UiSound.warning();
            }
            return true;
        }
        return false;
    }

    readonly property var recruit_unit_cards: [{
            "unit_type": "archer",
            "fallback_name": "Archer",
            "build_time": 5
        }, {
            "unit_type": "swordsman",
            "fallback_name": "Swordsman",
            "build_time": 7
        }, {
            "unit_type": "spearman",
            "fallback_name": "Spearman",
            "build_time": 6
        }, {
            "unit_type": "horse_swordsman",
            "fallback_name": qsTr("Mounted Knight"),
            "build_time": 10
        }, {
            "unit_type": "horse_archer",
            "fallback_name": qsTr("Horse Archer"),
            "build_time": 9
        }, {
            "unit_type": "horse_spearman",
            "fallback_name": qsTr("Horse Spearman"),
            "build_time": 9
        }, {
            "unit_type": "builder",
            "fallback_name": "Builder",
            "build_time": 6
        }, {
            "unit_type": "elephant",
            "fallback_name": qsTr("War Elephant"),
            "build_time": 20,
            "carthage_only": true
        }]

    readonly property var temple_recruit_cards: [{
            "unit_type": "healer",
            "fallback_name": qsTr("Healer"),
            "build_time": 8
        }, {
            "unit_type": "philosopher",
            "fallback_name": qsTr("Philosopher"),
            "build_time": 30
        }]

    signal unit_details_requested(string unit_type, string nation)

    function recruit_tooltip(unitInfo, fallbackName, fallbackTime, carthageOnly) {
        var name = (unitInfo && unitInfo.display_name) || fallbackName;
        var cost = productionPanel.format_cost_summary(productionPanel.reserve_cost(unitInfo), (unitInfo && unitInfo.resource_costs) || {}, qsTr("reserve"));
        var time = ((unitInfo && unitInfo.build_time) || fallbackTime).toFixed(0);
        if (carthageOnly)
            return qsTr("Recruit %1\nCost: %2\nBuild time: %3s\nCarthage exclusive").arg(name).arg(cost).arg(time);
        return qsTr("Recruit %1\nCost: %2\nBuild time: %3s\nShift-click queues five, Ctrl-click keeps recruiting").arg(name).arg(cost).arg(time);
    }
    readonly property var marketplace_trade_specs: [{
            "key": "food",
            "label": qsTr("Food")
        }, {
            "key": "wood",
            "label": qsTr("Wood")
        }, {
            "key": "stone",
            "label": qsTr("Stone")
        }, {
            "key": "iron",
            "label": qsTr("Iron")
        }]
    function default_production_state() {
        return {
            "has_barracks": false,
            "produced_count": 0,
            "max_units": 0,
            "queue_size": 0,
            "in_progress": false,
            "production_queue": [],
            "product_type": "",
            "villager_cost": 1,
            "manpower_available": 0,
            "build_time": 0,
            "time_remaining": 0,
            "nation_id": "",
            "has_home": false,
            "has_temple": false
        };
    }

    function default_marketplace_state() {
        return {
            "has_marketplace": false,
            "nation_id": "",
            "trade_quantity": 0,
            "buy_prices": {},
            "sell_prices": {}
        };
    }

    function unit_icon_source(unit_type, nation_key) {
        return Design.Icons.unit(unit_type, nation_key);
    }

    function unit_icon_emoji(unit_type) {
        if (productionPanel.is_commander_type(unit_type))
            return Design.Icons.commander;
        return Design.Icons.unitGlyph(unit_type);
    }

    function is_commander_type(unit_type) {
        if (!unit_type)
            return false;
        return unit_type.indexOf("commander") !== -1 || unit_type === "roman_legion_organizer" || unit_type === "roman_veteran_consul" || unit_type === "carthage_spear_commander" || unit_type === "carthage_bow_commander" || unit_type === "carthage_sword_commander";
    }

    function get_unit_production_info(unit_type, nation_id) {
        if (productionPanel.production && productionPanel.production.unit_info)
            return productionPanel.production.unit_info(unit_type, nation_id || "");
        return {
            "cost": 50,
            "resource_costs": {},
            "build_time": 5,
            "individuals_per_unit": 1,
            "display_name": unit_type
        };
    }

    function get_construction_info(item_type) {
        if (productionPanel.production && productionPanel.placement)
            return productionPanel.placement.get_construction_info(item_type || "");
        return {
            "build_time": 10,
            "resource_costs": {},
            "display_name": item_type
        };
    }

    function current_resources() {
        if (productionPanel.production && productionPanel.player_state && productionPanel.player_state.resources)
            return productionPanel.player_state.resources;
        return {};
    }

    function reserve_cost(info) {
        if (!info)
            return 0;
        return Math.max(0, info.cost || 0);
    }

    function resource_amount(costs, key) {
        if (!costs || costs[key] === undefined)
            return 0;
        return Math.max(0, costs[key] || 0);
    }

    function missing_resource_amounts(costs) {
        var resources = current_resources();
        var missing = {};
        for (var i = 0; i < EconomyGuide.resourceOrder.length; ++i) {
            var key = EconomyGuide.resourceOrder[i];
            var shortfall = resource_amount(costs, key) - resource_amount(resources, key);
            if (shortfall > 0)
                missing[key] = shortfall;
        }
        return missing;
    }

    function can_afford_resource_costs(costs) {
        return Object.keys(missing_resource_amounts(costs)).length === 0;
    }

    function missing_resource_reason(costs) {
        var missing = missing_resource_amounts(costs);
        var reason = qsTr("Need %1").arg(EconomyGuide.missing_summary(missing));
        if (missing.iron && resource_amount(current_resources(), "gold") > 0)
            reason += "\n" + (owned_marketplaces() > 0 ? qsTr("Your marketplace sells iron for gold.") : qsTr("Build a marketplace to buy iron with gold."));
        return reason;
    }

    function owned_marketplaces() {
        if (typeof game === 'undefined' || !game.economy || !game.economy.help)
            return 0;
        return game.economy.help.marketplace_count || 0;
    }

    function cost_entries(reserveCost, resourceCosts, includeReserve) {
        var entries = [];
        if (includeReserve && reserveCost > 0)
            entries.push({
                    "key": "reserve",
                    "amount": reserveCost
                });
        var ordered = EconomyGuide.resourceOrder;
        for (var i = 0; i < ordered.length; ++i) {
            var key = ordered[i];
            var amount = resource_amount(resourceCosts, key);
            if (amount > 0)
                entries.push({
                        "key": key,
                        "amount": amount
                    });
        }
        return entries;
    }

    function cost_icon_source(key) {
        if (key === "reserve")
            return StyleGuide.icon_path("troop_count.png");
        return StyleGuide.icon_path(key + ".png");
    }

    function format_cost_summary(reserveCost, resourceCosts, reserveLabel) {
        var parts = [];
        if (reserveCost > 0)
            parts.push(qsTr("%1 %2").arg(reserveCost).arg(reserveLabel));
        for (var i = 0; i < EconomyGuide.resourceOrder.length; ++i) {
            var key = EconomyGuide.resourceOrder[i];
            var amount = resource_amount(resourceCosts, key);
            if (amount > 0)
                parts.push(qsTr("%1 %2").arg(amount).arg(EconomyGuide.resource_label(key)));
        }
        return parts.join(", ");
    }

    function trade_price(priceMap, key) {
        if (!priceMap || priceMap[key] === undefined)
            return 0;
        return Math.max(0, priceMap[key] || 0);
    }

    function can_buy_trade_resource(marketState, key) {
        if (!marketState || !marketState.has_marketplace)
            return false;
        return resource_amount(current_resources(), "gold") >= trade_price(marketState.buy_prices, key);
    }

    function can_sell_trade_resource(marketState, key) {
        if (!marketState || !marketState.has_marketplace)
            return false;
        return resource_amount(current_resources(), key) >= Math.max(0, marketState.trade_quantity || 0);
    }

    function recruit_card_state(prod, unitInfo, queueTotal, unitType) {
        var reserveCost = reserve_cost(unitInfo);
        if (!(prod.has_barracks || prod.has_home || prod.has_temple))
            return {
                "enabled": false,
                "reason": qsTr("Cannot recruit")
            };
        if (unitType === "healer" && prod.healer_limit > 0 && prod.healer_count >= prod.healer_limit)
            return {
                "enabled": false,
                "reason": qsTr("Healer limit reached (%1 / %2 fielded or in training)").arg(prod.healer_count).arg(prod.healer_limit)
            };
        if (unitType === "philosopher" && prod.philosopher_limit > 0 && prod.philosopher_count >= prod.philosopher_limit)
            return {
                "enabled": false,
                "reason": qsTr("Philosopher limit reached (%1 / %2 fielded or in training)").arg(prod.philosopher_count).arg(prod.philosopher_limit)
            };
        var queueLimit = prod.has_barracks ? 10 : 5;
        if (queueTotal >= queueLimit)
            return {
                "enabled": false,
                "reason": qsTr("Queue is full (%1/%1)").arg(queueLimit)
            };
        if ((prod.manpower_available || 0) < reserveCost)
            return {
                "enabled": false,
                "reason": qsTr("Not enough reserve")
            };
        if (!can_afford_resource_costs(unitInfo.resource_costs || {}))
            return {
                "enabled": false,
                "reason": missing_resource_reason(unitInfo.resource_costs || {})
            };
        return {
            "enabled": true,
            "reason": ""
        };
    }

    function construction_card_state(builderProd, constructionInfo, itemType) {
        var crewRequired = constructionInfo.crew_required || 0;
        if (crewRequired > (builderProd.available_builders || 0))
            return {
                "enabled": false,
                "reason": qsTr("Select at least %1 living builders to crew this siege engine.").arg(crewRequired)
            };
        var wallItem = itemType === "wall_segment" || itemType === "wall_gate" || itemType === "wall_ladder";
        if (builderProd.in_progress && !builderProd.gathering && wallItem)
            return {
                "enabled": false,
                "reason": qsTr("The builders are busy. Walls can be planned once they finish, or with another builder squad.")
            };
        if (itemType !== "wall_gate" && itemType !== "defense_tower" && !can_afford_resource_costs(constructionInfo.resource_costs || {}))
            return {
                "enabled": false,
                "reason": missing_resource_reason(constructionInfo.resource_costs || {})
            };
        return {
            "enabled": true,
            "reason": ""
        };
    }

    function meter_color(ratio) {
        if (ratio > 0.6)
            return Theme.accent;
        if (ratio > 0.3)
            return Design.Theme.borderStrong;
        return Design.Theme.danger;
    }

    // Sits on the console plate; the plate is its surface.
    color: "transparent"
    clip: true

    BarracksProductionView {
        id: barracksView

        objectName: "barracksProductionView"
        anchors.fill: parent
        anchors.margins: Design.Metrics.space8
        visible: productionPanel.has_barracks_selection
        panel: productionPanel
        prod: productionPanel.barracks_state
        allyCall: productionPanel.barracks_ally_call

        onRecruit_requested: function (unitType) {
            productionPanel.recruit_unit(unitType);
        }
        onDetails_requested: function (unitType, nation) {
            productionPanel.unit_details_requested(unitType, nation);
        }
        onRally_requested: productionPanel.rally_mode_toggled()
        onAlly_call_requested: {
            if (productionPanel.production && productionPanel.production.call_allies)
                productionPanel.production.call_allies(productionPanel.production.selected_building_id());
        }
    }

    Flickable {
        id: productionScroll

        readonly property int gutter: Design.Metrics.scrollBarThickness + Design.Metrics.space4

        anchors.fill: parent
        anchors.margins: Design.Metrics.space8
        visible: !productionPanel.has_barracks_selection
        enabled: visible
        clip: true
        contentWidth: width
        contentHeight: productionColumn.implicitHeight
        flickableDirection: Flickable.VerticalFlick
        boundsBehavior: Flickable.StopAtBounds

        ScrollBar.vertical: Design.IronScrollBar {
            objectName: "productionScrollBar"
        }

        Column {
            id: productionColumn

            width: productionScroll.width - productionScroll.gutter
            spacing: Design.Metrics.space4

            ProductionResearchSection {
                id: researchSection

                panel: productionPanel
            }

            ProductionBuildingHeader {
                readonly property var type: structure.building_type || ""

                structure: productionPanel.structure_state
                visible: type !== "" && type !== productionPanel.hiring_state.building_type && !["home", "temple", "marketplace", "farm"].includes(type)
                detail: ["defense_tower", "wall_segment", "wall_gate", "wall_ladder", "fabrica", "castra"].includes(type) ? EconomyGuide.item_purpose(type) : ""
            }

            ProductionBarracksQueue {
                panel: productionPanel
            }

            ProductionBarracksRoster {
                panel: productionPanel
            }

            ProductionHomeSection {
                panel: productionPanel
            }

            Rectangle {
                property bool has_barracks: (productionPanel.selection_tick, (productionPanel.production && productionPanel.production.has_selected_type && productionPanel.production.has_selected_type("barracks")))

                width: parent.width
                height: 1
                color: Design.Theme.borderSubtle
                visible: has_barracks
            }

            ProductionTempleSection {
                panel: productionPanel
            }

            ProductionRallySection {
                panel: productionPanel
            }

            ProductionBuilderSection {
                id: builderSectionItem
                panel: productionPanel
            }

            ProductionMarketplaceSection {
                panel: productionPanel
            }

            ProductionHiringSection {
                panel: productionPanel
            }

            ProductionFarmSection {
                panel: productionPanel
            }

            ProductionEmptyHint {
                panel: productionPanel
                viewportHeight: productionScroll.height
            }
        }
    }
}
