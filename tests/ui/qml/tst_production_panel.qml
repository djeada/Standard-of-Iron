import QtQuick 2.15
import QtTest 1.15
import StandardOfIron.Design 1.0
import "../../../ui/qml"

TestCase {
    id: testCase

    name: "ProductionPanel"
    when: windowShown
    width: 480
    height: 640
    visible: true

    function makePanel(production, placement, playerState, panelWidth, panelHeight) {
        var panel = panelComponent.createObject(testCase, {
                "width": panelWidth !== undefined ? panelWidth : 420,
                "height": panelHeight !== undefined ? panelHeight : 600,
                "production": production !== undefined ? production : null,
                "placement": placement !== undefined ? placement : null,
                "player_state": playerState !== undefined ? playerState : null
            });
        verify(panel !== null, "the production panel was not created");
        wait(1);
        return panel;
    }

    QtObject {
        id: barracksProduction

        function has_selected_type(type) {
            return type === "barracks";
        }

        function selected_state() {
            return {
                "has_barracks": true,
                "produced_count": 3,
                "max_units": 500,
                "queue_size": 2,
                "in_progress": true,
                "production_queue": ["swordsman", "spearman"],
                "product_type": "archer",
                "manpower_available": 120,
                "build_time": 10,
                "time_remaining": 4.5,
                "nation_id": "roman_republic"
            };
        }

        function unit_info(unitType, nationId) {
            return {
                "cost": 50,
                "resource_costs": {
                    "food": 20
                },
                "build_time": 8,
                "display_name": unitType === "horse_swordsman" ? "Mounted Knight" : unitType.charAt(0).toUpperCase() + unitType.slice(1)
            };
        }
    }

    QtObject {
        id: fundedPlayer

        property var resources: ({
                "food": 500,
                "wood": 500,
                "stone": 500,
                "iron": 500,
                "gold": 500
            })
    }

    QtObject {
        id: templeProduction

        property string cancelledType: ""
        property int philosopherCount: 1
        property string templeNation: "roman_republic"

        function has_selected_type(type) {
            return type === "temple";
        }

        function selected_temple_state() {
            return {
                "has_temple": true,
                "healer_count": 2,
                "healer_limit": 2,
                "philosopher_count": philosopherCount,
                "philosopher_limit": 2,
                "production_queue": ["philosopher"],
                "queue_size": 1,
                "in_progress": true,
                "product_type": "healer",
                "time_remaining": 10,
                "build_time": 40,
                "manpower_available": 10,
                "max_units": 20,
                "nation_id": templeNation
            };
        }

        function unit_info(unitType, nationId) {
            return {
                "cost": 1,
                "resource_costs": {
                    "wood": 10,
                    "stone": 10,
                    "food": 15
                },
                "build_time": 30
            };
        }

        function cancel_temple_training(type) {
            cancelledType = type;
        }
    }

    function test_temple_shows_and_enforces_the_healer_cap() {
        var panel = testCase.makePanel(templeProduction, null, fundedPlayer);
        var labels = testCase.collect(panel, "templeHealerCount");
        compare(labels.length, 1);
        verify(labels[0].visible);
        compare(labels[0].Accessible.name, "Healers fielded or in training: 2 / 2");
        verify(labels[0].text.includes("2 / 2"));
        var state = panel.recruit_card_state(templeProduction.selected_temple_state(), {}, 1, "healer");
        compare(state.enabled, false);
        compare(state.reason, "Healer limit reached (2 / 2 fielded or in training)");
        var buttons = testCase.collect(panel, "cancelHealerTraining");
        compare(buttons.length, 1);
        verify(buttons[0].visible);
        buttons[0].clicked();
        compare(templeProduction.cancelledType, "healer");
        panel.destroy();
    }

    function test_philosopher_hotkey_and_cap_are_independent_of_healers() {
        var panel = testCase.makePanel(templeProduction, null, fundedPlayer, 350, 172);
        var cards = testCase.collect(panel, "recruitCard_philosopher");
        compare(cards.length, 1);
        verify(cards[0].visible);
        verify(cards[0].is_enabled);
        var portraits = testCase.collect(cards[0], "recruitPortraitImage");
        compare(portraits.length, 1);
        tryCompare(portraits[0], "status", Image.Ready);
        verify(portraits[0].source.toString().endsWith("philosopher_rome.png"));
        var shortcut = findChild(panel, "templeHotkey_philosopher");
        compare(shortcut.text, "Alt+2");
        verify(shortcut.mapToItem(panel, 0, 0).x >= portraits[0].mapToItem(panel, portraits[0].width, 0).x);
        templeProduction.templeNation = "carthage";
        panel.selection_tick++;
        tryCompare(portraits[0], "status", Image.Ready);
        verify(portraits[0].source.toString().endsWith("philosopher_cartaghe.png"));
        templeProduction.templeNation = "roman_republic";
        verify(cards[0].tooltip_text.includes("research building upgrades"));
        var hint = testCase.collect(panel, "templeResearchHint")[0];
        verify(hint.mapToItem(panel, 0, hint.height).y <= panel.height - Metrics.space8, "The narrow temple panel clips the research hint");
        var orders = [];
        panel.recruit_unit.connect(function (type) {
                orders.push(type);
            });
        verify(panel.trigger_hotkey_slot(1, false));
        compare(orders.length, 1);
        compare(orders[0], "philosopher");
        templeProduction.philosopherCount = 2;
        panel.selection_tick++;
        tryCompare(cards[0], "is_enabled", false);
        verify(cards[0].card_state.reason.includes("Philosopher limit reached"));
        verify(panel.trigger_hotkey_slot(1, false));
        compare(orders.length, 1);
        var labels = testCase.collect(panel, "templePhilosopherCount");
        compare(labels.length, 1);
        verify(labels[0].text.includes("2 / 2"));
        var buttons = testCase.collect(panel, "cancelPhilosopherTraining");
        compare(buttons.length, 1);
        verify(buttons[0].visible);
        buttons[0].clicked();
        compare(templeProduction.cancelledType, "philosopher");
        templeProduction.philosopherCount = 1;
        panel.destroy();
    }

    QtObject {
        id: philosopherProduction

        property string requested: ""
        property int available: 1
        property var housing: ({})

        function has_selected_type(type) {
            return type === "philosopher";
        }

        function selected_research_state() {
            return {
                "nation_id": "roman_republic",
                "available": available,
                "duration": 30,
                "basic_capacity": 6,
                "upgraded_capacity": 9,
                "health_bonus": 25,
                "housing": housing,
                "masonry": {
                    "active": false,
                    "complete": false,
                    "elapsed": 0
                }
            };
        }

        function start_research(key) {
            requested = key;
        }
    }

    function test_philosopher_studies_shows_progress_and_resumes() {
        failOnWarning(/Unable to assign|TypeError|ReferenceError/);
        philosopherProduction.housing = {
            "active": false,
            "complete": false,
            "elapsed": 0
        };
        var panel = makePanel(philosopherProduction, null, fundedPlayer, 360, 190);
        verify(panel.has_content);
        const housing = collect(panel, "researchButton_housing")[0];
        const masonry = collect(panel, "researchButton_masonry")[0];
        verify(housing.visible && masonry.visible);
        housing.clicked();
        compare(philosopherProduction.requested, "housing");
        philosopherProduction.available = 0;
        philosopherProduction.housing = {
            "active": true,
            "selected": true,
            "complete": false,
            "elapsed": 12
        };
        panel.selection_tick++;
        const progress = collect(panel, "researchProgress_housing")[0];
        verify(progress.visible);
        fuzzyCompare(progress.value, 0.4, 0.001);
        verify(masonry.blocked);
        panel.trigger_hotkey_slot(1, false);
        compare(philosopherProduction.requested, "housing");
        philosopherProduction.available = 1;
        philosopherProduction.housing = {
            "active": false,
            "complete": false,
            "elapsed": 12
        };
        panel.selection_tick++;
        verify(housing.visible);
        compare(housing.text, "Resume · 18s");
        philosopherProduction.housing = {
            "active": false,
            "complete": true,
            "elapsed": 30
        };
        panel.selection_tick++;
        verify(collect(panel, "researchComplete_housing")[0].visible);
        verify(!housing.visible && !progress.visible);
        verify(panel.trigger_hotkey_slot(1, false));
        compare(philosopherProduction.requested, "masonry");
        panel.destroy();
    }

    function test_research_finishes_in_place_and_does_not_repeat() {
        failOnWarning(/Unable to assign|TypeError|ReferenceError|Binding loop/);
        philosopherProduction.housing = {
            "active": true,
            "selected": true,
            "complete": false,
            "elapsed": 29
        };
        var panel = makePanel(philosopherProduction, null, fundedPlayer, 340, 190);
        var upgrade = findChild(panel, "researchUpgrade_housing");
        var progress = findChild(panel, "researchProgress_housing");
        var masonry = findChild(panel, "researchButton_masonry");
        var result = findChild(panel, "researchComplete_housing");
        verify(!upgrade.running);
        var before = masonry.mapToItem(panel, 0, 0).y;
        philosopherProduction.housing = {
            "active": false,
            "complete": true,
            "elapsed": 30
        };
        panel.selection_tick++;
        compare(upgrade.running, !Motion.reducedMotion);
        compare(progress.value, 1);
        tryCompare(result, "visible", true);
        tryCompare(upgrade, "running", false);
        fuzzyCompare(masonry.mapToItem(panel, 0, 0).y, before, 1);
        panel.selection_tick++;
        verify(!upgrade.running);
        panel.destroy();
        var reopened = makePanel(philosopherProduction, null, fundedPlayer, 340, 190);
        verify(!findChild(reopened, "researchUpgrade_housing").running);
        verify(findChild(reopened, "researchComplete_housing").visible);
        reopened.destroy();
    }

    function test_an_empty_model_assigns_nothing_undefined_to_a_bool() {
        failOnWarning(/Unable to assign \[undefined\]/);
        var panel = testCase.makePanel(null, null, null);
        wait(1);
        panel.destroy();
    }

    function test_a_panel_with_no_selection_shows_no_production_state() {
        failOnWarning(/Unable to assign \[undefined\]/);
        var panel = testCase.makePanel(null, null, null);
        wait(1);
        verify(panel.width > 0, "the panel collapsed instead of laying out");
        panel.destroy();
    }

    function collect(item, objectName, found) {
        var out = found !== undefined ? found : [];
        if (item === null || item === undefined)
            return out;
        var kids = item.children;
        for (var i = 0; i < kids.length; ++i) {
            if (kids[i].objectName === objectName)
                out.push(kids[i]);
            testCase.collect(kids[i], objectName, out);
        }
        return out;
    }

    function test_the_recruitment_reserve_is_not_called_population() {
        var panel = testCase.makePanel(null, null, null);
        var labels = testCase.collect(panel, "barracksReserveLabel").concat(testCase.collect(panel, "templeReserveLabel"));
        compare(labels.length, 2, "both reserve readouts should be present");
        for (var i = 0; i < labels.length; ++i) {
            verify(labels[i].text.indexOf("reserve") !== -1, "a building reserve did not name itself: " + labels[i].text);
            verify(labels[i].text.indexOf("Population") === -1, "a building reserve still calls itself population: " + labels[i].text);
        }
        panel.destroy();
    }

    function test_barracks_cards_keep_complete_portraits_and_snap_by_rows() {
        var panel = testCase.makePanel(barracksProduction, null, fundedPlayer, 360, 172);
        tryCompare(panel, "has_barracks_selection", true);
        wait(20);
        var grids = testCase.collect(panel, "barracksRecruitGrid");
        compare(grids.length, 1, "the dedicated barracks recruit grid is missing");
        var grid = grids[0];
        verify(grid.clip, "recruitment must clip at complete row boundaries");
        compare(grid.snapMode, GridView.SnapToRow, "recruitment does not snap by complete rows");
        verify(grid.height >= grid.cellHeight, "the barracks did not reserve one complete recruit row");
        fuzzyCompare(grid.height / grid.cellHeight, Math.round(grid.height / grid.cellHeight), 0.01, "the recruit viewport exposes a partial card row");
        var portraits = testCase.collect(panel, "recruitPortraitImage");
        verify(portraits.length >= 2, "the first recruit row did not create its portraits");
        for (var i = 0; i < portraits.length; ++i) {
            compare(portraits[i].fillMode, Image.PreserveAspectFit, "a troop portrait can still crop its source art");
            verify(portraits[i].paintedWidth <= portraits[i].width + 0.5, "portrait art overran its horizontal bounds");
            verify(portraits[i].paintedHeight <= portraits[i].height + 0.5, "portrait art overran its vertical bounds");
        }
        var cards = testCase.collect(panel, "recruitCard_archer").concat(testCase.collect(panel, "recruitCard_swordsman"));
        verify(cards.length >= 2, "the first recruit row is incomplete");
        for (var c = 0; c < cards.length; ++c) {
            var position = cards[c].mapToItem(grid, 0, 0);
            if (position.y >= 0 && position.y < grid.height)
                verify(position.y + cards[c].height <= grid.height + 0.5, cards[c].objectName + " is cut by the resting viewport");
        }
        panel.destroy();
    }

    Component {
        id: panelComponent

        ProductionPanel {
        }
    }

    QtObject {
        id: builderProduction

        property string nation: "roman_republic"
        property var allowed: null

        function has_selected_type(type) {
            return type === "builder";
        }

        function selected_builder_state() {
            return {
                "in_progress": true,
                "gathering": true,
                "nation_id": nation,
                "buildable_items": allowed || Array.from(placementCatalogItems).filter(type => !(nation === "carthage" ? ["fabrica", "castra"] : ["mercenary_camp", "elephant_stables"]).includes(type)),
                "build_time": 10,
                "time_remaining": 4,
                "product_type": "collect_iron_ore"
            };
        }
    }

    QtObject {
        id: buildCosts

        function get_construction_info(type) {
            return {
                "resource_costs": type === "barracks" ? {
                    "wood": 125,
                    "stone": 100,
                    "food": 25,
                    "iron": 50,
                    "gold": 100
                } : {
                    "wood": 10
                },
                "build_time": 20
            };
        }
    }

    QtObject {
        id: buildingSelection

        property string type: "mercenary_camp"
        property string nation: "carthage"

        function has_selected_type(key) {
            return type === key;
        }

        function selected_structure_state() {
            return {
                "building_type": type,
                "nation_id": nation,
                "health": 850,
                "max_health": 1400
            };
        }

        function selected_hiring_state() {
            if (type === "mercenary_camp") {
                return {
                    "has_hiring": true,
                    "building_type": type,
                    "nation_id": nation,
                    "queue_limit": 1,
                    "offers": [{
                            "key": "gauls/swordsman",
                            "unit_type": "swordsman",
                            "nation_id": "gauls",
                            "display_name": "Gallic Warband",
                            "resource_costs": {
                                "gold": 110
                            },
                            "available": true,
                            "upkeep_per_minute": 7
                        }, {
                            "key": "iberians/swordsman",
                            "unit_type": "swordsman",
                            "nation_id": "iberians",
                            "display_name": "Iberian Scutarii",
                            "resource_costs": {
                                "gold": 130,
                                "food": 60,
                                "wood": 10,
                                "stone": 20,
                                "iron": 25
                            },
                            "available": false,
                            "blocked_reason": "Unavailable",
                            "upkeep_per_minute": 8
                        }]
                };
            }
            if (type === "elephant_stables") {
                return {
                    "has_hiring": true,
                    "building_type": type,
                    "nation_id": nation,
                    "in_progress": true,
                    "product_type": "elephant",
                    "product_nation": nation,
                    "production_queue": ["elephant"],
                    "queue_limit": 5,
                    "build_time": 20,
                    "time_remaining": 6,
                    "offers": [{
                            "key": "elephant",
                            "unit_type": "elephant",
                            "nation_id": nation,
                            "display_name": "War Elephant",
                            "resource_costs": {
                                "gold": 100,
                                "food": 80
                            },
                            "available": true
                        }]
                };
            }
            return {};
        }
    }

    function test_builder_hotkeys_follow_the_available_cards() {
        builderProduction.allowed = ["home", "farm", "barracks", "marketplace", "temple"];
        var panel = makePanel(builderProduction, buildCosts, fundedPlayer);
        var started = "";
        panel.builder_construction.connect(key => started = key);
        var tower = findChild(panel, "constructionCard_defense_tower");
        verify(!tower || !tower.visible);
        var temple = findChild(panel, "constructionCard_temple");
        verify(temple.visible);
        compare(temple.hotkey_text, "Alt+5");
        verify(panel.trigger_hotkey_slot(4, false));
        compare(started, "temple");
        verify(!panel.trigger_hotkey_slot(5, false));
        panel.destroy();
        builderProduction.allowed = null;
    }

    function test_mixed_construction_costs_keep_the_same_card_size() {
        builderProduction.nation = "roman_republic";
        var panel = makePanel(builderProduction, buildCosts, fundedPlayer, 255);
        var light = findChild(panel, "constructionCard_home");
        var heavy = findChild(panel, "constructionCard_barracks");
        verify(heavy !== null && light !== null);
        tryVerify(function () {
                return heavy.implicitHeight > light.implicitHeight;
            });
        compare(light.height, heavy.height);
        compare(light.width, heavy.width);
        verify(heavy.height >= heavy.implicitHeight, "the longer cost list must fit");
        var started = "";
        panel.builder_construction.connect(key => started = key);
        mouseClick(heavy);
        compare(started, "barracks");
        panel.destroy();
    }

    function test_selected_buildings_open_their_own_panel_data() {
        return [{
                "tag": "MercenaryCamp",
                "type": "mercenary_camp",
                "nation": "carthage"
            }, {
                "tag": "Stables",
                "type": "elephant_stables",
                "nation": "carthage"
            }, {
                "tag": "Fabrica",
                "type": "fabrica",
                "nation": "roman_republic"
            }, {
                "tag": "Castra",
                "type": "castra",
                "nation": "roman_republic"
            }, {
                "tag": "Tower",
                "type": "defense_tower",
                "nation": "carthage"
            }];
    }

    function test_selected_buildings_open_their_own_panel(data) {
        buildingSelection.type = data.type;
        buildingSelection.nation = data.nation;
        var panel = makePanel(buildingSelection, null, fundedPlayer);
        verify(panel.has_content);
        verify(!findChild(panel, "productionEmptyHint").visible);
        var expected = Icons.unit(data.type, data.nation).toString();
        tryVerify(function () {
                return collect(panel, "productionBuildingPortrait").some(p => p.visible && p.source.toString() === expected && p.status === Image.Ready);
            });
        panel.destroy();
    }

    function test_hiring_cards_keep_a_shared_size_and_the_right_recruit_key() {
        buildingSelection.type = "mercenary_camp";
        buildingSelection.nation = "carthage";
        var panel = makePanel(buildingSelection, null, fundedPlayer);
        var gallic = findChild(panel, "hiringOffer_gauls/swordsman");
        var iberian = findChild(panel, "hiringOffer_iberians/swordsman");
        verify(gallic !== null && iberian !== null);
        compare(gallic.width, iberian.width);
        compare(gallic.height, iberian.height);
        compare(gallic.effective_cost_pitch, iberian.effective_cost_pitch);
        compare(gallic.cost_list.length, 1);
        compare(iberian.cost_list.length, 5);
        tryCompare(findChild(gallic, "recruitPortraitImage"), "status", Image.Ready);
        tryCompare(findChild(iberian, "recruitPortraitImage"), "status", Image.Ready);
        var recruited = "";
        panel.recruit_unit.connect(key => recruited = key);
        mouseClick(iberian);
        compare(recruited, "");
        mouseClick(gallic);
        compare(recruited, "gauls/swordsman");
        panel.destroy();
    }

    function test_a_gathering_builder_can_still_open_a_build_card() {
        var panel = makePanel(builderProduction, null, fundedPlayer);
        var gathering = panel.construction_card_state({
                "in_progress": true,
                "gathering": true
            }, {
                "resource_costs": {}
            });
        verify(gathering.enabled, "a worker at an ore seam is not busy building");
        var building = panel.construction_card_state({
                "in_progress": true,
                "gathering": false
            }, {
                "resource_costs": {}
            }, "home");
        verify(building.enabled, "a busy crew queues the next structure instead of refusing it");
        var wall = panel.construction_card_state({
                "in_progress": true,
                "gathering": false
            }, {
                "resource_costs": {}
            }, "wall_segment");
        verify(!wall.enabled, "walls are planned, not queued; they wait for a free crew");
        verify(wall.reason.indexOf("busy") !== -1, wall.reason);
        panel.destroy();
    }

    QtObject {
        id: constructingProduction

        function has_selected_type(type) {
            return type === "builder";
        }

        function selected_builder_state() {
            return {
                "in_progress": true,
                "gathering": false,
                "build_time": 10,
                "time_remaining": 6,
                "product_type": "home"
            };
        }
    }

    function test_busy_builders_say_what_happens_to_a_new_site() {
        var idle = testCase.makePanel(builderProduction, null, fundedPlayer);
        var gatheringNotes = testCase.collect(idle, "builderBusyNote");
        compare(gatheringNotes.length, 1);
        verify(!gatheringNotes[0].visible, "a worker at an ore seam is not building; no hold notice");
        idle.destroy();
        var panel = testCase.makePanel(constructingProduction, null, fundedPlayer);
        var notes = testCase.collect(panel, "builderBusyNote");
        compare(notes.length, 1);
        verify(notes[0].visible, "a builder squad raising a Home greyed the grid out without a word");
        verify(notes[0].text.indexOf("busy") !== -1, "the notice must name the reason: " + notes[0].text);
        verify(notes[0].text.indexOf("queue") !== -1, "the notice must say what happens to a new site: " + notes[0].text);
        panel.destroy();
    }

    function test_the_builder_cards_fit_the_panel_width() {
        var panel = makePanel(builderProduction, null, fundedPlayer, 380);
        var grid = findChild(panel, "builderCardGrid");
        verify(grid !== null, "the builder card grid was not found");
        verify(grid.width <= grid.parent.width + 0.5, "the builder grid is " + grid.width + " px wide in a " + grid.parent.width + " px column; the outer cards' costs get clipped");
        panel.destroy();
    }

    function test_siege_cards_explain_when_the_selected_crew_is_too_small() {
        var panel = makePanel(builderProduction, null, fundedPlayer);
        var info = {
            "crew_required": 4,
            "resource_costs": {}
        };
        var understaffed = panel.construction_card_state({
                "available_builders": 3
            }, info, "catapult");
        verify(!understaffed.enabled);
        verify(understaffed.reason.indexOf("4") >= 0);
        verify(panel.construction_card_state({
                    "available_builders": 4
                }, info, "catapult").enabled);
        panel.destroy();
    }

    function test_builder_portraits_have_uniform_loaded_faction_art_data() {
        var catalogue = Array.from(placementCatalogItems);
        verify(catalogue.length > 0, "the packaged placement catalogue is missing");
        var rome = ["fabrica", "castra"];
        var carthage = ["mercenary_camp", "elephant_stables"];
        return [{
                "tag": "Rome",
                "nation": "roman_republic",
                "buildings": catalogue.filter(type => !carthage.includes(type))
            }, {
                "tag": "Carthage",
                "nation": "carthage",
                "buildings": catalogue.filter(type => !rome.includes(type))
            }];
    }

    function test_builder_portraits_have_uniform_loaded_faction_art(data) {
        builderProduction.nation = data.nation;
        var panel = makePanel(builderProduction, null, fundedPlayer, 380);
        var grid = findChild(panel, "builderCardGrid");
        var visibleItems = Array.from(grid.children).filter(item => item.visible && item.objectName.startsWith("constructionCard_")).map(item => item.item_type);
        compare(visibleItems.sort(), data.buildings.slice().sort());
        for (var i = 0; i < data.buildings.length; ++i) {
            var type = data.buildings[i];
            var card = findChild(panel, "constructionCard_" + type);
            verify(card !== null && card.visible, type);
            var art = findChild(card, "constructionPortrait");
            verify(art !== null, type);
            tryCompare(art, "status", Image.Ready);
            compare(art.source.toString(), Icons.unit(type, data.nation).toString());
            compare(art.sourceSize.width, 105);
            compare(art.sourceSize.height, 105);
            compare(art.fillMode, Image.PreserveAspectFit);
            compare(art.paintedWidth, A11y.scaled(40));
            compare(art.paintedHeight, art.paintedWidth);
        }
        panel.destroy();
    }
}
