import QtQuick 2.15
import QtTest 1.15
import StandardOfIron.Design 1.0
import "../../../ui/qml"

TestCase {
    id: testCase

    name: "BattleSummary"
    when: windowShown
    width: 1280
    height: 720
    visible: true

    function fakeEngine(victoryState, owners, stats, missionTitle) {
        return engineComponent.createObject(testCase, {
                "victory_state": victoryState,
                "owner_info": owners,
                "stats_by_owner": stats,
                "mission_title": missionTitle !== undefined ? missionTitle : ""
            });
    }

    function owner(id, name, teamId, type, isLocal, nation, color) {
        return {
            "id": id,
            "name": name,
            "team_id": teamId,
            "type": type,
            "isLocal": isLocal,
            "nation": nation,
            "color": color
        };
    }

    function stats(kills, losses, trained, barracks, playTime) {
        return {
            "enemiesKilled": kills,
            "losses": losses,
            "troopsRecruited": trained,
            "barracksOwned": barracks,
            "playTimeSec": playTime,
            "gameEnded": true
        };
    }

    function standardMatch(victoryState, missionTitle) {
        var owners = [testCase.owner(1, "Scipio", 0, "Player", true, "roman_republic", "#c9a227"), testCase.owner(2, "Hasdrubal", 1, "AI", false, "carthage", "#9b59b6"), testCase.owner(3, "Wildlife", 9, "Neutral", false, "", "#888888")];
        var byOwner = {
            "1": testCase.stats(148, 62, 96, 7, 1834),
            "2": testCase.stats(62, 148, 71, 2, 1834),
            "3": testCase.stats(0, 0, 0, 0, 0)
        };
        return testCase.fakeEngine(victoryState, owners, byOwner, missionTitle);
    }

    function makeHost(engine) {
        var host = hostComponent.createObject(testCase, {
                "width": 1280,
                "height": 720
            });
        host.summary.engine = engine;
        return host;
    }

    function makeSummary(engine) {
        var host = testCase.makeHost(engine);
        host.summary.show();
        tryCompare(host.summary, "prepared", true);
        return host;
    }

    function test_evacuation_bonus_only_counts_once_for_the_local_army() {
        var engine = testCase.standardMatch("victory", "Hold the Sepulcher Bridge");
        engine.waves = {
            "evacuation_bonus": 1000
        };
        var host = testCase.makeSummary(engine);
        var base = 148 * 100 + 96 * 10 + 7 * 500;
        compare(host.summary.armies[0].score, base + 1000);
        compare(host.summary.armies[1].score, 62 * 100 + 71 * 10 + 2 * 500);
        host.summary.build_army_list();
        compare(host.summary.armies[0].score, base + 1000);
        engine.waves = {
            "evacuation_bonus": 0
        };
        host.summary.build_army_list();
        compare(host.summary.armies[0].score, base);
        engine.destroy();
        host.destroy();
    }

    function test_the_sepulcher_is_not_an_army_but_its_dead_are_told() {
        var owners = [testCase.owner(1, "Scipio", 0, "Player", true, "roman_republic", "#c9a227"), testCase.owner(2, "Hasdrubal", 1, "AI", false, "carthage", "#9b59b6"), testCase.owner(99, "Iron Sepulcher tomb_1", 9, "AI", false, "iron_sepulcher", "#4b3f6b")];
        owners[2].is_contender = false;
        var byOwner = {
            "1": testCase.stats(148, 62, 96, 7, 1834),
            "2": testCase.stats(62, 148, 71, 2, 1834),
            "99": testCase.stats(36, 90, 0, 4, 1834)
        };
        byOwner["1"].lossesToWild = 20;
        byOwner["2"].lossesToWild = 16;
        var engine = testCase.fakeEngine("victory", owners, byOwner, "");
        var host = testCase.makeSummary(engine);
        compare(host.summary.armies.length, 2, "a neutral faction that never plays was listed as an army");
        for (var i = 0; i < host.summary.armies.length; ++i)
            verify(host.summary.armies[i].ownerId !== 99, "the tomb owner reached the roster");
        compare(host.summary.wildLosses, 36, "the soldiers the wilds killed are missing from the report");
        engine.destroy();
        host.destroy();
    }

    function test_two_owners_of_one_name_on_a_side_are_one_row() {
        var owners = [testCase.owner(1, "Hanno", 0, "Player", true, "carthage", "#6b4a2b"), testCase.owner(2, "Roman Republic", 1, "AI", false, "roman_republic", "#c0392b"), testCase.owner(3, "Roman Republic (3)", 1, "AI", false, "roman_republic", "#2980b9")];
        var byOwner = {
            "1": testCase.stats(10, 20, 30, 1, 600),
            "2": testCase.stats(5, 6, 7, 1, 600),
            "3": testCase.stats(1, 2, 3, 1, 600)
        };
        var engine = testCase.fakeEngine("defeat", owners, byOwner, "");
        var host = testCase.makeSummary(engine);
        compare(host.summary.armies.length, 2, "the same army was listed twice");
        var rome = null;
        for (var i = 0; i < host.summary.armies.length; ++i) {
            if (!host.summary.armies[i].isLocal)
                rome = host.summary.armies[i];
        }
        verify(rome !== null);
        compare(rome.name, "Roman Republic");
        compare(rome.kills, 6);
        compare(rome.losses, 8);
        compare(rome.trained, 10);
        compare(rome.barracks, 2);
        compare(rome.score, 6 * 100 + 10 * 10 + 2 * 500);
        engine.destroy();
        host.destroy();
    }

    function test_rivals_who_share_a_name_across_sides_stay_apart() {
        var owners = [testCase.owner(1, "Scipio", 0, "Player", true, "roman_republic", "#c9a227"), testCase.owner(2, "Scipio (2)", 1, "AI", false, "roman_republic", "#c0392b"), testCase.owner(3, "Scipio (3)", 2, "AI", false, "roman_republic", "#2980b9")];
        var byOwner = {
            "1": testCase.stats(1, 1, 1, 1, 60),
            "2": testCase.stats(1, 1, 1, 1, 60),
            "3": testCase.stats(1, 1, 1, 1, 60)
        };
        var engine = testCase.fakeEngine("defeat", owners, byOwner, "");
        var host = testCase.makeSummary(engine);
        compare(host.summary.armies.length, 3, "rival armies were merged");
        engine.destroy();
        host.destroy();
    }

    function test_an_ambient_faction_on_our_side_is_not_an_army() {
        var owners = [testCase.owner(1, "Scipio", 0, "Player", true, "roman_republic", "#c9a227"), testCase.owner(2, "Hasdrubal", 1, "AI", false, "carthage", "#9b59b6"), testCase.owner(50, "Auxilia", 0, "AI", false, "roman_republic", "#c9a227")];
        owners[2].is_contender = false;
        var byOwner = {
            "1": testCase.stats(148, 62, 96, 7, 1834),
            "2": testCase.stats(62, 148, 71, 2, 1834),
            "50": testCase.stats(0, 0, 0, 0, 1834)
        };
        var engine = testCase.fakeEngine("victory", owners, byOwner, "");
        var host = testCase.makeSummary(engine);
        compare(host.summary.armies.length, 2, "a non-contender on the local team was listed as an army");
        engine.destroy();
        host.destroy();
    }

    function test_asking_to_retry_calls_back() {
        var engine = testCase.standardMatch("victory");
        var host = testCase.makeSummary(engine);
        var retries = 0;
        host.summary.retry_requested.connect(function () {
                retries += 1;
            });
        var report = findChild(host.summary, "battleReport");
        verify(report.retryAvailable, "a played match can be retried");
        report.retryRequested();
        compare(retries, 1);
        engine.destroy();
        host.destroy();
    }

    function test_a_battle_that_cannot_be_set_up_again_offers_no_retry() {
        const engine = testCase.standardMatch("victory");
        engine.setup.can_restart = false;
        const host = testCase.makeSummary(engine);
        verify(!findChild(host.summary, "battleReport").retryAvailable);
        engine.destroy();
        host.destroy();
    }

    function test_a_spectated_match_offers_no_retry() {
        var owners = [testCase.owner(1, "CPU I", 1, "AI", false, "roman_republic", "#c9a227"), testCase.owner(2, "CPU II", 2, "AI", false, "carthage", "#9b59b6")];
        var byOwner = {
            "1": testCase.stats(120, 40, 60, 3, 900),
            "2": testCase.stats(40, 120, 55, 0, 900)
        };
        var engine = testCase.fakeEngine("spectator", owners, byOwner, "");
        var host = testCase.makeSummary(engine);
        var report = findChild(host.summary, "battleReport");
        verify(!report.retryAvailable, "there is nothing for a spectator to retry");
        engine.destroy();
        host.destroy();
    }

    function test_a_spectated_match_crowns_the_side_still_holding_ground() {
        var owners = [testCase.owner(1, "CPU I", 1, "AI", false, "roman_republic", "#c9a227"), testCase.owner(2, "CPU II", 2, "AI", false, "carthage", "#9b59b6")];
        var byOwner = {
            "1": testCase.stats(120, 40, 60, 3, 900),
            "2": testCase.stats(40, 120, 55, 0, 900)
        };
        var engine = testCase.fakeEngine("spectator", owners, byOwner, "");
        var host = testCase.makeSummary(engine);
        compare(host.summary.is_spectator, true);
        compare(host.summary.outcome, "spectator");
        for (var i = 0; i < host.summary.armies.length; ++i) {
            var army = host.summary.armies[i];
            compare(army.isWinner, army.ownerId === 1, army.name + " was given the wrong verdict");
        }
        engine.destroy();
        host.destroy();
    }

    function test_a_spectator_is_nobody_on_the_field_and_is_told_who_won() {
        var owners = [testCase.owner(1, "CPU I", 1, "AI", true, "roman_republic", "#c9a227"), testCase.owner(2, "CPU II", 2, "AI", false, "carthage", "#9b59b6")];
        var byOwner = {
            "1": testCase.stats(40, 120, 55, 0, 900),
            "2": testCase.stats(120, 40, 60, 3, 900)
        };
        var engine = testCase.fakeEngine("spectator", owners, byOwner, "");
        var host = testCase.makeSummary(engine);
        for (var i = 0; i < host.summary.armies.length; ++i)
            verify(!host.summary.armies[i].isLocal, host.summary.armies[i].name + " was badged as the spectator's own army");
        compare(host.summary.spectatorWinners, "CPU II");
        engine.destroy();
        host.destroy();
    }

    function test_only_commanders_are_listed() {
        var engine = testCase.standardMatch("victory");
        var host = testCase.makeSummary(engine);
        compare(host.summary.armies.length, 2, "a neutral owner was listed as an army");
        engine.destroy();
        host.destroy();
    }

    function test_the_roster_is_ranked_by_score() {
        var engine = testCase.standardMatch("victory");
        var host = testCase.makeSummary(engine);
        compare(host.summary.armies[0].name, "Scipio");
        verify(host.summary.armies[0].score > host.summary.armies[1].score);
        engine.destroy();
        host.destroy();
    }

    function test_the_local_commander_is_marked_and_coloured() {
        var engine = testCase.standardMatch("victory");
        var host = testCase.makeSummary(engine);
        var local = host.summary.armies[0];
        compare(local.isLocal, true);
        compare(String(local.accent), "#c9a227");
        compare(local.factionName, FactionTheme.nameFor("roman_republic"));
        engine.destroy();
        host.destroy();
    }

    function test_a_win_crowns_the_local_team() {
        var engine = testCase.standardMatch("victory");
        var host = testCase.makeSummary(engine);
        compare(host.summary.armies[0].isWinner, true);
        compare(host.summary.armies[1].isWinner, false);
        engine.destroy();
        host.destroy();
    }

    function test_a_loss_crowns_the_other_team() {
        var engine = testCase.standardMatch("defeat");
        var host = testCase.makeSummary(engine);
        for (var i = 0; i < host.summary.armies.length; ++i) {
            var army = host.summary.armies[i];
            compare(army.isWinner, !army.isLocal, army.name + " was given the wrong verdict");
        }
        engine.destroy();
        host.destroy();
    }

    function test_the_report_reads_the_longest_watch_as_the_duration() {
        var engine = testCase.standardMatch("victory");
        var host = testCase.makeSummary(engine);
        compare(host.summary.durationText, Numerals.span(1834));
        engine.destroy();
        host.destroy();
    }

    function test_a_skirmish_carries_no_mission_name() {
        var engine = testCase.standardMatch("victory");
        var host = testCase.makeSummary(engine);
        compare(host.summary.missionName, "");
        engine.destroy();
        host.destroy();
    }

    function test_a_campaign_mission_names_itself() {
        var engine = testCase.standardMatch("victory", "The Plains of Cannae");
        var host = testCase.makeSummary(engine);
        compare(host.summary.missionName, "The Plains of Cannae");
        engine.destroy();
        host.destroy();
    }

    function test_the_report_survives_a_match_it_cannot_read() {
        var host = testCase.makeSummary(null);
        compare(host.summary.armies.length, 0);
        verify(findChild(host.summary, "battleReport") !== null);
        host.destroy();
    }

    function test_preparing_before_open_keeps_stats_off_the_click_path() {
        var engine = testCase.standardMatch("victory");
        var host = testCase.makeHost(engine);
        verify(!host.summary.visible);
        host.summary.prepare();
        tryCompare(host.summary, "prepared", true);
        var readsBeforeOpen = engine.stats_reads;
        verify(readsBeforeOpen > 0, "the warm-up never read the battle statistics");
        host.summary.show();
        compare(engine.stats_reads, readsBeforeOpen, "opening the prepared report reread statistics on the click path");
        verify(host.summary.visible);
        engine.destroy();
        host.destroy();
    }

    function test_closing_the_report_calls_back() {
        var engine = testCase.standardMatch("victory");
        var host = testCase.makeSummary(engine);
        var closed = 0;
        host.summary.closed.connect(function () {
                closed += 1;
            });
        var report = findChild(host.summary, "battleReport");
        report.dismissed();
        compare(closed, 1);
        compare(host.summary.visible, false);
        engine.destroy();
        host.destroy();
    }

    function test_asking_for_the_menu_calls_back_after_feedback() {
        var engine = testCase.standardMatch("victory");
        var host = testCase.makeSummary(engine);
        var asked = 0;
        host.summary.return_to_main_menu_requested.connect(function () {
                asked += 1;
            });
        var report = findChild(host.summary, "battleReport");
        report.menuRequested();
        verify(host.summary.returning_to_menu, "the report did not enter a visible transition state");
        compare(asked, 0, "menu navigation fired before feedback could render");
        tryCompare(host.summary, "returning_to_menu", true);
        tryVerify(function () {
                return asked === 1;
            });
        engine.destroy();
        host.destroy();
    }

    function test_repeated_menu_requests_do_not_enqueue_duplicate_navigation() {
        var engine = testCase.standardMatch("victory");
        var host = testCase.makeSummary(engine);
        var asked = 0;
        host.summary.return_to_main_menu_requested.connect(function () {
                asked += 1;
            });
        var report = findChild(host.summary, "battleReport");
        report.menuRequested();
        report.menuRequested();
        verify(host.summary.returning_to_menu);
        tryVerify(function () {
                return asked === 1;
            });
        wait(20);
        compare(asked, 1, "a repeated menu click enqueued duplicate navigation");
        engine.destroy();
        host.destroy();
    }

    Component {
        id: engineComponent

        QtObject {
            property string victory_state: ""
            property var owner_info: []
            property var stats_by_owner: ({})
            property string mission_title: ""
            property var waves: null
            property int stats_reads: 0
            property QtObject setup: QtObject {
                readonly property bool is_mission_match: mission_title !== ""
                property bool can_restart: true

                function current_mission_objectives() {
                    return {
                        "title": mission_title
                    };
                }
            }

            function get_player_stats(ownerId) {
                stats_reads += 1;
                return stats_by_owner[String(ownerId)];
            }
        }
    }

    Component {
        id: hostComponent

        Item {
            property alias summary: battleSummary

            BattleSummary {
                id: battleSummary

                anchors.fill: parent
            }
        }
    }
}
