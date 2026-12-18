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
