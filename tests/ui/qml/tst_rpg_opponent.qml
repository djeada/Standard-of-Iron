import QtQuick 2.15
import QtTest 1.15
import "../../../ui/qml" as UI

TestCase {
    id: testCase
    name: "RpgOpponent"
    when: windowShown
    width: 800
    height: 300
    visible: true

    UI.RpgOpponent {
        id: opponent

        anchors.right: parent.right
        anchors.bottom: parent.bottom
    }

    function man(id, name, ratio, more) {
        return Object.assign({
                "id": id,
                "name": name,
                "nation": "carthage",
                "epithet": "",
                "health": Math.round(300 * ratio),
                "max_health": 300,
                "ratio": ratio,
                "poise": -1,
                "state": ""
            }, more || {});
    }

    function hannibal(ratio, more) {
        return man(7, "Hannibal Barca", ratio, Object.assign({
                    "epithet": "The Terror of Rome",
                    "poise": 0.5
                }, more || {}));
    }

    function stone() {
        return findChild(opponent, "rpgOpponentStone");
    }

    function life() {
        return findChild(opponent, "rpgOpponentLife");
    }

    function init() {
        opponent.champion = null;
        opponent.faced = null;
        opponent.locked = false;
        tryCompare(opponent, "visible", false, 4000);
    }

    function test_a_living_champion_is_named_with_his_life() {
        opponent.champion = hannibal(0.6);
        verify(opponent.shown);
        compare(stone().words, "Hannibal Barca");
        compare(stone().small_words, "180 of 300");
        compare(findChild(opponent, "rpgOpponentEpithet").text, "The Terror of Rome");
        compare(life().value, 0.6);
        tryVerify(() => findChild(opponent, "rpgOpponentGuard").visible, 500, "he has a guard to break");
    }

    function test_the_kill_is_read_after_the_game_has_forgotten_him() {
        opponent.champion = hannibal(0.1);
        opponent.champion = hannibal(0);
        compare(stone().small_words, "Slain");
        opponent.champion = null;
        wait(1200);
        verify(opponent.shown);
        compare(stone().words, "Hannibal Barca");
        tryCompare(opponent, "shown", false, 3000);
    }

    function test_walking_away_from_a_living_champion_kills_no_one() {
        opponent.champion = hannibal(0.6);
        opponent.champion = null;
        verify(!opponent.shown);
        verify(!opponent.fallen);
        compare(life().value, 0.6, "he keeps his place until the wall has gone");
    }

    function test_the_next_champion_takes_the_place_of_the_fallen() {
        opponent.champion = hannibal(0.1);
        opponent.champion = hannibal(0);
        opponent.champion = man(9, "Hasdrubal Barca", 1);
        verify(!opponent.fallen);
        compare(stone().words, "Hasdrubal Barca");
        compare(life().value, 1);
    }

    function test_a_champion_found_dead_is_not_announced() {
        opponent.champion = hannibal(0);
        verify(!opponent.shown);
    }

    function test_other_men_do_not_push_a_champion_aside() {
        opponent.faced = man(3, "Spearman", 0.8);
        compare(stone().words, "Spearman");
        verify(!findChild(opponent, "rpgOpponentGuard").visible, "a common soldier has no guard to break");
        opponent.champion = hannibal(0.6);
        compare(stone().words, "Hannibal Barca");
        opponent.locked = true;
        compare(stone().words, "Spearman", "whom the player has chosen comes first");
        opponent.faced = hannibal(0.6);
        compare(stone().words, "Hannibal Barca");
    }

    function test_an_opening_is_written_in_red() {
        opponent.champion = hannibal(0.6);
        verify(!stone().pressing);
        opponent.champion = hannibal(0.6, {
                "state": "Staggered"
            });
        verify(stone().pressing);
        compare(stone().small_words, "Staggered");
    }

    function test_a_blow_hangs_over_the_blocks_and_the_next_man_is_read_off() {
        opponent.faced = man(7, "Hanno", 1);
        tryCompare(life(), "level", 1);
        opponent.faced = man(7, "Hanno", 0.6);
        tryCompare(life(), "level", 0.6, 300);
        compare(life().trail, 1, "what the blow took is there to be seen");
        opponent.faced = man(7, "Hanno", 0.4);
        tryCompare(life(), "level", 0.4, 300);
        compare(life().trail, 1, "and the next blow adds to it");
        tryCompare(life(), "trail", 0.4, 1500);
        opponent.faced = man(9, "Mago", 0.9);
        tryCompare(life(), "level", 0.9, 300);
        opponent.faced = man(7, "Hanno", 0.4);
        wait(1);
        compare(life().level, 0.4, "nobody struck him");
        compare(life().trail, 0.4);
    }
}
