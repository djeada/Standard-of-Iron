import QtQuick 2.15
import QtTest 1.15
import "../../../ui/qml"

TestCase {
    id: testCase

    name: "MissionTrackers"
    when: windowShown
    width: 900
    height: 620
    visible: true

    Component {
        id: watchComponent

        QuestLog {
            directControl: true
        }
    }

    Component {
        id: convoyComponent

        ConvoyTracker {
        }
    }

    Component {
        id: errandComponent

        ErrandTracker {
        }
    }

    Component {
        id: bridgeComponent

        BridgeDefence {
            width: 900
            height: 620
            canPan: false
            projector: WorldProjector {
                active: false
            }
            waves: QtObject {
                property var bridge: ({})
                property int requested: -1

                function start_assault(endless) {
                    requested = endless ? 1 : 0;
                }
            }
        }
    }

    function test_bridge_preparation_and_bonus_are_conditional() {
        var hud = createTemporaryObject(bridgeComponent, testCase);
        verify(hud !== null);
        verify(!hud.visible);
        hud.waves.bridge = {
            "bridge": true,
            "preparing": true,
            "seconds_until_next": 60
        };
        var start = findChild(hud, "startBridgeAssault");
        var endless = findChild(hud, "startBridgeEndless");
        verify(start.visible && !endless.visible);
        start.clicked();
        compare(hud.waves.requested, 0);
        hud.waves.bridge = Object.assign({}, hud.waves.bridge, {
                "endless_unlocked": true
            });
        verify(endless.visible);
        endless.clicked();
        compare(hud.waves.requested, 1);
        hud.waves.bridge = {
            "bridge": true,
            "warden_health": 320,
            "warden_max": 500
        };
        verify(hud.warden && !hud.rescuing && !start.visible);
        hud.waves.bridge = {
            "bridge": true,
            "gate_breached": true,
            "gate_x": 0,
            "gate_z": 0,
            "evacuation_total": 6,
            "evacuation_waiting": 6,
            "evacuation_reward": 1000
        };
        verify(hud.rescuing && !hud.warden);
        var road = findChild(hud, "showSouthRoad");
        verify(road.visible && road.text.indexOf("1000") >= 0);
        hud.waves.bridge = Object.assign({}, hud.waves.bridge, {
                "evacuation_waiting": 0,
                "evacuation_bonus": 1000
            });
        verify(!hud.rescuing && !hud.controls.visible);
        hud.waves.bridge = Object.assign({}, hud.waves.bridge, {
                "evacuation_waiting": 5,
                "evacuation_bonus": 0,
                "evacuation_failed": true
            });
        verify(road.visible && road.text.indexOf("1000") < 0);
        hud.waves.bridge = Object.assign({}, hud.waves.bridge, {
                "evacuation_waiting": 0
            });
        verify(!hud.rescuing && !road.visible);
    }

    function test_the_errand_in_hand_is_shown_before_the_ones_on_offer() {
        var tracker = createTemporaryObject(errandComponent, testCase);
        verify(!tracker.active);
        var offered = {
            "name": "A blade on the tiles",
            "brief": "Look up",
            "running": false,
            "seconds": 0
        };
        tracker.errands = [offered];
        compare(findChild(tracker, "errandName").text, "A blade on the tiles");
        compare(findChild(tracker, "errandClock").text, "Bonus");
        tracker.errands = [offered, {
                "name": "Stop, thief!",
                "brief": "After him",
                "running": true,
                "seconds": 65
            }];
        compare(findChild(tracker, "errandName").text, "Stop, thief!");
        compare(findChild(tracker, "errandClock").text, "1:05");
    }

    function test_the_convoy_tells_what_pace_it_was_called() {
        var tracker = createTemporaryObject(convoyComponent, testCase);
        var column = {
            "wagons": [],
            "holding": false,
            "pace": "walk"
        };
        tracker.convoy = column;
        var line = findChild(tracker, "convoyPace");
        compare(line.text, "");
        tracker.convoy = Object.assign({}, column, {
                "pace": "hurry"
            });
        verify(line.text.indexOf("axles") >= 0);
        tracker.convoy = Object.assign({}, column, {
                "pace": "halt"
            });
        verify(line.text.indexOf("Halted") >= 0);
        tracker.convoy = Object.assign({}, column, {
                "pace": "halt",
                "holding": true
            });
        compare(line.text, "");
    }

    function watch(sites, focus) {
        return {
            "outposts_limit": 3,
            "outposts_lost": 1,
            "watch": {
                "sites": sites,
                "focus": focus
            }
        };
    }

    function test_watch_cycles_live_sites_and_returns_to_the_nearest_order() {
        var fort = {
            "id": "guard",
            "name": "Post",
            "post": true,
            "squads": 2,
            "complete": false
        };
        var shrine = {
            "id": "goal",
            "name": "Shrine",
            "hold": true,
            "complete": false
        };
        var tomb = {
            "id": "tomb",
            "name": "Tomb",
            "optional": true,
            "support": 2,
            "threat": "grave_priest",
            "complete": false
        };
        var sites = [shrine, tomb, fort];
        var tracker = createTemporaryObject(watchComponent, testCase, {
                "mission": watch(sites, fort)
            });
        verify(tracker !== null);
        compare(tracker.target.id, "guard");
        compare(tracker.lost, 1);
        compare(tracker.cycleKey, "O");
        verify(tracker.order().indexOf("2") !== -1);
        tracker.cycle_target();
        compare(tracker.target.id, "goal");
        tracker.cycle_target();
        compare(tracker.target.id, "tomb");
        verify(tracker.benefit(tracker.target).indexOf("2") !== -1);
        tracker.cycle_target();
        compare(tracker.target.id, "guard");
        compare(tracker.tracked, "");
        tracker.cycle_target();
        tracker.mission = watch([{
                    "id": "goal",
                    "name": "Shrine",
                    "complete": true
                }, tomb, fort], fort);
        compare(tracker.tracked, "");
        compare(tracker.target.id, "guard");
        tracker.cycle_target();
        compare(tracker.target.id, "tomb");
        tracker.mission = watch([fort], fort);
        compare(tracker.target.id, "guard");
        compare(tracker.tracked, "");
    }

    function test_priority_of_rising_and_capture_orders() {
        var fight = {
            "id": "hill",
            "name": "Barrow",
            "awakened": true,
            "wave": 1,
            "waves": 2,
            "guardians": 3,
            "complete": false
        };
        var tracker = createTemporaryObject(watchComponent, testCase, {
                "mission": watch([fight], fight)
            });
        verify(tracker !== null);
        verify(tracker.order().indexOf("1/2") !== -1);
        fight.next_rising = 7;
        tracker.mission = watch([fight], fight);
        verify(tracker.order().indexOf("7") !== -1);
        fight.cleared = true;
        fight.progress = 47;
        tracker.mission = watch([fight], fight);
        verify(tracker.order().indexOf("47%") !== -1);
    }

    function test_each_wagon_has_a_distinct_cargo_symbol() {
        var wagons = [{
                "name": "Food",
                "cargo": "grain",
                "state": "moving",
                "health": 1
            }, {
                "name": "Medicine",
                "cargo": "medicine",
                "state": "safe",
                "health": 0.6
            }, {
                "name": "Tools",
                "cargo": "tools",
                "state": "lost",
                "health": 0
            }];
        var tracker = createTemporaryObject(convoyComponent, testCase, {
                "convoy": {
                    "wagons": wagons,
                    "required": 2
                }
            });
        var tools = findChild(tracker, "convoyCargo_tools");
        var medicine = findChild(tracker, "convoyCargo_medicine");
        compare(findChild(tracker, "convoyCargo_grain").iconId, "harvest_grain");
        compare(medicine.iconId, "heal");
        compare(tools.iconId, "repair");
        verify(tools.opacity < medicine.opacity);
    }

    function test_convoy_distinguishes_incoming_attack_repairs_and_signal() {
        var wagons = [{
                "name": "Medicine",
                "cargo": "medicine",
                "state": "moving",
                "health": 0.6
            }];
        var convoy = {
            "wagons": wagons,
            "holding": true,
            "available": 2,
            "required": 2,
            "signal": true,
            "signal_ready": false,
            "signal_eta": 9,
            "signal_seconds": 6
        };
        var tracker = createTemporaryObject(convoyComponent, testCase, {
                "convoy": convoy
            });
        verify(tracker !== null);
        verify(tracker.active && tracker.signal);
        compare(tracker.needed, 2);
        verify(tracker.signal_order().indexOf("9") !== -1);
        tracker.convoy = Object.assign({}, convoy, {
                "signal_ready": true,
                "can_repair": true
            });
        var withTools = tracker.signal_order();
        verify(withTools.indexOf("6") !== -1);
        tracker.convoy = Object.assign({}, tracker.convoy, {
                "can_repair": false
            });
        verify(tracker.signal_order() !== withTools);
        tracker.convoy = Object.assign({}, tracker.convoy, {
                "signal_held": 2.4
            });
        verify(tracker.signal_order().indexOf("4") !== -1);
        tracker.convoy = {
            "wagons": wagons
        };
        compare(tracker.signal_order(), "");
    }
}
