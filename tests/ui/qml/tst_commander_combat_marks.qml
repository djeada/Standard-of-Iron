import QtQuick 2.15
import QtTest 1.15
import "../../../ui/qml" as UI

TestCase {
    id: testCase
    name: "CommanderCombatMarks"
    when: windowShown
    width: 800
    height: 600
    visible: true

    QtObject {
        id: projection
        property int tick: 0
        property bool ready: true
        property real topInset: 52
        property real bottomInset: 120
        function project(x, y, z) {
            return z < 0 ? null : Qt.point(x, y);
        }
    }

    QtObject {
        id: source
        property var rows: []
        function battle_marks() {
            return rows;
        }
    }

    UI.CommanderCombatMarks {
        id: marks
        anchors.fill: parent
        commander: source
        projector: projection
    }

    function hero(x, y, enemy, hits, hp) {
        return {
            "x": x,
            "y": y,
            "z": 1,
            "enemy": enemy,
            "hits": hits,
            "health": hp
        };
    }

    function init() {
        source.rows = [];
        projection.ready = true;
        marks.visible = true;
    }

    function test_opponents_separate_and_show_the_right_health() {
        source.rows = [hero(402, 310, false, 1, 0.25), hero(398, 310, true, 3, 0.75)];
        compare(marks.placements.length, 2);
        const a = findChild(marks, "commanderCrest0");
        const b = findChild(marks, "commanderCrest1");
        verify(b.x + b.width <= b.mark.anchorX);
        verify(a.x >= a.mark.anchorX);
        compare(a.y, b.y);
        compare(a.mark.hits, 1);
        compare(b.mark.hits, 3);
        verify(!Qt.colorEqual(a.ink, b.ink));
        verify(findChild(marks, "commanderCrestHealth1").width > 2 * findChild(marks, "commanderCrestHealth0").width);
        verify(!marks.enabled);
    }

    function test_crossing_and_stacked_units_keep_the_leaders_outside() {
        for (let dx of [-20, 0, 20]) {
            source.rows = [hero(400 + dx, 320, false, 1, 0.8), hero(400 - dx, 319, true, 2, 0.5)];
            const left = marks.placements[dx <= 0 ? 0 : 1];
            const right = marks.placements[dx <= 0 ? 1 : 0];
            verify(left.left + marks.badgeWidth <= left.anchorX);
            verify(right.left >= right.anchorX);
        }
        source.rows = [hero(389, 310, false, 1, 1), hero(389, 310, false, 2, 1)];
        compare(marks.placements.length, 2);
        verify(marks.placements[1].top + marks.badgeHeight < marks.placements[0].top);
    }

    function test_projection_clips_offscreen_and_hidden_fighters() {
        source.rows = [hero(4, 201, false, 2, 1), hero(798, 202, true, 0, 1), hero(-5, 200, false, 1, 1), hero(100, 54, true, 2, 1), hero(400, 560, true, 0, 1), {
                "x": 400,
                "y": 200,
                "z": -1
            }];
        compare(marks.placements.length, 2);
        verify(marks.placements[0].left >= 0);
        verify(marks.placements[1].left + marks.badgeWidth <= marks.width);
        source.rows[0].x = 412;
        projection.tick++;
        tryCompare(marks.placements[0], "anchorX", 412);
        projection.ready = false;
        compare(marks.placements.length, 0);
        projection.ready = true;
        marks.visible = false;
        compare(marks.placements.length, 0);
    }
}
