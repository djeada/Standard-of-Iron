import QtQuick 2.15
import QtTest 1.15
import StandardOfIron.Design 1.0 as Design
import "../../../ui/qml"

TestCase {
    id: testCase

    name: "FloatingNumbers"
    when: windowShown
    width: 800
    height: 600
    visible: true

    property var pendingBatches: []
    property var tactics: ({})

    QtObject {
        id: stubCamera

        property int view: 1
        property real pan: 0

        function shown_view() {
            return view;
        }

        function shown_world() {
            return 0;
        }

        function project_world(wx, wy, wz) {
            return {
                "valid": true,
                "x": 400 + wx + pan,
                "y": 300 - wy
            };
        }
    }

    QtObject {
        id: stubSource

        function tactical_frame() {
            return testCase.tactics;
        }

        function pop_feedback_ticks() {
            if (testCase.pendingBatches.length === 0)
                return [];
            return testCase.pendingBatches.shift();
        }
    }

    WorldProjector {
        id: projector

        width: testCase.width
        height: testCase.height
        camera: stubCamera
    }

    FloatingNumbers {
        id: numbers

        width: testCase.width
        height: testCase.height
        source: stubSource
        projector: projector
    }

    function init() {
        testCase.pendingBatches = [];
        testCase.tactics = {};
    }

    function test_tactical_warnings_clear_and_cull_overlapping_labels() {
        var mark = {
            "label": "ROUTING",
            "routing": true,
            "own": true,
            "x": 0,
            "y": 2,
            "z": 0
        };
        testCase.tactics = {
            "marks": [mark, mark],
            "notice": "Rally the line"
        };
        numbers.sample_tactics();
        compare(numbers.tacticalMarks.length, 1);
        verify(findChild(numbers, "tacticalAnnouncement").visible);
        testCase.tactics = {};
        numbers.sample_tactics();
        compare(numbers.tacticalMarks.length, 0);
        verify(!findChild(numbers, "tacticalAnnouncement").visible);
    }

    function tick(overrides) {
        var base = {
            "kind": "damage",
            "style": "tick",
            "amount": 12,
            "severity": 0.2,
            "resource": -1,
            "pairedResource": -1,
            "pairedAmount": 0,
            "lane": 0,
            "hits": 1,
            "killingBlow": false,
            "incoming": false,
            "outgoing": true,
            "focused": false,
            "x": 0,
            "y": 0,
            "z": 0
        };
        for (var key in overrides)
            base[key] = overrides[key];
        return base;
    }

    function test_a_mark_stays_on_its_place_when_the_camera_moves() {
        testCase.tactics = {
            "marks": [{
                    "label": "ROUTING",
                    "own": true,
                    "x": 0,
                    "y": 0,
                    "z": 0
                }]
        };
        numbers.sample_tactics();
        var mark = findChild(numbers, "formationTacticalMark");
        verify(mark !== null);
        verify(mark.flanked);
        compare(Math.round(mark.x + mark.width / 2), 400);
        var before = mark.x;
        stubCamera.pan = 60;
        stubCamera.view++;
        tryCompare(projector, "tick", stubCamera.view);
        compare(Math.round(mark.x - before), 60);
        stubCamera.pan = 0;
        stubCamera.view++;
        tryCompare(projector, "tick", stubCamera.view);
        testCase.tactics = {};
        numbers.sample_tactics();
    }

    function test_the_projector_only_reports_ready_with_a_camera() {
        verify(projector.ready);
        var lonely = Qt.createQmlObject("import \"../../../ui/qml\"; WorldProjector {}", testCase);
        verify(!lonely.ready);
        compare(lonely.project(1, 2, 3), null, "no camera means no projection");
        lonely.destroy();
    }

    function test_incoming_damage_reads_as_a_loss_and_outgoing_as_a_plain_number() {
        compare(numbers.body_for({
                    "kind": "damage",
                    "amount": 24,
                    "incoming": true
                }), "−24");
        compare(numbers.body_for({
                    "kind": "damage",
                    "amount": 24,
                    "incoming": false
                }), "24");
    }

    function test_layout_outcomes_only_caption_focused_rts_damage() {
        var hit = tick({
                "focused": true,
                "incoming": true,
                "layoutImpact": "shielded"
            });
        tryCompare(numbers, "activeTicks", 0, 4000);
        testCase.pendingBatches = [[hit]];
        tryCompare(numbers, "activeTicks", 1, 3000);
        var playfield = findChild(numbers, "floatingNumbersPlayfield");
        var shown = playfield.children[0].children[0];
        compare(shown.caption, "Shielded");
        compare(numbers.body_for(shown.event), "−12");
        hit.layoutImpact = "exposed";
        compare(numbers.label_for(hit), "Exposed");
        hit.focused = false;
        compare(numbers.label_for(hit), "");
        hit.focused = true;
        hit.style = "struck";
        compare(numbers.label_for(hit), "");
        hit.style = "tick";
        delete hit.layoutImpact;
        compare(numbers.label_for(hit), "");
    }

    function test_health_put_back_always_reads_as_a_gain() {
        compare(numbers.body_for({
                    "kind": "heal",
                    "amount": 14,
                    "incoming": true
                }), "+14");
        compare(numbers.body_for({
                    "kind": "heal",
                    "amount": 14,
                    "incoming": false
                }), "+14", "a heal is a gain whichever body it lands on");
        var hurt = numbers.accent_for({
                "kind": "damage",
                "amount": 14,
                "incoming": true
            });
        var mended = numbers.accent_for({
                "kind": "heal",
                "amount": 14,
                "incoming": true
            });
        verify(!Qt.colorEqual(hurt, mended), "mending must not look like a wound");
    }

    function test_a_heal_reaches_the_tick_layer() {
        testCase.pendingBatches = [[tick({
                        "kind": "heal",
                        "amount": 9,
                        "severity": 0.09,
                        "incoming": true,
                        "outgoing": false
                    })]];
        tryVerify(function () {
                return numbers.activeTicks === 1;
            }, 3000, "the healer's number never arrived");
    }

    function test_economy_amounts_keep_their_sign() {
        compare(numbers.body_for({
                    "kind": "resource",
                    "amount": -40
                }), "−40");
        compare(numbers.body_for({
                    "kind": "resource",
                    "amount": 8
                }), "+8");
        compare(numbers.body_for({
                    "kind": "reserve",
                    "amount": -18
                }), "−18");
    }

    function test_every_resource_index_maps_to_a_glyph() {
        for (var i = 0; i < 5; ++i)
            verify(numbers.resource_glyph(i).length > 0, "resource " + i + " has no glyph");
        compare(numbers.resource_glyph(-1), "", "population is not a resource");
        compare(numbers.resource_glyph(99), "");
    }

    function test_spending_and_earning_are_told_apart_by_colour() {
        var spend = numbers.accent_for({
                "kind": "resource",
                "amount": -40
            });
        var earn = numbers.accent_for({
                "kind": "resource",
                "amount": 8
            });
        verify(!Qt.colorEqual(spend, earn), "a spend must not look like a gain");
    }

    function test_each_kind_is_gated_by_its_own_setting() {
        numbers.combatEnabled = false;
        numbers.economyEnabled = true;
        verify(!numbers.accepts(tick({}), false), "combat is off");
        verify(numbers.accepts(tick({
                        "kind": "resource"
                    }), false), "economy is still on");
        numbers.combatEnabled = true;
        numbers.economyEnabled = false;
        verify(numbers.accepts(tick({}), false));
        verify(!numbers.accepts(tick({
                        "kind": "resource"
                    }), false));
        verify(!numbers.accepts(tick({
                        "kind": "reserve"
                    }), false));
        numbers.combatEnabled = true;
        numbers.economyEnabled = true;
    }

    function test_a_batch_of_every_kind_spawns_one_item_each() {
        testCase.pendingBatches = [[tick({}), tick({
                        "kind": "resource",
                        "amount": 8,
                        "resource": 2
                    }), tick({
                        "kind": "resource",
                        "amount": -40,
                        "resource": 0,
                        "pairedResource": 2,
                        "pairedAmount": 10
                    }), tick({
                        "kind": "reserve",
                        "amount": -18
                    })]];
        tryVerify(function () {
                return numbers.activeTicks === 4;
            }, 3000, "every kind reaches the layer");
    }

    function test_a_blow_in_the_commanders_fight_is_a_bare_number() {
        tryVerify(function () {
                return numbers.activeTicks === 0;
            }, 4000, "numbers from the previous case are still rising");
        testCase.pendingBatches = [[tick({
                        "style": "struck",
                        "amount": 55,
                        "severity": 0.8,
                        "killingBlow": true
                    })]];
        tryVerify(function () {
                return numbers.activeTicks === 1;
            }, 3000, "the blow has no number");
        var amount = findChild(numbers, "floatingAmount");
        verify(amount !== null);
        compare(amount.text, "55");
        compare(amount.font.family, Design.Typography.titleFamily);
        compare(findChild(numbers, "floatingNumberPlate"), null, "a badge hangs over the man he just struck");
    }

    function test_a_heavy_blow_reads_heavier_than_a_light_one() {
        tryVerify(function () {
                return numbers.activeTicks === 0;
            }, 4000, "numbers from the previous case are still rising");
        testCase.pendingBatches = [[tick({
                        "amount": 145,
                        "severity": 0.04
                    }), tick({
                        "style": "struck",
                        "amount": 145,
                        "severity": 0.04,
                        "x": -150
                    }), tick({
                        "style": "struck",
                        "amount": 420,
                        "severity": 0.11,
                        "x": 150
                    })]];
        tryVerify(function () {
                return numbers.activeTicks === 3;
            }, 3000);
        var drawn = findChild(numbers, "floatingNumbersPlayfield").children[0].children;
        verify(drawn[1].fontSize > drawn[0].fontSize * 1.3, "the blow of a duel is no larger than a tally over a squad");
        verify(drawn[2].fontSize > drawn[1].fontSize * 1.2, "a heavy blow looks like any other");
    }

    function test_a_loss_near_the_top_bar_stays_below_it() {
        tryVerify(function () {
                return numbers.activeTicks === 0;
            }, 4000, "numbers from the previous case are still rising");
        projector.topInset = 120;
        projector.bottomInset = 150;
        testCase.pendingBatches = [[tick({
                        "amount": 26,
                        "incoming": true,
                        "killingBlow": true,
                        "x": -398,
                        "y": 295
                    }), tick({
                        "style": "struck",
                        "amount": 8,
                        "severity": 0.8,
                        "x": 60,
                        "y": 290
                    })]];
        tryVerify(function () {
                return numbers.activeTicks === 2;
            }, 3000);
        var playfield = findChild(numbers, "floatingNumbersPlayfield");
        verify(playfield !== null);
        verify(playfield.clip, "nothing may paint over the top bar or the bottom HUD");
        compare(playfield.y, 120);
        compare(playfield.height, testCase.height - 120 - 150);
        var tickItem = playfield.children[0].children[0];
        var struckItem = playfield.children[0].children[1];
        for (var frame = 0; frame < 4; ++frame) {
            verify(tickItem.y >= 120, "the loss pill rose into the top bar at y=" + tickItem.y);
            verify(tickItem.x >= 0, "the loss pill left the screen at x=" + tickItem.x);
            verify(struckItem.y >= 120, "the bare number rose into the top bar at y=" + struckItem.y);
            wait(40);
        }
        projector.topInset = 0;
        projector.bottomInset = 0;
    }

    function test_the_tick_layer_refuses_more_than_its_cap() {
        var flood = [];
        for (var i = 0; i < numbers.maxTicks + 12; ++i)
            flood.push(tick({
                        "amount": 5 + i
                    }));
        testCase.pendingBatches = [flood];
        tryVerify(function () {
                return numbers.activeTicks > 0;
            }, 3000);
        verify(numbers.activeTicks <= numbers.maxTicks, "the cap held at " + numbers.activeTicks);
    }

    function test_anchor_bookkeeping_survives_a_long_battle_of_churn() {
        for (var round = 0; round < 40; ++round) {
            for (var anchor = 1; anchor <= 400; ++anchor) {
                var key = (anchor % 2 === 0 ? "b" : "t") + (anchor + round * 7919);
                numbers.acquire_anchor(key);
                numbers.acquire_anchor(key);
                verify(numbers.anchor_busy(key, 2));
                numbers.release_anchor(key);
                numbers.release_anchor(key);
                verify(!numbers.anchor_busy(key, 1));
            }
        }
        compare(numbers.activeByAnchor.size, 0);
        numbers.release_anchor("t1");
        compare(numbers.activeByAnchor.size, 0);
        verify(!numbers.anchor_busy("", 0));
    }
}
