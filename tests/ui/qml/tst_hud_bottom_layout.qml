import QtQuick 2.15
import QtTest 1.15
import StandardOfIron.Core 1.0 as Core
import StandardOfIron.Design 1.0
import "../../../ui/qml"

TestCase {
    id: testCase

    name: "HudBottomLayout"
    when: windowShown
    width: 1280
    height: Metrics.bottomBarHeight(720, false)
    visible: true

    property var panel: null

    function init() {
        Core.UiPreferences.reset_to_defaults();
        panel = hudComponent.createObject(testCase);
        verify(panel !== null, "the bottom HUD was not created");
        panel.selection_count = 1;
        wait(1);
    }

    function cleanup() {
        if (panel) {
            panel.destroy();
            panel = null;
        }
    }

    function cleanupTestCase() {
        Core.UiPreferences.reset_to_defaults();
    }

    function collect(item, predicate, found) {
        var out = found || [];
        if (!item)
            return out;
        var kids = item.children;
        for (var i = 0; i < kids.length; ++i) {
            if (predicate(kids[i]))
                out.push(kids[i]);
            collect(kids[i], predicate, out);
        }
        return out;
    }

    function named(name) {
        var found = collect(panel, function (item) {
                return item.objectName === name;
            });
        compare(found.length, 1, "expected one " + name);
        return found[0];
    }

    function state(eligible) {
        return {
            "enabled": eligible > 0,
            "active": false,
            "mixed": false,
            "placing": false,
            "passive": false,
            "eligibleCount": eligible,
            "activeCount": 0,
            "readyCount": eligible,
            "detail": ({})
        };
    }

    QtObject {
        id: barracksProduction

        function has_selected_type(type) {
            return type === "barracks";
        }

        function selected_state() {
            return {
                "has_barracks": true,
                "produced_count": 0,
                "max_units": 140,
                "queue_size": 0,
                "in_progress": false,
                "production_queue": [],
                "product_type": "",
                "manpower_available": 102,
                "build_time": 0,
                "time_remaining": 0,
                "nation_id": "roman_republic"
            };
        }

        function unit_info(unitType, nationId) {
            return {
                "cost": 10,
                "resource_costs": {},
                "build_time": 5,
                "display_name": unitType
            };
        }
    }

    function test_empty_hands_leave_the_field_open_until_there_are_orders() {
        var deck = named("commandDeck");
        var selection = named("selectionZone");
        verify(deck.visible);
        var middle = deck.x + deck.width / 2;
        panel.selection_count = 0;
        tryCompare(deck, "visible", false);
        tryVerify(function () {
                return panel.idle_height > Metrics.space24 && panel.idle_height < testCase.height / 2;
            });
        verify(!panel.blocks_pointer(middle, Metrics.space4));
        verify(panel.blocks_pointer(selection.width / 2, Metrics.space4));
        panel.current_command_mode = "attack";
        tryCompare(deck, "visible", true);
        compare(panel.idle_height, 0);
        panel.current_command_mode = "normal";
        tryCompare(deck, "visible", false);
        panel.selection_count = 1;
        tryCompare(deck, "visible", true);
        compare(panel.idle_height, 0);
    }

    function test_the_selection_and_order_zones_are_equal_thirds_at_720p() {
        var selection = named("selectionZone");
        var commands = named("commandDeck");
        var expected = (panel.width - panel.spacing * 2) / 3;
        var zones = [selection, commands];
        for (var i = 0; i < zones.length; ++i)
            verify(Math.abs(zones[i].width - expected) <= 1, zones[i].objectName + " is not an equal third: " + zones[i].width + " != " + expected);
    }

    function test_with_no_production_building_selected_the_right_third_is_left_to_the_battlefield() {
        var production = named("productionZone");
        verify(!production.visible, "the empty recruit box still takes the right third");
        verify(!panel.production_open);
        compare(panel.extra_height, 0, "the bar grew with nothing to recruit from");
        verify(named("productionSpacer").visible, "the right third should be left empty for the battlefield");
        var rightEdge = panel.width - Metrics.space24;
        var middle = panel.height / 2;
        verify(!panel.blocks_pointer(rightEdge, middle), "clicks in the collapsed right third must reach the 3D view");
        var commands = named("commandDeck");
        verify(panel.blocks_pointer(commands.x + commands.width / 2, commands.y + Metrics.space4), "the orders panel must still shield the world");
        var selection = named("selectionZone");
        verify(panel.blocks_pointer(selection.x + selection.width / 2, selection.y + selection.height / 2), "the selection panel must still shield the world");
    }

    function test_selecting_a_barracks_brings_the_recruit_panel_back() {
        var production = named("productionZone");
        production.production = barracksProduction;
        tryCompare(production, "visible", true);
        verify(panel.production_open);
        compare(panel.extra_height, Metrics.rtsBottomBarProductionExtra, "the recruit grid needs its two rows back");
        verify(!named("productionSpacer").visible, "the spacer should step aside for the recruit panel");
        tryVerify(function () {
                return Math.abs(production.width - named("commandDeck").width) <= 1;
            }, 2000, "the recruit panel is not a full third");
        verify(panel.blocks_pointer(production.x + production.width / 2, production.y + production.height / 2), "the recruit panel must shield the world");
    }

    function test_the_empty_specialist_hint_sits_on_its_own_backing() {
        var hint = named("contextualEmptyHint");
        verify(hint.visible, "a unit without special orders still gets the hint");
        verify(hint.color.a >= 0.8, "the hint needs an opaque backing to read over the battlefield");
        verify(hint.width > 0 && hint.height > 0);
    }

    function test_every_command_card_has_the_same_dimensions() {
        panel.action_states = {
            "build": state(1),
            "collect": state(1),
            "auto_gather": state(1)
        };
        wait(1);
        var cards = collect(panel, function (item) {
                var name = String(item.objectName);
                return name.indexOf("primaryCommand_") === 0 || name.indexOf("contextCommand_") === 0;
            });
        compare(cards.length, 8, "expected the five primary orders plus three builder actions");
        var art = findChild(cards[0], "commandIcon");
        verify(art !== null && art.available && art.visible);
        compare(art.width, Metrics.iconMedium);
        for (var i = 1; i < cards.length; ++i) {
            compare(cards[i].width, cards[0].width, cards[i].objectName + " is a different width from " + cards[0].objectName);
            compare(cards[i].height, cards[0].height, cards[i].objectName + " is a different height from " + cards[0].objectName);
            var icon = findChild(cards[i], "commandIcon");
            verify(icon !== null && icon.available && icon.visible, cards[i].objectName);
            compare(icon.width, art.width);
            compare(icon.height, art.height);
        }
    }

    function test_primary_orders_are_labelled_full_size_and_never_scrolled() {
        var buttons = collect(panel, function (item) {
                return String(item.objectName).indexOf("primaryCommand_") === 0;
            });
        compare(buttons.length, 5, "the primary row must always expose five core orders");
        for (var i = 0; i < buttons.length; ++i) {
            compare(buttons[i].iconOnly, false, buttons[i].objectName + " fell back to an icon-only contract");
            verify(buttons[i].height >= Metrics.commandButtonSize - 1, buttons[i].objectName + " is too short: " + buttons[i].height);
            verify(buttons[i].width > Metrics.orderButtonSize, buttons[i].objectName + " still has the old tiny tile width: " + buttons[i].width);
        }
        compare(collect(panel, function (item) {
                    return item.objectName === "orderScrollView";
                }).length, 0, "the primary command deck still relies on horizontal scrolling");
        verify(named("commandModeBanner").height >= Metrics.controlHeight, "the current mode banner is still a caption strip");
    }

    function test_roll_stones_appears_only_beside_a_held_cache() {
        panel.action_states = {
            "roll_stones": state(0)
        };
        wait(1);
        compare(collect(panel, function (item) {
                    return item.objectName === "contextCommand_roll_stones";
                }).length, 0, "Roll Stones showed with no troops beside a cache");
        panel.action_states = {
            "roll_stones": state(1)
        };
        wait(1);
        var button = named("contextCommand_roll_stones");
        verify(button.visible, "Roll Stones is hidden beside a held cache");
        compare(button.compact, false, "Roll Stones lost its label");
    }

    function test_cross_raft_appears_only_beside_a_raft() {
        panel.action_states = {
            "cross_raft": state(0)
        };
        wait(1);
        compare(collect(panel, function (item) {
                    return item.objectName === "contextCommand_cross_raft";
                }).length, 0, "Cross by Raft showed with no troops beside a raft");
        panel.action_states = {
            "cross_raft": state(1)
        };
        wait(1);
        var button = named("contextCommand_cross_raft");
        verify(button.visible, "Cross by Raft is hidden beside a raft");
    }

    function test_builder_actions_fill_the_context_row_without_hiding_primary_orders() {
        panel.action_states = {
            "build": state(1),
            "collect": state(1),
            "auto_gather": state(1),
            "repair": state(1),
            "dismantle": state(1)
        };
        wait(1);
        var contextButtons = collect(panel, function (item) {
                return String(item.objectName).indexOf("contextCommand_") === 0;
            });
        compare(contextButtons.length, 5, "a builder should expose its five specialist actions");
        for (var i = 0; i < contextButtons.length; ++i) {
            verify(contextButtons[i].width >= Metrics.minTouchTarget, contextButtons[i].objectName + " became too narrow");
            verify(contextButtons[i].height >= Metrics.commandButtonSize - 1, contextButtons[i].objectName + " became too short");
        }
        compare(collect(panel, function (item) {
                    return String(item.objectName).indexOf("primaryCommand_") === 0;
                }).length, 5, "context actions displaced the primary row");
    }

    function test_a_mixed_selection_wraps_labelled_actions_inside_the_deck() {
        panel.action_states = {
            "build": state(1),
            "collect": state(1),
            "auto_gather": state(1),
            "repair": state(1),
            "dismantle": state(1),
            "join": state(2),
            "rally": state(1),
            "aura": state(1)
        };
        wait(1);
        var contextButtons = collect(panel, function (item) {
                return String(item.objectName).indexOf("contextCommand_") === 0;
            });
        compare(contextButtons.length, 8, "builders and a commander expose eight specialist actions");
        var primary = named("primaryCommand_attack");
        var area = named("contextualCommandArea");
        var rows = ({});
        for (var i = 0; i < contextButtons.length; ++i) {
            var button = contextButtons[i];
            compare(button.compact, false, button.objectName + " lost its label");
            compare(button.width, primary.width, button.objectName + " is narrower than the orders above it");
            verify(button.height >= Metrics.minTouchTarget, button.objectName + " is too short: " + button.height);
            var top = button.mapToItem(area, 0, 0).y;
            verify(top >= 0 && top + button.height <= area.height + 1, button.objectName + " spills out of the deck: " + top + "+" + button.height + " > " + area.height);
            rows[Math.round(top)] = true;
        }
        compare(Object.keys(rows).length, 2, "eight actions should wrap onto two rows");
        compare(primary.compact, false, "the orders row lost its labels");
    }

    function test_order_labels_read_in_full_at_the_default_window() {
        var primary = collect(panel, function (item) {
                return String(item.objectName).indexOf("primaryCommand_") === 0;
            });
        compare(primary.length, 5);
        for (var i = 0; i < primary.length; ++i) {
            var button = primary[i];
            var labels = collect(button, function (item) {
                    return item.text === button.displayLabel && item.truncated !== undefined;
                });
            verify(labels.length > 0, button.objectName + " has no label text");
            verify(!labels[0].truncated, button.objectName + " elides its label to fit " + button.width + " px");
        }
    }

    Component {
        id: hudComponent

        HUDBottom {
            anchors.fill: parent
        }
    }
}
