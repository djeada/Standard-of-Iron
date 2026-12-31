import QtQuick 2.15
import QtQuick.Window 2.15
import QtTest 1.15
import StandardOfIron.Core 1.0 as Core
import StandardOfIron.Design 1.0
import "../../../ui/qml"

// The low wall at the foot of the screen: what stands on it, that it never runs off the
// screen, and that the field beside it stays open.
TestCase {
    id: testCase

    name: "Wall"
    when: windowShown
    width: 1280
    height: 720
    visible: true

    property var wall: null
    property var book: null

    QtObject {
        id: game

        signal selected_units_changed
        signal order_feedback(string kind, bool accepted, string message, string failure)

        property int guard_toggles: 0
        property var states: ({})
        property var orders: ({
                "action_states": function () {
                    return game.states;
                },
                "guard": function () {
                    game.guard_toggles++;
                }
            })
        property QtObject activity: QtObject {
            property var inspect_target: null
            property var selection_target: null
        }
        property var production: null
        property var placement: null
        property var commander: null
        property var tutorial: null
        property var selected_player_state: ({
                "resources": {}
            })

        property ListModel selected_units_model: ListModel {
            property var groups: []

            signal modelReset

            function rowCount() {
                return count;
            }

            function grouped_by_type() {
                return groups;
            }
        }

        function select(squads, soldiers, name) {
            selected_units_model.clear();
            for (var i = 0; i < squads; ++i)
                selected_units_model.append({
                        "unit_id": i + 1,
                        "unit_type": "swordsman",
                        "name": name || "Hastati",
                        "nation": "roman_republic",
                        "soldiers": soldiers,
                        "max_soldiers": 18,
                        "health_ratio": soldiers / 18,
                        "stamina_ratio": 1,
                        "can_run": true,
                        "activity": "idle",
                        "activity_state": "",
                        "veteran": false
                    });
            selected_units_model.groups = squads === 0 ? [] : [{
                    "typeKey": "swordsman",
                    "name": name || "Hastati",
                    "nation": "roman_republic",
                    "count": squads,
                    "soldiers": soldiers * squads,
                    "maxSoldiers": 18 * squads,
                    "health": soldiers / 18,
                    "stamina": 1,
                    "canRun": true
                }];
            wall.has_movable_units = squads > 0;
            selected_units_changed();
            selected_units_model.modelReset();
        }
    }

    Component {
        id: wallComponent

        HUDBottom {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: standing_height

            facts: StateBook {
            }
        }
    }

    function state(eligible, more) {
        return Object.assign({
                "enabled": eligible > 0,
                "active": false,
                "mixed": false,
                "placing": false,
                "passive": false,
                "eligibleCount": eligible,
                "activeCount": 0,
                "readyCount": eligible,
                "detail": ({})
            }, more || {});
    }

    function orders(ids) {
        const states = {};
        for (let id of ids)
            states[id] = state(1);
        return states;
    }

    readonly property var soldier_orders: ["attack", "guard", "patrol", "hold", "stop"]
    readonly property var builder_orders: ["guard", "patrol", "stop", "build", "collect", "auto_gather", "repair", "dismantle"]

    function poll(states) {
        game.states = states;
        book.update_action_states();
    }

    function stones(prefix) {
        const found = [];
        const walk = item => {
            for (let i = 0; i < item.children.length; ++i) {
                const child = item.children[i];
                if (child.objectName && child.objectName.startsWith(prefix) && child.visible)
                    found.push(child);
                walk(child);
            }
        };
        walk(wall);
        return found;
    }

    function stone(name) {
        return stones(name).find(item => item.objectName === name) || null;
    }

    function right_end() {
        return stones("").filter(item => item.words !== undefined).reduce((end, item) => Math.max(end, item.mapToItem(wall, item.width, 0).x), 0);
    }

    function init() {
        Core.UiPreferences.reset_to_defaults();
        game.guard_toggles = 0;
        game.states = {};
        wall = wallComponent.createObject(testCase);
        verify(wall !== null, "the wall was not built");
        book = findChild(wall, "orderBook");
        game.select(0, 0);
        waitForRendering(wall);
    }

    function cleanup() {
        wall.destroy();
        wall = null;
        game.production = null;
        game.placement = null;
        testCase.Window.window.width = testCase.width = 1280;
        testCase.Window.window.height = testCase.height = 720;
        wait(0);
    }

    function cleanupTestCase() {
        Core.UiPreferences.reset_to_defaults();
    }

    function test_empty_hands_leave_the_field_open() {
        const low = wall.height - 6;
        verify(wall.blocks_pointer(30, low), "the map stone lets clicks through");
        verify(!wall.blocks_pointer(wall.width - 30, low), "the open field takes no clicks");
        compare(stones("order_").length, 0);
        game.select(2, 18);
        poll(orders(soldier_orders));
        tryVerify(() => stones("order_").length === 5);
        const attack = stone("order_attack");
        const at = attack.mapToItem(wall, attack.width / 2, attack.height / 2);
        verify(wall.blocks_pointer(at.x, at.y), "an order lets clicks through to the field");
    }

    function test_orders_and_map_stay_put_when_the_selection_changes() {
        game.select(1, 18);
        poll(orders(soldier_orders));
        tryVerify(() => stone("order_guard") !== null);
        waitForRendering(wall);
        const first = stone("order_guard").mapToItem(wall, 0, 0);
        const zone = wall.map_zone;
        game.select(6, 12, "Craftsman");
        poll(orders(builder_orders));
        tryVerify(() => stone("order_collect") !== null);
        waitForRendering(wall);
        compare(stone("order_guard").mapToItem(wall, 0, 0), first);
        compare(wall.map_zone, zone);
        game.select(14, 18);
        poll(orders(soldier_orders.concat(["formation", "aura", "rally"])));
        tryVerify(() => stone("order_rally") !== null);
        waitForRendering(wall);
        compare(stone("order_guard").mapToItem(wall, 0, 0), first);
        compare(wall.map_zone, zone);
    }

    function test_nothing_runs_off_the_screen_data() {
        return [{
                "tag": "a_few_squads",
                "squads": 6,
                "scale": 1,
                "name": "Hastati"
            }, {
                "tag": "long_names",
                "squads": 6,
                "scale": 1,
                "name": "Karthagische Schwertkämpfer"
            }, {
                "tag": "large_interface",
                "squads": 5,
                "scale": 1.5,
                "name": "Hastati"
            }, {
                "tag": "an_army",
                "squads": 14,
                "scale": 1,
                "name": "Hastati"
            }];
    }

    function test_nothing_runs_off_the_screen(data) {
        Core.UiPreferences.uiScale = data.scale;
        game.select(data.squads, 18, data.name);
        poll(orders(soldier_orders.concat(["lead_commander", "formation", "divide", "join", "rally", "aura"])));
        tryVerify(() => stones("order_").length === 11);
        tryVerify(() => right_end() <= wall.width, 1000, "the last stone ends at " + right_end() + " of " + wall.width);
        for (let order of stones("order_"))
            tryVerify(() => !order.cut_off, 500, order.objectName + " cuts off '" + order.words + "' or '" + order.small_words + "' at " + order.width + " units " + order.unit + " fold " + wall.fold);
    }

    // The stones take their measure from the height of the window.
    function resize(width, height) {
        testCase.Window.window.width = width;
        testCase.Window.window.height = height;
        testCase.width = width;
        testCase.height = height;
        tryCompare(wall, "width", width);
        tryVerify(() => Math.abs(wall.natural_unit - WallStyle.unit_for(height)) < 0.001, 1000, "the stones measure " + wall.natural_unit + " in a window " + testCase.Window.window.height + " high");
    }

    readonly property var field_works: ["barricade", "spikes", "snare_trap", "burning_oil", "incendiary_barrel"]

    function builder_at_work(more) {
        const crew = {
            "has_builder": true,
            "nation_id": "roman_republic",
            "buildable_items": ["home", "farm", "barracks", "defense_tower", "marketplace", "temple", "wall_segment", "wall_gate", "wall_ladder", "catapult", "ballista", "ram", "siege_tower", "fabrica", "castra"].concat(more)
        };
        game.production = {
            "has_selected_type": type => type === "builder",
            "unit_info": () => ({}),
            "selected_state": () => null,
            "selected_temple_state": () => null,
            "selected_home_state": () => null,
            "selected_hiring_state": () => null,
            "selected_research_state": () => ({}),
            "selected_farm_state": () => ({}),
            "selected_marketplace_state": () => null,
            "selected_builder_state": () => crew,
            "marketplace_allies": () => []
        };
        game.placement = {
            "get_construction_info": () => ({
                        "resource_costs": {
                            "wood": 100,
                            "stone": 60
                        },
                        "build_time": 45,
                        "crew_required": 0
                    }),
            "is_placing_construction": false
        };
        game.select(1, 3, "Builder");
        poll(orders(builder_orders));
        wall.selection_tick += 1;
        wall.current_command_mode = "build";
        tryVerify(() => wall.offers_open && wall.offer_keys.length === crew.buildable_items.length, 1000, "a crew offers " + wall.offer_keys.length + " buildings");
        wait(200);
    }

    function test_every_building_stands_there_at_one_size_data() {
        const rows = [];
        for (const [width, height, scale] of [[1280, 720, 1], [1280, 720, 1.5], [1920, 1080, 1], [2560, 1440, 1]])
            for (const more of [[], field_works])
                rows.push({
                        "tag": width + "x" + height + " at " + scale + ", " + (15 + more.length) + " kinds",
                        "width": width,
                        "height": height,
                        "scale": scale,
                        "more": more
                    });
        return rows;
    }

    function test_every_building_stands_there_at_one_size(data) {
        Core.UiPreferences.uiScale = data.scale;
        resize(data.width, data.height);
        builder_at_work(data.more);
        const offers = stones("offer_");
        compare(offers.length, 15 + data.more.length, "only " + offers.map(offer => offer.objectName).join(", "));
        const taken = [];
        for (const offer of offers) {
            const at = offer.mapToItem(wall, 0, 0);
            compare(Qt.size(offer.width, offer.height), Qt.size(offers[0].width, offers[0].height), offer.objectName);
            verify(at.x >= 0 && at.x + offer.width <= wall.width + 1 && at.y >= -1, offer.objectName + " stands at " + at + " on a wall of " + wall.width + " x " + wall.height);
            verify(!offer.cut_off, offer.objectName + " cuts off '" + offer.words + "'");
            verify(wall.blocks_pointer(at.x + offer.width / 2, at.y + offer.height / 2), offer.objectName + " lets clicks through to the field");
            for (const other of taken)
                verify(Math.abs(other.x - at.x) > offer.width - 1 || Math.abs(other.y - at.y) > offer.height - 1, offer.objectName + " covers another");
            taken.push(at);
        }
    }

    function test_the_menu_opens_in_the_rows_it_keeps() {
        builder_at_work(field_works);
        const grid = findChild(wall, "offerGrid");
        const rows = grid.rows;
        verify(rows > 1, "twenty kinds stand in " + rows + " row");
        for (let i = 0; i < 2; ++i) {
            wall.current_command_mode = "normal";
            verify(!wall.offers_open);
            wait(50);
            wall.current_command_mode = "build";
            verify(wall.offers_open);
            compare(grid.rows, rows, "the first picture shows other rows");
            wait(50);
            compare(grid.rows, rows);
        }
    }

    function test_no_order_hangs_in_the_air() {
        game.select(1, 3, "Builder");
        poll(orders(builder_orders));
        tryVerify(() => stones("order_").length === builder_orders.length);
        const tiles = stones("order_").concat(stones("bare_stone"));
        for (const order of stones("order_")) {
            const foot = order.y + order.height;
            verify(foot === order.parent.height || tiles.some(under => under.x === order.x && under.y === foot), order.objectName + " has nothing under it");
        }
        verify(!wall.blocks_pointer(wall.width - 30, wall.height - 6));
    }

    // Whatever is decided about the length must not depend on what stands there already.
    function test_the_wall_comes_to_rest_data() {
        return test_nothing_runs_off_the_screen_data();
    }

    function test_the_wall_comes_to_rest(data) {
        Core.UiPreferences.uiScale = data.scale;
        game.select(data.squads, 18, data.name);
        poll(orders(soldier_orders.concat(["lead_commander", "formation", "divide", "join", "rally", "aura", "heal"])));
        wait(100);
        const seen = {};
        for (let i = 0; i < 12; ++i) {
            wall.lay_stones();
            wait(10);
            seen[wall.fold + " " + wall.shrink.toFixed(3) + " " + Math.round(right_end())] = true;
        }
        compare(Object.keys(seen).length, 1, "the wall swings: " + Object.keys(seen).join(" | "));
    }

    function test_a_click_held_through_a_refresh_still_lands() {
        game.select(1, 12);
        poll(orders(builder_orders));
        tryVerify(() => stone("order_collect") !== null);
        wait(50);
        const collect = stone("order_collect");
        const taken = createTemporaryQmlObject("import QtTest 1.15; SignalSpy { signalName: 'taken' }", testCase);
        taken.target = collect;
        mousePress(collect, collect.width / 2, collect.height / 2);
        for (let i = 0; i < 3; ++i) {
            wait(60);
            poll(orders(builder_orders));
        }
        mouseRelease(collect, collect.width / 2, collect.height / 2);
        compare(stone("order_collect"), collect, "a refresh rebuilt the stone");
        compare(taken.count, 1);
    }

    function test_an_order_nobody_can_carry_out_takes_no_stone() {
        game.select(1, 12);
        poll(orders(builder_orders));
        tryVerify(() => stone("order_build") !== null);
        compare(stone("order_attack"), null);
        compare(stone("order_roll_stones"), null);
        poll(orders(builder_orders.concat(["roll_stones"])));
        tryVerify(() => stone("order_roll_stones") !== null);
    }

    function test_a_blocked_order_says_why_and_stands_bare() {
        game.select(1, 18);
        poll(Object.assign(orders(soldier_orders), {
                    "guard": state(1, {
                            "enabled": false
                        })
                }));
        tryVerify(() => stone("order_guard") !== null);
        wait(50);
        const guard = stone("order_guard");
        verify(!guard.possible);
        mouseClick(guard, guard.width / 2, guard.height / 2);
        const line = findChild(wall, "wallLine");
        tryVerify(() => line.visible && line.text !== "" && line.refused);
        compare(game.guard_toggles, 0);
    }

    function test_guard_is_chosen_put_away_and_lifted() {
        game.select(1, 18);
        const modes = [];
        wall.command_mode_changed.connect(mode => modes.push(mode));
        const press = more => {
            poll({
                    "guard": state(1, more)
                });
            verify(wall.invoke_command_by_id("guard"));
        };
        press({});
        press({
                "placing": true
            });
        press({
                "mixed": true
            });
        compare(game.guard_toggles, 0);
        press({
                "active": true
            });
        compare(game.guard_toggles, 1);
        compare(modes, ["guard", "normal", "guard", "normal"]);
    }

    // The men who set off are the answer; only a refusal needs words.
    function test_the_line_over_the_wall_speaks_when_an_order_is_refused() {
        game.select(1, 18);
        const line = findChild(wall, "wallLine");
        verify(!line.visible);
        wall.refuse("Cannot reach that spot.");
        verify(line.text.includes("Cannot reach that spot."));
        verify(line.refused);
        tryCompare(line, "visible", false, 6000);
    }

    function test_a_long_name_takes_two_lines_and_not_the_wall() {
        game.select(1, 18, "Karthagische Schwertkämpfer");
        tryVerify(() => stones("groupStone_").length === 1);
        const squad = stones("groupStone_")[0];
        verify(squad.two_lines);
        verify(!findChild(squad, "wallInscription").flanked);
        tryVerify(() => squad.width <= Math.max(squad.most_width + 30, squad.least_width) * squad.unit, 500, "the stone is " + squad.width / squad.unit + " units long");
        verify(!squad.cut_off);
        game.select(1, 18, "Hastati");
        tryVerify(() => !stones("groupStone_")[0].two_lines);
        tryVerify(() => findChild(stones("groupStone_")[0], "wallInscription").flanked);
    }

    function test_the_names_of_a_mixed_army_are_written_out_data() {
        return [{
                "tag": "Carthage",
                "names": ["Phoenician Craftsman", "Citizen Infantry", "Balearic Slinger", "Hanno the Great"]
            }, {
                "tag": "Rome in German",
                "names": ["Marcus Claudius Marcellus", "Triarier", "Kretische Bogenschützen", "Karthagische Schwertkämpfer"]
            }];
    }

    function test_the_names_of_a_mixed_army_are_written_out(data) {
        const names = data.names;
        game.select(1, 18);
        game.selected_units_model.groups = names.map((name, index) => ({
                        "typeKey": "swordsman",
                        "name": name,
                        "nation": "carthage",
                        "count": 3,
                        "soldiers": 48,
                        "maxSoldiers": 48,
                        "health": 1
                    }));
        for (let i = 0; i < 6; ++i)
            game.selected_units_model.append({
                    "unit_id": 10 + i
                });
        game.selected_units_model.modelReset();
        poll(orders(soldier_orders.concat(["lead_commander", "formation", "build", "collect", "auto_gather", "repair", "dismantle", "divide", "rally", "aura"])));
        tryVerify(() => stones("groupStone_").length === 4 && stones("order_").length === 15);
        for (const scale of [1, 1.25, 1]) {
            Core.UiPreferences.uiScale = scale;
            // The stones are longer before the wall has found out how crowded it is.
            wait(100);
            for (const squad of stones("groupStone_"))
                tryVerify(() => !squad.cut_off, 500, "'" + squad.words + "' is cut off at " + squad.width + ", unit " + squad.unit);
        }
        tryVerify(() => right_end() <= wall.width);
    }

    function test_the_fallen_leave_empty_places() {
        game.select(1, 18);
        tryVerify(() => stones("groupStone_").length === 1);
        const squad = stones("groupStone_")[0];
        compare(squad.standing, squad.spots);
        game.select(1, 9);
        compare(squad.standing, squad.spots / 2);
        compare(squad.small_words, "9 of 18");
    }

    function test_whom_the_men_fight_stands_on_the_far_side_of_the_orders() {
        const enemy = {
            "valid": true,
            "isEnemy": true,
            "typeKey": "swordsman",
            "name": "Libyans",
            "nation": "carthage",
            "soldiers": 9,
            "maxSoldiers": 18,
            "health": 90,
            "maxHealth": 180,
            "healthRatio": 0.5
        };
        game.activity.inspect_target = enemy;
        tryVerify(() => stone("inspectedTroops") !== null);
        game.select(1, 18);
        poll(orders(soldier_orders));
        tryVerify(() => stones("order_").length === 5);
        compare(stone("inspectedTroops"), null, "what was clicked before is still shown");
        game.activity.selection_target = enemy;
        tryVerify(() => stone("inspectedTroops") !== null);
        const foe = stone("inspectedTroops");
        compare(foe.small_words, "9 of 18");
        compare(foe.standing, foe.spots / 2);
        tryVerify(() => foe.x >= stone("order_stop").x + stone("order_stop").width);
        verify(foe.x + foe.width <= wall.width);
        game.activity.selection_target = null;
        game.activity.inspect_target = null;
    }

    function test_facing_a_single_troop_has_its_own_name() {
        game.select(1, 18);
        poll({
                "formation": state(1)
            });
        compare(book.face_of(book.command_by_id("formation")).label, "Face troop");
        poll({
                "formation": state(3)
            });
        compare(book.face_of(book.command_by_id("formation")).label, "Formation");
    }

    function test_the_words_of_the_game_take_the_place_of_the_orders() {
        game.select(1, 18);
        poll(orders(soldier_orders));
        tryVerify(() => stones("order_").length === 5);
        wall.more_open = true;
        tryVerify(() => stone("moreStone_manual") !== null);
        compare(stones("order_").length, 0);
        const asked = createTemporaryQmlObject("import QtTest 1.15; SignalSpy { signalName: 'help_requested' }", testCase);
        asked.target = wall;
        const manual = stone("moreStone_manual");
        mouseClick(manual, manual.width / 2, manual.height / 2);
        compare(asked.count, 1);
        verify(!wall.more_open);
    }

    Component {
        id: loose_stone

        WallStone {
            sentence: true
            nation: "roman_republic"
            small_words: ""
        }
    }

    function test_a_long_task_is_written_smaller_before_it_is_cut() {
        for (const task of ["Töte den römischen Befehlshaber und nimm den Vorposten", "Cut timber for the sledges and break stone for the road"]) {
            const stone = createTemporaryObject(loose_stone, testCase, {
                    "unit": 0.68,
                    "words": task
                });
            stone.width = 284 * stone.unit;
            tryVerify(() => !stone.cut_off, 500, "'" + task + "' is cut off");
        }
    }

    function test_a_house_only_one_people_builds_keeps_its_look() {
        for (const [house, builders] of [["mercenary_camp", "carthage"], ["elephant_stables", "carthage"], ["castra", "rome"], ["fabrica", "rome"]])
            for (const nation of ["roman_republic", "carthage"])
                verify(WallStyle.picture("buildings/" + house, nation, false).endsWith("/" + house + "_" + builders + ".png"), house + " for " + nation);
        verify(WallStyle.picture("buildings/temple", "carthage", false).endsWith("/temple_carthage.png"));
    }

    function test_changing_bouts_keeps_the_foes_own_picture() {
        // The nation and figure bindings can update in either order.
        const hannibal = WallStyle.figure("carthage_sword_commander");
        const priest = WallStyle.figure("grave_priest");
        compare(WallStyle.picture(hannibal, "iron_sepulcher", false), WallStyle.picture(hannibal, "carthage", false));
        compare(WallStyle.picture(priest, "carthage", false), WallStyle.picture(priest, "iron_sepulcher", false));
    }
}
