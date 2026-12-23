import QtQuick 2.15
import QtTest 1.15
import "../../../ui/qml" as UI

TestCase {
    id: testCase
    name: "RpgChampionBar"
    when: windowShown
    width: 800
    height: 300
    visible: true

    property var foe: ({})

    UI.RpgChampionBar {
        id: bar

        width: 500
        present: testCase.foe.id !== undefined
        championId: testCase.foe.id || 0
        championName: testCase.foe.name || ""
        championEpithet: testCase.foe.epithet || ""
        healthRatio: testCase.foe.health || 0
        poise: testCase.foe.poise === undefined ? -1 : testCase.foe.poise
        staggered: testCase.foe.staggered === true
    }

    function hannibal(health) {
        return {
            "id": 7,
            "name": "Hannibal Barca",
            "epithet": "The Terror of Rome",
            "health": health,
            "poise": 0.5
        };
    }

    function face(foe) {
        testCase.foe = foe;
        wait(0);
    }

    function caption() {
        return findChild(bar, "rpgChampionState").text;
    }

    function init() {
        face({});
        tryCompare(bar, "shown", false, 4000);
    }

    function test_a_living_champion_is_named_with_his_life() {
        face(hannibal(0.6));
        verify(bar.shown);
        verify(!bar.slain);
        compare(caption(), "The Terror of Rome");
        compare(findChild(bar, "rpgChampionHealth").value, 0.6);
    }

    function test_the_kill_is_read_after_the_game_has_forgotten_him() {
        face(hannibal(0.1));
        face(hannibal(0));
        compare(caption(), "SLAIN");
        face({});
        wait(1200);
        verify(bar.shown);
        compare(caption(), "SLAIN");
        tryCompare(bar, "shown", false, 3000);
    }

    function test_walking_away_from_a_living_champion_kills_no_one() {
        face(hannibal(0.6));
        face({});
        verify(!bar.shown);
        verify(!bar.slain);
        compare(findChild(bar, "rpgChampionHealth").value, 0.6);
    }

    function test_the_next_champion_takes_the_bar_from_the_fallen() {
        face(hannibal(0.1));
        face(hannibal(0));
        face({
                "id": 9,
                "name": "Hasdrubal Barca",
                "epithet": "",
                "health": 1.0
            });
        verify(!bar.slain);
        compare(caption(), "");
        compare(findChild(bar, "rpgChampionHealth").value, 1.0);
    }

    function test_a_champion_found_dead_is_not_announced() {
        face(hannibal(0));
        verify(!bar.shown);
        verify(!bar.slain);
    }
}
