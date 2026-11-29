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

        function has_selected_type(type) {
            return type === "builder";
        }

        function selected_builder_state() {
            return {
                "in_progress": true,
                "gathering": true,
                "nation_id": nation,
                "nation_buildings": nation === "carthage" ? ["mercenary_camp", "elephant_stables"] : ["fabrica", "castra"],
                "build_time": 10,
                "time_remaining": 4,
                "product_type": "collect_iron_ore"
            };
        }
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
        return [{
                "tag": "Rome",
                "nation": "roman_republic",
                "buildings": ["home", "farm", "wall_gate", "fabrica", "castra"]
            }, {
                "tag": "Carthage",
                "nation": "carthage",
                "buildings": ["home", "farm", "wall_gate", "mercenary_camp", "elephant_stables"]
            }];
    }

    function test_builder_portraits_have_uniform_loaded_faction_art(data) {
        builderProduction.nation = data.nation;
        var panel = makePanel(builderProduction, null, fundedPlayer, 380);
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
