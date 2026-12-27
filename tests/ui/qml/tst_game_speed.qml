import QtQuick 2.15
import QtTest 1.15
import StandardOfIron.Core 1.0 as Core
import "../../../ui/qml"

// Time is held, and its pace is set, by the words on the map stone.
TestCase {
    id: testCase

    name: "GameSpeed"
    when: windowShown
    width: 1280
    height: 400
    visible: true

    function make_stone(props) {
        const stone = createTemporaryObject(stone_component, testCase, props);
        verify(stone !== null);
        waitForRendering(stone);
        return stone;
    }

    function test_speeds_run_from_half_to_four_times() {
        const all = Core.GameSpeeds.options;
        compare(all[0], 0.5);
        compare(all[all.length - 1], 4);
        verify(all.includes(3));
        compare(Core.GameSpeeds.label(0.5), "0.5×");
        compare(Core.GameSpeeds.label(4), "4×");
    }

    function test_a_click_asks_for_the_next_speed_and_wraps_round() {
        const all = Core.GameSpeeds.options;
        const stone = make_stone({});
        const word = findChild(stone, "speedWord");
        speeds.target = stone;
        speeds.clear();
        for (const speed of all) {
            stone.current_speed = speed;
            verify(word.text.includes(Core.GameSpeeds.label(speed)), word.text);
            mouseClick(word);
        }
        compare(speeds.count, all.length);
        for (let i = 0; i < all.length; ++i)
            compare(speeds.signalArguments[i][0], all[(i + 1) % all.length]);
    }

    function test_the_pause_word_says_what_a_click_does() {
        const stone = make_stone({
                "current_speed": 3
            });
        const word = findChild(stone, "pauseWord");
        pauses.target = stone;
        pauses.clear();
        const running = word.text;
        mouseClick(word);
        compare(pauses.count, 1);
        stone.game_is_paused = true;
        verify(word.text !== running);
        verify(word.chosen);
        verify(findChild(stone, "speedWord").text.includes("3×"), "pausing hides which speed is set");
    }

    function test_a_shared_match_has_one_speed_for_everybody() {
        const stone = make_stone({
                "speed_locked": true
            });
        verify(!findChild(stone, "speedWord").visible);
        verify(findChild(stone, "pauseWord").visible);
    }

    function test_the_words_stay_on_the_stone_data() {
        return [{
                "tag": "large",
                "unit": 1
            }, {
                "tag": "small",
                "unit": 0.68
            }, {
                "tag": "crowded",
                "unit": 0.45
            }];
    }

    function test_the_words_stay_on_the_stone(data) {
        const stone = make_stone({
                "unit": data.unit,
                "has_more": true,
                "words": "Hold the ford"
            });
        for (const name of ["pauseWord", "speedWord", "moreWord"]) {
            const word = findChild(stone, name);
            const at = word.mapToItem(stone, 0, 0);
            verify(at.x >= 0 && at.x + word.width <= stone.width, name + " leaves the stone at " + at.x);
            verify(at.y + word.height <= stone.height + 2, name + " leaves the stone at " + at.y);
        }
    }

    SignalSpy {
        id: speeds

        signalName: "speed_changed"
    }

    SignalSpy {
        id: pauses

        signalName: "pause_toggled"
    }

    StateBook {
        id: book
    }

    Component {
        id: stone_component

        MapStone {
            y: 290
            facts: book
        }
    }
}
