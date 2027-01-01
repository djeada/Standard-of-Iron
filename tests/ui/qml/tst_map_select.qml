import QtQuick 2.15
import QtTest 1.15
import StandardOfIron 1.0
import "../../../ui/qml"
import StandardOfIron.Core 1.0

TestCase {
    id: testCase

    name: "MapSelect"
    when: windowShown
    width: 1280
    height: 800
    visible: true

    readonly property var two_slot_map: [{
            "name": "Forest Battlefield",
            "description": "Two active players.",
            "path": "assets/maps/forest.json",
            "playerCount": 2,
            "soloPlayable": false,
            "player_ids": [1, 2]
        }]

    readonly property var solo_map: [{
            "name": "Iron Sepulcher Watch",
            "description": "Scripted opposition.",
            "path": "assets/maps/sepulcher.json",
            "playerCount": 1,
            "soloPlayable": true,
            "player_ids": [1]
        }]

    function make_screen(maps) {
        var screen = screenComponent.createObject(testCase, {
                "maps_model": maps
            });
        verify(screen !== null, "MapSelect failed to instantiate");
        wait(50);
        screen.select_map(0);
        return screen;
    }

    function test_player_maps_switch_and_refresh_clear_stale_paths() {
        var screen = make_screen(two_slot_map);
        var local = [{
                "name": "My battlefield",
                "path": "/tmp/player/map-custom.json",
                "player_ids": [1, 2],
                "playerCount": 2
            }];
        screen.choose_catalog(true);
        screen.player_maps = local;
        tryCompare(screen, "selected_map_path", local[0].path);
        verify(screen.can_start());
        screen.player_maps = [];
        screen.choose_catalog(true);
        compare(screen.selected_map_path, "");
        verify(!screen.can_start());
        screen.choose_catalog(false);
        tryCompare(screen, "selected_map_path", two_slot_map[0].path);
        screen.destroy();
    }

    function test_new_map_uses_settings_and_seats_the_requested_players() {
        var screen = make_screen(two_slot_map);
        var dialog = findChild(screen, "skirmishMapGenerator");
        verify(dialog);
        var saved;
        dialog.setup = {
            "save_generated_map": function (map) {
                saved = map;
                return {
                    "name": map.name,
                    "path": "generated-1.json",
                    "playerCount": 4
                };
            }
        };
        mouseClick(findChild(screen, "skirmishNewMap"));
        tryCompare(dialog, "opened", true);
        compare(dialog.players, 2);
        compare(dialog.barracks, 4);
        findChild(dialog.contentItem, "generatorSize").selected = 0;
        findChild(dialog.contentItem, "generatorPlayers").selected = 2;
        findChild(dialog.contentItem, "generatorNeutral").selected = 1;
        var seed = findChild(dialog.contentItem, "generatorSeed");
        var generate = findChild(dialog.footer, "generateMap");
        seed.text = "";
        verify(!generate.enabled);
        var chart = findChild(dialog.contentItem, "generatorPreview");
        compare(chart.battlefield, null);
        seed.text = "1234";
        var first = JSON.stringify(chart.battlefield);
        dialog.reroll();
        var second = seed.text;
        verify(second !== "1234");
        verify(JSON.stringify(chart.battlefield) !== first);
        mouseClick(findChild(dialog.contentItem, "generatorPrevious"));
        compare(JSON.stringify(chart.battlefield), first);
        mouseClick(findChild(dialog.contentItem, "generatorNext"));
        compare(seed.text, second);
        dialog.browse(true);
        var roads = JSON.stringify(chart.battlefield.roads);
        findChild(dialog.contentItem, "generatorWoodland").selected = 2;
        findChild(dialog.contentItem, "generatorTime").selected = 3;
        compare(chart.battlefield.environment.start_time, 17);
        verify(chart.battlefield.biome.forest_density > 1);
        compare(JSON.stringify(chart.battlefield.roads), roads);
        verify(saved === undefined, "previewing must not write any files");
        mouseClick(findChild(dialog.contentItem, "generatorCamp3"));
        compare(dialog.startingPlayer, 3);
        var chosen = JSON.stringify(chart.battlefield);
        mouseClick(generate);
        tryCompare(dialog, "visible", false);
        compare(JSON.stringify(saved), chosen);
        compare(saved.grid.width, 240);
        compare(saved.biome.seed, 1234);
        compare(saved.structures.length, 5);
        compare(saved.structures.filter(s => s.player_id === 0).length, 1);
        compare(screen.map_count, 2);
        compare(screen.maps_model.length, 1);
        compare(screen.selected_map_index, 1);
        compare(screen.selected_map_path, "generated-1.json");
        compare(screen.player_configs.length, 4);
        compare(screen.roster.human_seat.player_id, 3);
        verify(screen.can_start() && screen.can_observe());
        screen.select_generated_map({
                "path": "generated-2.json",
                "playerCount": 2
            });
        compare(screen.map_count, 2);
        compare(screen.selected_map_path, "generated-2.json");
        compare(screen.player_configs.length, 2);
        screen.select_map(0);
        compare(screen.selected_map_path, two_slot_map[0].path);
        screen.destroy();
    }

    function test_new_map_random_choices_replay_the_same_world() {
        var screen = make_screen(two_slot_map);
        var dialog = findChild(screen, "skirmishMapGenerator");
        dialog.open();
        tryCompare(dialog, "opened", true);
        var seed = findChild(dialog.contentItem, "generatorSeed");
        var biome = findChild(dialog.contentItem, "generatorBiome");
        var landscape = findChild(dialog.contentItem, "generatorLandscape");
        seed.text = "48264";
        landscape.selected = 3;
        compare(dialog.draft.rivers.length, 2);
        compare(dialog.draft.bridges.length, 4);
        landscape.selected = 4;
        verify(dialog.draft.terrain.filter(t => t.type === "mountain").length >= 9);
        biome.selected = 5;
        landscape.selected = 5;
        var world = JSON.stringify(dialog.draft);
        dialog.reroll();
        dialog.browse(true);
        compare(JSON.stringify(dialog.draft), world);
        biome.selected = dialog.biomeIndex;
        landscape.selected = dialog.landscapeIndex;
        compare(JSON.stringify(dialog.draft), world);
        dialog.close();
        screen.destroy();
    }

    function test_pin_restores_settings_camp_and_seed_history() {
        var screen = make_screen(two_slot_map);
        var dialog = findChild(screen, "skirmishMapGenerator");
        dialog.open();
        tryCompare(dialog, "opened", true);
        var seed = findChild(dialog.contentItem, "generatorSeed");
        var players = findChild(dialog.contentItem, "generatorPlayers");
        var landscape = findChild(dialog.contentItem, "generatorLandscape");
        var pin = findChild(dialog.footer, "generatorPin");
        var swap = findChild(dialog.footer, "generatorSwap");
        seed.text = "1234";
        dialog.reroll();
        players.selected = 4;
        landscape.selected = 5;
        mouseClick(findChild(dialog.contentItem, "generatorCamp6"));
        var first = JSON.stringify(dialog.draft);
        mouseClick(pin);
        verify(!swap.enabled);
        players.selected = 0;
        compare(dialog.startingPlayer, 0);
        landscape.selected = 4;
        dialog.reroll();
        var second = JSON.stringify(dialog.draft);
        mouseClick(swap);
        compare(JSON.stringify(dialog.draft), first);
        compare(landscape.selected, 5);
        compare(dialog.startingPlayer, 6);
        mouseClick(swap);
        compare(JSON.stringify(dialog.draft), second);
        compare(dialog.startingPlayer, 0);
        mouseClick(swap);
        dialog.browse(true);
        compare(seed.text, "1234");
        mouseClick(pin);
        compare(dialog.pinned, null);
        dialog.close();
        screen.destroy();
    }

    function test_generated_starts_leave_neutral_objectives_unclaimed() {
        var screen = make_screen(two_slot_map);
        screen.select_generated_map({
                "path": "generated-1.json",
                "playerCount": 2,
                "preferHomeBases": true
            });
        // The vacant toll is further from the human than the CPU's own camp.
        var bases = JSON.parse(JSON.stringify(four_bases));
        bases[1].previewX = 0.25;
        bases[1].previewY = 0.75;
        screen.map_bases = bases;
        screen.reseat_bases();
        compare(screen.roster.get(0).baseKey, "p1_barracks");
        compare(screen.roster.get(1).baseKey, "p2_barracks");
        screen.roster.choose_human_slot(2);
        compare(screen.roster.get(0).baseKey, "p2_barracks");
        compare(screen.roster.get(1).baseKey, "p1_barracks");
        screen.set_player_base(0, "north_toll_barracks");
        compare(screen.roster.get(0).baseKey, "north_toll_barracks");
        screen.destroy();
    }

    function test_new_map_failure_and_cancel_leave_the_selection_intact() {
        var screen = make_screen(two_slot_map);
        var dialog = findChild(screen, "skirmishMapGenerator");
        dialog.setup = {
            "save_generated_map": function () {
                return {
                    "error": "No space"
                };
            }
        };
        dialog.open();
        tryCompare(dialog, "opened", true);
        dialog.generate();
        compare(dialog.problem, "No space");
        verify(dialog.visible);
        keyClick(Qt.Key_Escape);
        tryCompare(dialog, "visible", false);
        compare(screen.selected_map_path, two_slot_map[0].path);
        compare(screen.map_count, 1);
        screen.destroy();
    }

    function test_replacing_the_catalog_at_the_same_index_refreshes_the_match() {
        var screen = make_screen(two_slot_map);
        screen.maps_model = solo_map;
        tryCompare(screen, "selected_map_path", solo_map[0].path);
        compare(screen.map_slots, [1]);
        compare(screen.player_configs.length, 1);
        verify(screen.can_start());
        verify(!screen.can_observe());
        screen.maps_model = [];
        tryCompare(screen, "selected_map_path", "");
        compare(screen.roster.count, 0);
        verify(!screen.can_start());
        screen.destroy();
    }

    function test_displaced_player_does_not_take_a_retained_slot() {
        var screen = make_screen([{
                    "path": "original.json",
                    "player_ids": [1, 2, 3]
                }, {
                    "path": "replacement.json",
                    "player_ids": [2, 3, 5]
                }]);
        screen.add_cpu();
        screen.cycle_player_difficulty(1);
        screen.select_map(1);
        compare(screen.roster.get(0).player_id, 5);
        compare(screen.roster.get(1).player_id, 2);
        compare(screen.roster.get(1).difficulty, "hard");
        compare(screen.roster.get(2).player_id, 3);
        screen.destroy();
    }

    function test_slot_fallback_leaves_authored_map_data_unchanged() {
        var map = {
            "path": "without-ids.json",
            "player_ids": [],
            "playerCount": 2
        };
        var screen = make_screen([map]);
        compare(screen.map_slots, [1, 2]);
        compare(map.player_ids.length, 0);
        screen.destroy();
    }

    function test_selecting_a_two_slot_map_seats_a_human_and_an_opponent() {
        var screen = make_screen(two_slot_map);
        compare(screen.roster.count, 2, "one human and one CPU should be seated");
        var human = screen.roster.get(0);
        var cpu = screen.roster.get(1);
        verify(human.isHuman, "the first seat belongs to the player");
        verify(!cpu.isHuman, "the second seat belongs to the AI");
        compare(human.player_id, 1);
        compare(cpu.player_id, 2);
        verify(human.team_id !== cpu.team_id, "the default seats must oppose each other");
        compare(screen.validation_error, "", "a default two-player setup is startable");
        verify(screen.can_start());
        screen.destroy();
    }

    function test_team_controls_fit_the_roster_data() {
        return [{
                "tag": "720p",
                "width": 1280,
                "height": 720
            }, {
                "tag": "compact",
                "width": 1024,
                "height": 640
            }, {
                "tag": "stacked",
                "width": 900,
                "height": 600
            }];
    }

    function test_team_controls_fit_the_roster(data) {
        var frame = createTemporaryObject(frameComponent, testCase, {
                "width": data.width,
                "height": data.height
            });
        var screen = createTemporaryObject(screenComponent, frame, {
                "maps_model": two_slot_map
            });
        waitForRendering(screen);
        screen.select_map(0);
        var roster = findChild(screen, "skirmishRoster");
        verify(roster);
        tryCompare(roster, "count", 2);
        tryVerify(function () {
                return roster.contentHeight > 0 && roster.height > 0;
            });
        if (data.width >= 1024)
            verify(roster.contentHeight <= roster.height, "both starting seats must fit");
        var seats = findCards(screen);
        compare(seats.length, 2);
        for (var i = 0; i < seats.length; ++i) {
            var team = findChild(seats[i], "skirmishTeam");
            verify(team && team.width > 0 && team.height > 0);
            var edge = team.mapToItem(seats[i], team.width, team.height);
            verify(edge.x <= seats[i].width, "the team's control was clipped on the right");
            verify(edge.y <= seats[i].height, "the team's control was clipped below its seat");
        }
    }

    function test_team_numbers_start_at_one_and_stay_within_the_roster() {
        var screen = make_screen(two_slot_map);
        var seen = [];
        for (var step = 0; step < 4; step++) {
            var team = screen.roster.get(0).team_id;
            verify(team >= 0 && team < 2, "a two-player match only offers two teams, saw " + team);
            if (seen.indexOf(team) === -1)
                seen.push(team);
            compare(screen.roster.get(0).teamIcon, Theme.teamIcons[team + 1], "the team mark must match the team number");
            screen.cycle_player_team(0);
        }
        compare(seen.length, 2, "cycling must reach every team");
        screen.destroy();
    }

    function test_the_match_receives_real_team_numbers_so_team_one_is_a_side() {
        var screen = make_screen(two_slot_map);
        var configs = screen.get_player_configs();
        compare(configs[0].team_id, 1, "Team I must reach the match as team 1; team 0 means no side at all");
        compare(configs[1].team_id, 2);
        screen.cycle_player_team(1);
        configs = screen.get_player_configs();
        compare(configs[0].team_id, configs[1].team_id, "seats on the same chip share a side");
        verify(configs[1].team_id > 0, "an allied seat must never be sent as team 0");
        screen.destroy();
    }

    function test_dropping_the_opponent_blocks_the_start_on_a_versus_map() {
        var screen = make_screen(two_slot_map);
        screen.toggle_player_enabled(1);
        compare(screen.enabled_player_count(), 1);
        verify(!screen.can_start(), "a versus map cannot start with a single player");
        verify(screen.validation_error !== "", "the reason must be shown to the player");
        screen.toggle_player_enabled(1);
        verify(screen.can_start(), "re-enabling the opponent restores a startable match");
        compare(screen.validation_error, "");
        screen.destroy();
    }

    readonly property var four_bases: [{
            "key": "p1_barracks",
            "name": "South-West",
            "defaultPlayerId": 1,
            "previewX": 0.15,
            "previewY": 0.85
        }, {
            "key": "p2_barracks",
            "name": "North-East",
            "defaultPlayerId": 2,
            "previewX": 0.85,
            "previewY": 0.15
        }, {
            "key": "north_toll_barracks",
            "name": "North Toll",
            "defaultPlayerId": 0,
            "previewX": 0.5,
            "previewY": 0.2
        }, {
            "key": "south_toll_barracks",
            "name": "South Toll",
            "defaultPlayerId": 0,
            "previewX": 0.5,
            "previewY": 0.8
        }]

    function seated_screen() {
        var screen = make_screen(two_slot_map);
        screen.map_bases = four_bases;
        screen.reseat_bases();
        return screen;
    }

    function test_each_seat_opens_on_the_base_the_map_authored_for_it() {
        var screen = seated_screen();
        compare(screen.roster.get(0).baseKey, "p1_barracks", "slot one should open on its own camp");
        compare(screen.roster.get(1).baseKey, "p2_barracks", "slot two should open on its own camp");
        compare(screen.roster.get(0).baseName, "South-West", "the chip has to name the base");
        compare(screen.validation_error, "", "the authored seating is startable");
        screen.destroy();
    }

    function test_cycling_a_base_only_ever_lands_on_a_free_one() {
        var screen = seated_screen();
        var taken = screen.roster.get(1).baseKey;
        for (var step = 0; step < 6; step++) {
            screen.cycle_player_base(0);
            var mine = screen.roster.get(0).baseKey;
            verify(mine !== "", "a seat must never be left without a base");
            verify(mine !== taken, "cycling handed a seat a base another player holds");
            compare(screen.roster.get(1).baseKey, taken, "cycling one seat moved another");
        }
        screen.destroy();
    }

    function test_claiming_a_held_base_swaps_the_two_seats() {
        var screen = seated_screen();
        screen.set_player_base(0, "p2_barracks");
        compare(screen.roster.get(0).baseKey, "p2_barracks", "the claim did not go through");
        compare(screen.roster.get(1).baseKey, "p1_barracks", "the displaced seat was left without a base");
        compare(screen.validation_error, "", "a swap must leave the match startable");
        screen.destroy();
    }

    function test_a_map_marker_seats_the_highlighted_player() {
        var screen = seated_screen();
        screen.focus_player(1);
        screen.claim_base("south_toll_barracks");
        compare(screen.roster.get(1).baseKey, "south_toll_barracks", "the marker did not reseat the highlighted seat");
        compare(screen.roster.get(0).baseKey, "p1_barracks", "the marker reseated the wrong player");
        screen.destroy();
    }

    function test_a_dropped_seat_cannot_be_the_one_a_marker_reseats() {
        var screen = seated_screen();
        screen.focus_player(1);
        screen.toggle_player_enabled(1);
        screen.claim_base("north_toll_barracks");
        compare(screen.roster.get(1).baseKey, "p2_barracks", "a seat out of the battle was reseated");
        compare(screen.roster.get(0).baseKey, "north_toll_barracks", "the marker did not fall through to a seated player");
        screen.destroy();
    }

    function test_the_chosen_base_travels_with_the_match_configuration() {
        var screen = seated_screen();
        screen.set_player_base(0, "north_toll_barracks");
        var configs = screen.get_player_configs();
        compare(configs.length, 2);
        compare(configs[0].baseKey, "north_toll_barracks", "the match was started without the chosen base");
        compare(configs[1].baseKey, "p2_barracks");
        screen.destroy();
    }

    function test_a_seat_without_a_base_cannot_start_the_match() {
        var screen = seated_screen();
        screen.apply_base(0, "");
        verify(!screen.can_start(), "a match started with a player who has no camp");
        verify(screen.validation_error !== "", "the reason must be shown to the player");
        screen.destroy();
    }

    function test_moving_the_human_seat_takes_its_camp_along() {
        var screen = seated_screen();
        screen.cycle_human_slot();
        compare(screen.roster.get(0).player_id, 2, "the human did not move slot");
        compare(screen.roster.get(0).baseKey, "p2_barracks", "moving seat left the human at the old camp");
        compare(screen.roster.get(1).baseKey, "p1_barracks", "the displaced CPU did not take the vacated camp");
        screen.destroy();
    }

    function findCards(item, found) {
        var out = found !== undefined ? found : [];
        if (item === null || item === undefined)
            return out;
        var kids = item.children;
        for (var i = 0; i < kids.length; ++i) {
            if (kids[i].objectName === "rosterSeatCard")
                out.push(kids[i]);
            testCase.findCards(kids[i], out);
        }
        return out;
    }

    function test_seat_columns_line_up_between_the_player_and_the_opponent() {
        var screen = make_screen(two_slot_map);
        waitForRendering(screen);
        if (screen.stack_seat_controls)
            skip("the stacked layout wraps its controls");
        var cards = testCase.findCards(screen);
        compare(cards.length, 2);
        var mine = findChild(cards[0], "skirmishTeam");
        var theirs = findChild(cards[1], "skirmishTeam");
        fuzzyCompare(mine.mapToItem(cards[0], 0, 0).x, theirs.mapToItem(cards[1], 0, 0).x, 1, "the team column drifted between seats");
        var difficulty = findChild(cards[0], "skirmishDifficulty");
        compare(difficulty.opacity, 0, "the player has no difficulty to show");
        verify(!difficulty.enabled, "the player's empty difficulty place took clicks");
        screen.destroy();
    }

    function test_a_dropped_seat_looks_dropped_whoever_owns_it() {
        var screen = make_screen(two_slot_map);
        wait(50);
        var cards = testCase.findCards(screen);
        compare(cards.length, 2, "every seat needs a card to read");
        var humanCard = cards[0];
        var cpuCard = cards[1];
        verify(findChild(humanCard, "rosterSeatFace").selected && !findChild(cpuCard, "rosterSeatFace").selected, "the human seat should stand out while it is in the battle");
        screen.toggle_player_enabled(0);
        screen.toggle_player_enabled(1);
        wait(50);
        cards = testCase.findCards(screen);
        compare(cards[0].opacity, cards[1].opacity, "a dropped human seat stayed brighter than a dropped CPU seat");
        compare(findChild(cards[0], "rosterSeatFace").selected, findChild(cards[1], "rosterSeatFace").selected, "a dropped human seat kept its chosen face");
        screen.destroy();
    }

    function test_a_two_camp_map_can_be_observed_without_touching_the_roster() {
        var screen = make_screen(two_slot_map);
        verify(screen.can_observe(), "a two camp battlefield should be watchable");
        var watched = [];
        screen.observe_requested.connect(function (path) {
                watched.push(path);
            });
        screen.observe_selection();
        compare(watched.length, 1, "the observe button did not ask for a match");
        compare(watched[0], two_slot_map[0].path);
        compare(screen.roster.count, 2, "observing must not disturb the roster");
        verify(screen.roster.get(0).isHuman, "observing must not unseat the player");
        screen.destroy();
    }

    function test_economy_only_uses_the_human_seat_without_losing_the_battle_roster() {
        var screen = seated_screen();
        screen.cycle_player_difficulty(1);
        var opponent = screen.roster.get(1).difficulty;
        screen.focus_player(1);
        var toggle = findChild(screen, "economyOnly");
        verify(toggle && toggle.visible);
        mouseClick(toggle);
        verify(screen.economy_only);
        verify(screen.can_start());
        verify(!screen.can_observe());
        compare(screen.focused_player_index, 0);
        compare(screen.enabled_player_count(), 1);
        compare(Object.keys(screen.base_owner_map()).length, 1);
        screen.claim_base("p2_barracks");
        var launches = [];
        screen.map_chosen.connect(function (path, configs, options) {
                launches.push({
                        "path": path,
                        "configs": configs,
                        "options": options
                    });
            });
        screen.accept_selection();
        compare(launches.length, 1);
        verify(launches[0].options.economy_only);
        compare(launches[0].configs.length, 1);
        verify(launches[0].configs[0].isHuman);
        compare(launches[0].configs[0].baseKey, "p2_barracks");
        compare(launches[0].configs[0].commanderTroop, "");
        mouseClick(toggle);
        verify(screen.can_observe());
        verify(screen.can_start());
        compare(screen.player_configs.length, 2);
        compare(screen.player_configs[1].difficulty, opponent);
        compare(screen.player_configs[1].baseKey, "p1_barracks");
        screen.destroy();
    }

    function test_economy_only_uses_a_human_even_if_dropped_and_still_requires_a_base() {
        var screen = seated_screen();
        screen.toggle_player_enabled(0);
        verify(!screen.can_start());
        screen.economy_only = true;
        verify(screen.can_start());
        verify(screen.player_configs[0].isHuman);
        screen.apply_base(0, "");
        verify(!screen.can_start());
        screen.economy_only = false;
        verify(!screen.can_start());
        verify(!screen.roster.get(0).isEnabled);
        screen.destroy();
    }

    function test_a_solo_battlefield_cannot_be_observed() {
        var screen = make_screen(solo_map);
        verify(!screen.can_observe(), "a one camp battlefield has nothing to watch");
        var watched = [];
        screen.observe_requested.connect(function (path) {
                watched.push(path);
            });
        screen.observe_selection();
        compare(watched.length, 0, "a solo map started an observed match anyway");
        screen.destroy();
    }

    function test_putting_both_players_on_one_team_blocks_the_start() {
        var screen = make_screen(two_slot_map);
        screen.cycle_player_team(1);
        compare(screen.roster.get(0).team_id, screen.roster.get(1).team_id, "both seats now share a team");
        verify(!screen.can_start(), "a match needs two sides");
        verify(screen.validation_error !== "");
        screen.destroy();
    }

    function test_a_scripted_map_starts_with_a_single_player() {
        var screen = make_screen(solo_map);
        compare(screen.roster.count, 1, "a one-slot map seats only the player");
        verify(screen.can_start(), "scripted opposition allows a solo start");
        compare(screen.validation_error, "");
        screen.destroy();
    }

    function test_adding_a_cpu_stops_at_the_last_authored_slot() {
        var screen = make_screen(two_slot_map);
        screen.add_cpu();
        compare(screen.roster.count, 2, "the map only authors two slots");
        screen.destroy();
    }

    function test_moving_seats_swaps_the_player_with_the_slot_holder() {
        var screen = make_screen(two_slot_map);
        screen.cycle_human_slot();
        var human = screen.roster.get(0);
        var cpu = screen.roster.get(1);
        compare(human.player_id, 2, "the player took the second slot");
        compare(cpu.player_id, 1, "the AI inherited the vacated slot");
        verify(human.isHuman);
        verify(!cpu.isHuman);
        verify(screen.can_start(), "swapping seats keeps the match startable");
        screen.destroy();
    }

    function test_each_opponent_seat_carries_its_own_difficulty() {
        var screen = make_screen(two_slot_map);
        compare(screen.roster.get(1).difficulty, DifficultyCatalog.defaultId, "an opponent starts on the remembered preset");
        screen.cycle_player_difficulty(1);
        compare(screen.roster.get(1).difficulty, "hard", "cycling walks past normal to hard");
        screen.cycle_player_difficulty(1);
        compare(screen.roster.get(1).difficulty, "very_hard");
        screen.cycle_player_difficulty(1);
        compare(screen.roster.get(1).difficulty, "easy", "cycling wraps round to easy");
        screen.destroy();
    }

    function test_the_human_seat_has_no_difficulty_of_its_own() {
        var screen = make_screen(two_slot_map);
        screen.cycle_player_difficulty(0);
        var configs = screen.get_player_configs();
        compare(configs.length, 2);
        compare(configs[0].difficulty, "", "the player is never given a difficulty");
        screen.destroy();
    }

    function test_the_chosen_difficulty_reaches_the_launch_configs() {
        var screen = make_screen(two_slot_map);
        screen.cycle_player_difficulty(1);
        var configs = screen.get_player_configs();
        compare(configs[1].difficulty, "hard", "the opponent's preset travels with its slot");
        screen.cycle_player_color(1);
        screen.cycle_player_team(1);
        compare(screen.get_player_configs()[1].difficulty, "hard", "changing another setting keeps the preset");
        screen.destroy();
    }

    function test_clearing_the_selection_empties_the_roster() {
        var screen = make_screen(two_slot_map);
        screen.select_map(-1);
        compare(screen.roster.count, 0);
        verify(!screen.can_start());
        screen.destroy();
    }

    readonly property var battlefield_list: [{
            "name": "Four Rivers",
            "path": "assets/maps/four.json",
            "playerCount": 4,
            "soloPlayable": false,
            "player_ids": [1, 2, 3, 4]
        }, {
            "name": "Three Hills",
            "path": "assets/maps/three.json",
            "playerCount": 3,
            "soloPlayable": false,
            "player_ids": [1, 2, 3]
        }, {
            "name": "Forest Battlefield",
            "path": "assets/maps/forest.json",
            "playerCount": 2,
            "soloPlayable": false,
            "player_ids": [1, 2]
        }, {
            "name": "Iron Sepulcher Watch",
            "path": "assets/maps/sepulcher.json",
            "playerCount": 1,
            "soloPlayable": true,
            "player_ids": [1]
        }]

    function test_added_cpus_fill_the_smaller_side() {
        var screen = make_screen(battlefield_list);
        compare(screen.roster.count, 2);
        screen.add_cpu();
        screen.add_cpu();
        compare(screen.roster.count, 4, "you and three CPUs");
        var sides = [0, 0];
        for (var i = 0; i < screen.roster.count; ++i)
            sides[screen.roster.get(i).team_id]++;
        compare(sides[0], 2, "a four-seat field defaults to two against two, not you alone against three");
        compare(sides[1], 2);
        screen.destroy();
    }

    function test_switching_battlefields_keeps_the_order_of_battle() {
        var screen = make_screen(battlefield_list);
        screen.add_cpu();
        compare(screen.roster.count, 3, "you and two CPUs");
        screen.cycle_player_team(2);
        screen.cycle_player_team(2);
        screen.cycle_player_difficulty(1);
        screen.cycle_player_nation(2);
        var teams = [screen.roster.get(0).team_id, screen.roster.get(1).team_id, screen.roster.get(2).team_id];
        var nation = screen.roster.get(2).nationId;
        var commander = screen.roster.get(2).commanderTroop;
        var colour = screen.roster.get(1).colorIndex;
        var difficulty = screen.roster.get(1).difficulty;
        screen.select_map(1);
        compare(screen.roster.count, 3, "a three-slot battlefield seats all three");
        compare([screen.roster.get(0).team_id, screen.roster.get(1).team_id, screen.roster.get(2).team_id], teams, "teams survive the switch");
        compare(screen.roster.get(2).nationId, nation);
        compare(screen.roster.get(2).commanderTroop, commander);
        compare(screen.roster.get(1).colorIndex, colour);
        compare(screen.roster.get(1).difficulty, difficulty);
        verify(screen.roster.get(0).isHuman);
        screen.select_map(2);
        compare(screen.roster.count, 2, "a two-slot battlefield keeps as many seats as it holds");
        compare(screen.roster.get(1).difficulty, difficulty, "the first CPU keeps its settings");
        verify(screen.roster.get(1).team_id < 2, "teams are clamped to what the roster can field");
        compare(screen.roster.get(1).player_id, 2);
        screen.select_map(3);
        compare(screen.roster.count, 1, "a solo battlefield seats only you");
        screen.select_map(0);
        compare(screen.roster.count, 2, "a versus battlefield brings back an opponent");
        screen.destroy();
    }

    function test_carried_seats_take_slots_the_new_map_actually_has() {
        var screen = make_screen(battlefield_list);
        screen.add_cpu();
        screen.add_cpu();
        compare(screen.roster.count, 4);
        screen.select_map(1);
        var ids = [];
        for (var i = 0; i < screen.roster.count; ++i) {
            var id = screen.roster.get(i).player_id;
            verify([1, 2, 3].indexOf(id) !== -1, "seat " + i + " was given slot " + id);
            verify(ids.indexOf(id) === -1, "slot " + id + " was handed out twice");
            ids.push(id);
        }
        compare(ids.length, 3);
        screen.destroy();
    }

    readonly property var two_nations: [{
            "id": "carthage",
            "name": "Carthaginian Empire"
        }, {
            "id": "roman_republic",
            "name": "Roman Republic"
        }]

    function test_an_unpicked_colour_follows_the_nation_in_both_directions() {
        var screen = make_screen(two_slot_map);
        screen.available_nations = two_nations;
        screen.set_player_color(1, 4);
        screen.roster.setProperty(0, "nationId", "carthage");
        screen.cycle_player_nation(0);
        compare(screen.roster.get(0).colorIndex, 0);
        compare(screen.roster.get(0).colorPicked, false);
        screen.cycle_player_nation(0);
        compare(screen.roster.get(0).colorIndex, 6);
        compare(screen.roster.get(0).colorPicked, false);
        screen.destroy();
    }

    function test_changing_nation_keeps_the_players_colour() {
        var screen = make_screen(two_slot_map);
        screen.available_nations = two_nations;
        screen.roster.setProperty(0, "nationId", "carthage");
        screen.set_player_color(0, 3);
        screen.set_player_color(1, 4);
        screen.cycle_player_nation(0);
        compare(screen.roster.get(0).nationId, "roman_republic");
        compare(screen.roster.get(0).colorIndex, 3, "a nation change must not recolour a player whose colour is free");
        screen.cycle_player_nation(0);
        compare(screen.roster.get(0).colorIndex, 3);
        screen.destroy();
    }

    function test_the_map_names_the_new_nation_when_the_colour_stays() {
        var screen = make_screen(two_slot_map);
        screen.available_nations = two_nations;
        screen.roster.setProperty(0, "nationId", "carthage");
        screen.set_player_color(0, 3);
        screen.set_player_color(1, 4);
        screen.focus_player(0);
        compare(screen.player_configs[0].nationId, "carthage");
        screen.cycle_player_nation(0);
        compare(screen.player_configs[0].nationId, "roman_republic");
        compare(screen.focused_seat_summary().nationId, "roman_republic");
        screen.destroy();
    }

    function test_changing_nation_moves_the_colour_only_off_a_collision() {
        var screen = make_screen(two_slot_map);
        screen.available_nations = two_nations;
        screen.roster.setProperty(0, "nationId", "carthage");
        screen.set_player_color(1, 1);
        screen.roster.setProperty(0, "colorIndex", 1);
        screen.roster.setProperty(0, "colorHex", Theme.playerColors[1].hex);
        screen.cycle_player_nation(0);
        verify(screen.roster.get(0).colorIndex !== screen.roster.get(1).colorIndex, "two seats must not share a colour after the nation change");
        compare(screen.roster.get(1).colorIndex, 1, "the other seat keeps its colour");
        screen.destroy();
    }

    function test_colour_selection_keeps_every_seat_distinct() {
        var seats = Theme.playerColors.length + 1;
        var ids = [];
        for (var i = 1; i <= seats; i++)
            ids.push(i);
        var screen = make_screen([{
                    "name": "Custom battlefield",
                    "path": "assets/maps/custom.json",
                    "playerCount": seats,
                    "player_ids": ids
                }]);
        for (var seat = 2; seat < seats; seat++)
            screen.add_cpu();
        compare(screen.roster.count, seats);
        var humanColour = screen.roster.get(0).colorHex;
        screen.set_player_color(0, screen.roster.get(1).colorIndex);
        compare(screen.roster.get(0).colorHex, humanColour);
        screen.cycle_player_color(0);
        var seen = [];
        for (var index = 0; index < seats; index++) {
            var hex = screen.roster.get(index).colorHex;
            verify(/^#[0-9a-f]{6}$/i.test(hex));
            verify(!seen.includes(hex), "two seats share " + hex);
            seen.push(hex);
        }
        screen.destroy();
    }

    readonly property var city_map: [{
            "name": "Rome",
            "description": "An authored Roman city against a Punic camp.",
            "path": "assets/maps/map_rome.json",
            "playerCount": 2,
            "soloPlayable": false,
            "player_ids": [1, 2],
            "city_nations": {
                "1": "roman_republic"
            }
        }]

    function test_a_side_holding_an_authored_city_keeps_the_city_nation() {
        var screen = make_screen(city_map);
        screen.available_nations = two_nations;
        screen.initialize_players(screen.selected_map_data);
        compare(screen.roster.get(0).player_id, 1);
        compare(screen.roster.get(0).nationId, "roman_republic", "the city side opens as the city's nation");
        screen.cycle_player_nation(0);
        compare(screen.roster.get(0).nationId, "roman_republic", "the city side's nation cannot be cycled away");
        var cpuNation = screen.roster.get(1).nationId;
        screen.cycle_player_nation(1);
        verify(screen.roster.get(1).nationId !== cpuNation, "a side without a city still picks freely");
        screen.cycle_human_slot();
        compare(screen.roster.get(1).player_id, 1, "the AI inherited the city slot");
        compare(screen.roster.get(1).nationId, "roman_republic", "whoever holds the city plays its nation");
        screen.destroy();
    }

    Component {
        id: frameComponent

        Item {
        }
    }

    Component {
        id: screenComponent

        MapSelect {
        }
    }
}
