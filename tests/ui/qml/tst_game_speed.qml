import QtQuick 2.15
import QtTest 1.15
import StandardOfIron.Core 1.0 as Core
import StandardOfIron.Design 1.0
import "../../../ui/qml"

TestCase {
    id: testCase

    name: "GameSpeed"
    when: windowShown
    width: 1280
    height: 200
    visible: true

    function makeTop(props) {
        return topComponent.createObject(testCase, props);
    }

    function collectMarks(item, marks) {
        for (var i = 0; i < item.children.length; ++i) {
            var child = item.children[i];
            if (!child.visible)
                continue;
            if (child instanceof IronHudIcon)
                marks[child.iconId] = child;
            collectMarks(child, marks);
        }
    }

    function test_top_marks_share_one_size_and_colour_data() {
        return [{
                "tag": "wide",
                "width": 1600,
                "scale": 1
            }, {
                "tag": "compact",
                "width": 1000,
                "scale": 1
            }, {
                "tag": "narrow",
                "width": 800,
                "scale": 1
            }, {
                "tag": "narrowLarge",
                "width": 800,
                "scale": 2
            }, {
                "tag": "scaled",
                "width": 1280,
                "scale": 1.25
            }, {
                "tag": "large",
                "width": 1280,
                "scale": 2
            }];
    }

    function test_top_marks_share_one_size_and_colour(data) {
        var savedScale = Core.UiPreferences.uiScale;
        try {
            Core.UiPreferences.uiScale = data.scale;
            var top = createTemporaryObject(topComponent, testCase, {
                    "width": data.width,
                    "height": 240
                });
            verify(top !== null);
            waitForRendering(top);
            var marks = {};
            collectMarks(top, marks);
            var expected = ["pause", "follow", "reset", "camera", "help", "gold", "food", "wood", "stone", "iron", "economy", "population", "builder", "rally", "defeated"];
            if (!top.compact)
                expected.push("human", "ai");
            for (var id of expected) {
                var mark = marks[id];
                verify(!!mark, id + " is missing");
                compare(mark.width, Metrics.iconMedium, id);
                compare(mark.height, Metrics.iconMedium, id);
                compare(mark.tint, Theme.accent, id);
                verify(mark.monochrome, id);
                var pos = mark.mapToItem(top, 0, 0);
                verify(pos.x >= 0 && pos.x + mark.width <= data.width, id + " clipped at " + pos.x);
                verify(pos.y >= 0 && pos.y + mark.height <= top.barHeight, id + " clipped at " + pos.y);
            }
            top.game_is_paused = true;
            compare(marks.pause.iconId, "play");
            compare(marks.pause.width, Metrics.iconMedium);
        } finally {
            Core.UiPreferences.uiScale = savedScale;
        }
    }

    function test_the_bar_offers_three_and_four_times_speed() {
        var top = makeTop({
                "width": testCase.width,
                "height": testCase.height
            });
        wait(50);
        var options = top.speedOptions;
        verify(options.length >= 5);
        compare(options[0], 0.5);
        compare(options[options.length - 1], 4);
        verify(options.indexOf(3) !== -1);
        verify(options.indexOf(4) !== -1);
        top.destroy();
    }

    function test_speeds_are_labelled_without_trailing_noise() {
        var top = makeTop({});
        compare(top.speed_label(0.5), "0.5×");
        compare(top.speed_label(1), "1×");
        compare(top.speed_label(3), "3×");
        compare(top.speed_label(4), "4×");
        top.destroy();
    }

    function test_the_compact_selector_points_at_the_live_speed() {
        var top = makeTop({});
        var labels = top.speed_labels();
        compare(labels.length, top.speedOptions.length);
        for (var i = 0; i < top.speedOptions.length; ++i) {
            compare(top.speed_index(top.speedOptions[i]), i);
            compare(labels[i], top.speed_label(top.speedOptions[i]));
        }
        top.destroy();
    }

    function test_an_unlisted_speed_still_resolves_to_a_selector_entry() {
        var top = makeTop({});
        compare(top.speed_index(0), 0);
        compare(top.speed_index(99), top.speedOptions.length - 1);
        compare(top.speed_index(2.9), top.speedOptions.indexOf(3));
        top.destroy();
    }

    function test_pausing_does_not_hide_which_speed_is_active() {
        var top = makeTop({
                "width": testCase.width,
                "height": testCase.height,
                "current_speed": 3
            });
        wait(50);
        var running = testCase.findSpeedButtons(top);
        verify(running.length === top.speedOptions.length);
        compare(testCase.litSpeed(running), "3×");
        top.game_is_paused = true;
        wait(50);
        var paused = testCase.findSpeedButtons(top);
        compare(testCase.litSpeed(paused), "3×");
        top.destroy();
    }

    function collectCounters(item, found) {
        for (var i = 0; i < item.children.length; ++i) {
            var child = item.children[i];
            if (child instanceof IronResourceCounter && EconomyGuide.resourceOrder.indexOf(child.iconId) >= 0)
                found.push(child);
            collectCounters(child, found);
        }
        return found;
    }

    // The bar measures its counters while it folds and unfolds, so a counter
    // must outlive every change of view and width.
    function test_the_counters_outlive_a_visit_to_the_commander() {
        var top = createTemporaryObject(topComponent, testCase, {
                "width": 1600,
                "height": 240
            });
        verify(top !== null);
        waitForRendering(top);
        var counters = collectCounters(top, []);
        compare(counters.length, EconomyGuide.resourceOrder.length);
        for (var width of [1600, 1280, 1000, 800, 500]) {
            top.width = width;
            for (var visit = 0; visit < 3; ++visit) {
                top.directControl = true;
                wait(20);
                verify(!counters[0].visible);
                top.directControl = false;
                wait(20);
                var now = collectCounters(top, []);
                compare(now.length, counters.length);
                for (var i = 0; i < now.length; ++i) {
                    verify(now[i] === counters[i], width + " rebuilt " + counters[i]);
                    verify(now[i].visible);
                }
            }
        }
    }

    function findSpeedButtons(top) {
        var found = [];
        testCase.collectSpeedButtons(top, found);
        return found;
    }

    function collectSpeedButtons(item, found) {
        for (var i = 0; i < item.children.length; ++i) {
            var child = item.children[i];
            if (child.objectName === "speedButton")
                found.push(child);
            testCase.collectSpeedButtons(child, found);
        }
    }

    function litSpeed(buttons) {
        var lit = buttons.filter(function (button) {
                return button.lit;
            });
        compare(lit.length, 1, "Exactly one speed stays lit");
        return lit[0].text;
    }

    Component {
        id: topComponent

        HUDTop {
        }
    }
}
