import QtQuick 2.15
import QtTest 1.15
import StandardOfIron.Design 1.0
import "../../../ui/qml"

TestCase {
    id: testCase

    name: "FormationPanel"
    when: windowShown
    width: 900
    height: 700
    visible: true

    readonly property var all_intents: ["faction_default", "line", "column", "defensive", "assault", "encirclement", "siege_escort", "triplex_acies", "convex_crescent", "elephant_screen"]

    function makePanel(props) {
        return panelComponent.createObject(testCase, props);
    }

    function test_showing_a_populated_planner_survives_layout() {
        var panel = makePanel({
                "placing": true,
                "intents": testCase.all_intents,
                "options": {
                    "intent": "line",
                    "unit_count": 12,
                    "slot_count": 12,
                    "placed_count": 12,
                    "ranks": 3,
                    "files": 4,
                    "plan_frontage": 18,
                    "plan_depth": 6,
                    "plan_valid": true
                }
            });
        wait(50);
        verify(panel.visible);
        verify(panel.width > 0);
        verify(panel.height > 0);
        panel.advanced_expanded = true;
        wait(50);
        verify(panel.height > 0);
        panel.destroy();
    }

    function test_the_panel_stays_inside_the_band_the_hud_gives_it() {
        var panel = makePanel({
                "placing": true,
                "intents": testCase.all_intents,
                "max_height": 260,
                "options": {
                    "intent": "line",
                    "slot_count": 12
                }
            });
        wait(50);
        verify(panel.height <= 260, "collapsed height " + panel.height);
        var collapsed = panel.height;
        panel.advanced_expanded = true;
        wait(50);
        verify(panel.height <= 260, "expanded height " + panel.height);
        verify(panel.height >= collapsed - 1);
        panel.max_height = 0;
        wait(50);
        verify(panel.height > 260);
        panel.destroy();
    }

    function test_the_card_keeps_its_size_while_the_plan_and_hover_change() {
        var base = {
            "intent": "line",
            "unit_count": 12,
            "slot_count": 12,
            "placed_count": 12,
            "ranks": 1,
            "files": 12,
            "plan_frontage": 60,
            "plan_depth": 6,
            "plan_valid": true
        };
        var panel = makePanel({
                "placing": true,
                "intents": testCase.all_intents,
                "options": base
            });
        wait(50);
        var card_height = panel.height;
        verify(card_height > 0);
        for (var i = 0; i < testCase.all_intents.length; ++i) {
            panel.hovered_intent = testCase.all_intents[i];
            wait(1);
            verify(Math.abs(panel.height - card_height) < 0.5, "hovering " + testCase.all_intents[i] + " resized the card" + ": " + panel.height + " vs " + card_height);
        }
        panel.hovered_intent = "";
        var nudged = Object.assign({}, base, {
                "adjusted_slots": 3
            });
        panel.options = nudged;
        wait(1);
        verify(Math.abs(panel.height - card_height) < 0.5, "the ground-fit note resized the card" + ": " + panel.height + " vs " + card_height);
        var warned = Object.assign({}, base, {
                "warning": "Some positions are blocked by terrain; the formation will squeeze to fit."
            });
        panel.options = warned;
        wait(1);
        verify(Math.abs(panel.height - card_height) < 0.5, "a warning resized the card" + ": " + panel.height + " vs " + card_height);
        var empty = Object.assign({}, base, {
                "slot_count": 0,
                "placed_count": 0,
                "plan_valid": false
            });
        panel.options = empty;
        wait(1);
        verify(Math.abs(panel.height - card_height) < 0.5, "a momentarily empty plan collapsed the readout" + ": " + panel.height + " vs " + card_height);
        panel.destroy();
    }

    function test_every_intent_has_its_own_silhouette() {
        var panel = makePanel({});
        var seen = ({});
        for (var i = 0; i < testCase.all_intents.length; ++i) {
            var shape = panel.intent_shape(testCase.all_intents[i]);
            compare(shape.length, 28, testCase.all_intents[i]);
            verify(shape.indexOf("#") >= 0 || shape.indexOf("@") >= 0);
            verify(seen[shape] === undefined, "duplicate silhouette for " + testCase.all_intents[i]);
            seen[shape] = true;
        }
        panel.destroy();
    }

    function test_fitted_slots_are_a_preview_and_warn_before_confirmation() {
        var base = {
            "intent": "line",
            "unit_count": 4,
            "slot_count": 4,
            "placed_count": 4,
            "plan_valid": true
        };
        var panel = makePanel({
                "placing": true,
                "intents": testCase.all_intents,
                "options": base
            });
        var status = findChild(panel, "formationStatusLine");
        compare(panel.fit_label, "Ready");
        verify(status.message.indexOf("Chevrons") >= 0);
        panel.options = Object.assign({}, base, {
                "adjusted_slots": 2
            });
        compare(panel.fit_label, "Adjusted");
        verify(status.message.indexOf("2") >= 0);
        panel.options = Object.assign({}, base, {
                "narrowed": true
            });
        verify(status.message.indexOf("narrowed") >= 0);
        panel.options = Object.assign({}, base, {
                "shifted": true
            });
        verify(status.message.indexOf("shifted") >= 0);
        panel.options = Object.assign({}, base, {
                "blocked_slots": 1,
                "placed_count": 3,
                "warning": "One blocked position"
            });
        compare(panel.fit_label, "Partial fit");
        compare(status.message, "One blocked position");
        panel.options = {
            "plan_valid": false,
            "warning": "No positions fit"
        };
        compare(panel.fit_label, "Blocked");
        compare(status.message, "No positions fit");
        panel.destroy();
    }

    function test_blocked_reason_updates_without_replacing_the_order() {
        var panel = makePanel({
                "placing": true,
                "intents": testCase.all_intents,
                "options": {
                    "intent": "line",
                    "unavailable_reasons": {
                        "triplex_acies": "Needs three units"
                    }
                }
            });
        panel.hovered_intent = "triplex_acies";
        var description = findChild(panel, "formationPurpose_triplex_acies");
        compare(description.opacity, 1);
        compare(description.text, "Needs three units");
        compare(panel.active_intent, "line");
        panel.options = {
            "intent": "line",
            "unavailable_reasons": {}
        };
        compare(description.text, panel.intent_purpose("triplex_acies"));
        compare(panel.active_intent, "line");
        panel.destroy();
    }

    function test_every_intent_explains_itself() {
        var panel = makePanel({});
        for (var i = 0; i < testCase.all_intents.length; ++i)
            verify(panel.intent_purpose(testCase.all_intents[i]).length > 0, testCase.all_intents[i]);
        panel.destroy();
    }

    function test_hovering_a_card_describes_it_without_selecting_it() {
        var panel = makePanel({
                "placing": true,
                "intents": testCase.all_intents,
                "options": {
                    "intent": "line"
                }
            });
        compare(panel.described_intent, "line");
        panel.hovered_intent = "column";
        compare(panel.described_intent, "column");
        compare(panel.active_intent, "line");
        panel.hovered_intent = "";
        compare(panel.described_intent, "line");
        panel.destroy();
    }

    function test_doctrine_choice_defaults_to_automatic_until_locked() {
        var panel = makePanel({
                "doctrines": [{
                        "id": "",
                        "name": "Automatic"
                    }, {
                        "id": "carthage",
                        "name": "Carthage"
                    }, {
                        "id": "rome",
                        "name": "Rome"
                    }],
                "options": {
                    "doctrine": "rome",
                    "doctrine_locked": false
                }
            });
        compare(panel.doctrine_index, 0);
        compare(panel.doctrine_names.length, 3);
        panel.options = {
            "doctrine": "rome",
            "doctrine_locked": true
        };
        compare(panel.doctrine_index, 2);
        compare(panel.doctrine_id_at(2), "rome");
        panel.options = {
            "doctrine": "not_a_doctrine",
            "doctrine_locked": true
        };
        compare(panel.doctrine_index, 0);
        panel.destroy();
    }

    function test_one_unit_is_positioned_not_offered_an_army_formation() {
        var panel = makePanel({
                "placing": true,
                "intents": testCase.all_intents,
                "options": {
                    "intent": "faction_default",
                    "unit_count": 1,
                    "single_unit": true,
                    "unit_label": "Hastati",
                    "gesture": "right_drag",
                    "facing_degrees": 90,
                    "facing_explicit": true,
                    "slot_count": 1,
                    "placed_count": 1,
                    "plan_valid": true
                }
            });
        wait(50);
        verify(panel.single_unit);
        verify(panel.height > 0);
        var hint = panel.gesture_hint();
        verify(hint.indexOf("Release") >= 0, hint);
        verify(hint.indexOf("Click to deploy") < 0, hint);
        verify(hint.indexOf("depth") < 0, hint);
        compare(panel.heading_text(), "90°");
        compare(panel.fit_label, "Ready");
        verify(panel.fit_message().indexOf("unit") >= 0);
        panel.advanced_expanded = true;
        wait(50);
        var single_height = panel.height;
        panel.options = {
            "intent": "line",
            "unit_count": 12,
            "single_unit": false,
            "gesture": "click",
            "slot_count": 12,
            "placed_count": 12,
            "plan_valid": true
        };
        wait(50);
        verify(!panel.single_unit);
        verify(panel.height > single_height, "army planner " + panel.height + " vs single " + single_height);
        verify(panel.gesture_hint().indexOf("Click to deploy") >= 0);
        panel.destroy();
    }

    function test_the_hint_describes_the_gesture_that_opened_the_planner() {
        var panel = makePanel({
                "options": {
                    "gesture": "right_drag",
                    "unit_count": 4
                }
            });
        verify(panel.right_drag_gesture);
        verify(panel.gesture_hint().indexOf("Release") >= 0);
        panel.options = {
            "gesture": "click",
            "unit_count": 4
        };
        verify(!panel.right_drag_gesture);
        verify(panel.gesture_hint().indexOf("Click to deploy") >= 0);
        panel.destroy();
    }

    function test_heading_wraps_into_a_compass_range() {
        var panel = makePanel({
                "options": {
                    "facing_degrees": -90
                }
            });
        compare(panel.heading_text(), "270°");
        panel.options = {
            "facing_degrees": 370
        };
        compare(panel.heading_text(), "10°");
        panel.options = {
            "facing_degrees": -0.1
        };
        compare(panel.heading_text(), "0°");
        panel.destroy();
    }

    function test_shape_draws_one_dot_per_marked_cell() {
        var shape = shapeComponent.createObject(testCase, {
                "pattern": "#......" + "......." + "......." + "......@"
            });
        wait(50);
        var lit = 0;
        var cells = 0;
        for (var i = 0; i < shape.children.length; ++i) {
            var dot = shape.children[i];
            if (dot.cell === undefined)
                continue;
            ++cells;
            if (dot.visible)
                ++lit;
        }
        compare(cells, 28);
        compare(lit, 2);
        shape.destroy();
    }

    Component {
        id: panelComponent

        FormationPanel {
        }
    }

    Component {
        id: shapeComponent

        FormationShape {
        }
    }
}
