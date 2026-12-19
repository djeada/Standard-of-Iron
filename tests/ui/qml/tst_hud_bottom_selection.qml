import QtQuick 2.15
import QtTest 1.15
import StandardOfIron.Core 1.0 as Core
import StandardOfIron.Design 1.0
import "../../../ui/qml"

TestCase {
    id: testCase

    name: "HudBottomSelection"
    when: windowShown
    width: 1280
    height: Metrics.bottomBarHeight(720, false)
    visible: true

    property var panel: null

    QtObject {
        id: game

        signal selected_units_changed
        signal order_feedback(string kind, bool accepted, string message, string failure)

        property int guardToggles: 0
        property var orders: ({
                "action_states": function () {
                    return ({});
                },
                "guard": function () {
                    game.guardToggles++;
                }
            })
        property var activity: null
        property var production: null
        property var placement: null
        property var commander: null
        property var tutorial: null
        property var selected_player_state: null

        property QtObject selected_units_model: QtObject {
            property int rows: 0
            property var groups: []

            signal modelReset
            signal dataChanged

            function rowCount() {
                return rows;
            }

            function grouped_by_type() {
                return groups;
            }
        }

        function select(count, groups) {
            selected_units_changed();
            selected_units_model.rows = count;
            selected_units_model.groups = groups;
            selected_units_model.modelReset();
        }
    }

    function troops(count, health) {
        return [{
                "typeKey": "swordsman",
                "name": "Swordsman",
                "nation": "carthage",
                "count": count,
                "woundedCount": 0,
                "soldiers": 0,
                "maxSoldiers": 0,
                "health": health,
                "stamina": 1,
                "canRun": true
            }];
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

    function selectionZone() {
        var found = collect(panel, function (item) {
                return item.objectName === "selectionZone";
            });
        compare(found.length, 1, "expected one selection zone");
        return found[0];
    }

    function init() {
        Core.UiPreferences.reset_to_defaults();
        game.guardToggles = 0;
        game.selected_units_model.rows = 0;
        game.selected_units_model.groups = [];
        panel = hudComponent.createObject(testCase);
        verify(panel !== null, "the bottom HUD was not created");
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

    function test_guard_placement_cancellation_and_release() {
        panel.has_movable_units = true;
        var modes = [];
        panel.command_mode_changed.connect(function (mode) {
                modes.push(mode);
            });
        function pressGuard(active, placing, mixed) {
            panel.action_states = {
                "guard": {
                    "enabled": true,
                    "active": active,
                    "placing": placing,
                    "mixed": mixed
                }
            };
            verify(panel.invoke_command_by_id("guard"));
        }
        pressGuard(false, false, false);
        pressGuard(false, true, false);
        pressGuard(false, false, true);
        compare(game.guardToggles, 0);
        pressGuard(true, false, false);
        compare(game.guardToggles, 1);
        compare(modes, ["guard", "normal", "guard", "normal"]);
    }

    function test_selection_zone_shows_troops_once_the_model_refreshes() {
        compare(selectionZone().unitCount, 0);
        verify(selectionZone().empty);
        game.select(13, troops(13, 1));
        compare(panel.selection_count, 13, "the HUD kept the selection it read before the model refreshed");
        compare(selectionZone().unitCount, 13);
        verify(!selectionZone().empty, "the SELECTION zone still shows its empty prompt");
        compare(selectionZone().groups.length, 1);
    }

    function test_selection_zone_follows_model_data_updates() {
        game.select(13, troops(13, 1));
        compare(panel.selection_groups[0].health, 1);
        game.selected_units_model.groups = troops(13, 0.25);
        game.selected_units_model.dataChanged();
        compare(panel.selection_groups[0].health, 0.25, "health and activity in the SELECTION zone went stale");
    }

    function bannerText() {
        var found = collect(panel, function (item) {
                return item.objectName === "commandBannerText";
            });
        compare(found.length, 1, "expected one command banner text");
        return found[0].text;
    }

    function test_the_command_banner_confirms_an_accepted_move() {
        panel.has_movable_units = true;
        compare(bannerText(), "Orders ready");
        game.order_feedback("move", true, "Move", "");
        verify(bannerText().indexOf("Move") >= 0, "the banner did not confirm the move order: " + bannerText());
        game.order_feedback("move", false, "Cannot reach that spot.", "unreachable");
        verify(bannerText().indexOf("Cannot reach that spot.") >= 0, "the banner did not say why the order was refused: " + bannerText());
        tryCompare(panel, "recent_order_text", "", 6000, "the order confirmation never cleared");
        compare(bannerText(), "Orders ready");
    }

    Component {
        id: hudComponent

        HUDBottom {
            anchors.fill: parent
        }
    }
}
