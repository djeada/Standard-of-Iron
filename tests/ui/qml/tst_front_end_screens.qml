import QtQuick 2.15
import QtQuick.Window 2.15
import QtTest 1.15
import StandardOfIron 1.0
import StandardOfIron.Core 1.0
import StandardOfIron.Design 1.0 as Design
import "../../../ui/qml"
import "../../../ui/qml/contributors.js" as Credits

TestCase {
    id: testCase

    name: "FrontEndScreens"
    when: windowShown
    width: 1280
    height: 720
    visible: true

    readonly property var presets: [{
            "id": "easy",
            "resource_multiplier": 0.8,
            "unit_multiplier": 0.8,
            "wave_multiplier": 0.75,
            "is_baseline": false
        }, {
            "id": "normal",
            "resource_multiplier": 1,
            "unit_multiplier": 1,
            "wave_multiplier": 1,
            "is_baseline": true
        }, {
            "id": "hard",
            "resource_multiplier": 1.5,
            "unit_multiplier": 1.5,
            "wave_multiplier": 1.5,
            "is_baseline": false
        }, {
            "id": "very_hard",
            "resource_multiplier": 2,
            "unit_multiplier": 2,
            "wave_multiplier": 2,
            "is_baseline": false
        }]

    readonly property var campaign: ({
            "id": "second_punic_war",
            "title": "The Barcid Road",
            "description": "Command Hannibal's Carthaginian army from the Alpine invasion of 218 BC to Zama in 202 BC. Break Roman camps, take fortified towns, preserve allied economies, and survive the Republic's answering legions while the Iron Sepulcher watches from roads older than either empire.",
            "missions": testCase.campaign_missions()
        })

    function campaign_missions() {
        var titles = ["Crossing the Rhone", "Crossing the Alps", "Battle of Ticino", "Battle of Trebia", "Battle of Lake Trasimene", "Battle of Cannae", "The Campanian Vigil", "Battle of Zama"];
        var missions = [];
        for (var i = 0; i < titles.length; ++i)
            missions.push({
                    "mission_id": "mission_" + i,
                    "title": titles[i],
                    "order_index": i,
                    "intro_text": "218 BC: near the Ticinus, Scipio rides out with his javelin-men and Gallic horse in front to test Hannibal's cavalry.",
                    "difficulty_modifier": 1.1,
                    "world_region_id": "region_" + i,
                    "unlocked": i < 3,
                    "completed": i < 2
                });
        return missions;
    }

    readonly property var missions: [{
            "title": "Hold the Sallow Ford",
            "file_path": "missions/sallow.json",
            "summary": "Hold the crossing.",
            "objectives": [{
                    "description": "Hold the ford."
                }],
            "completed": true
        }, {
            "title": "The Siege of Aurelia Magna",
            "file_path": "missions/aurelia.json",
            "summary": "Break all six assaults.",
            "objectives": [{
                    "description": "Break all six assaults."
                }]
        }, {
            "title": "The Storming of Victumulae",
            "file_path": "missions/victumulae.json",
            "summary": "Take the town.",
            "objectives": [{
                    "description": "Take the town."
                }]
        }]

    function luminance(c) {
        function channel(v) {
            return v <= 0.03928 ? v / 12.92 : Math.pow((v + 0.055) / 1.055, 2.4);
        }
        return 0.2126 * channel(c.r) + 0.7152 * channel(c.g) + 0.0722 * channel(c.b);
    }

    function contrast(a, b) {
        var la = luminance(a);
        var lb = luminance(b);
        return (Math.max(la, lb) + 0.05) / (Math.min(la, lb) + 0.05);
    }

    function over(top, bottom) {
        return Qt.rgba(top.r * top.a + bottom.r * (1 - top.a), top.g * top.a + bottom.g * (1 - top.a), top.b * top.a + bottom.b * (1 - top.a), 1);
    }

    function visible_texts(item, out) {
        if (!item || !item.visible)
            return out;
        if (typeof item.text === "string" && item.truncated !== undefined)
            out.push(item);
        var kids = item.children;
        if (!kids)
            return out;
        for (var i = 0; i < kids.length; ++i)
            visible_texts(kids[i], out);
        return out;
    }

    function make(component, props) {
        var host = hostComponent.createObject(testCase, {
                "width": 1280,
                "height": 720
            });
        var screen = component.createObject(host, props || {});
        verify(screen !== null);
        wait(120);
        return host;
    }

    function test_settings_sliders_show_arabic_percentages() {
        var host = make(settingsComponent);
        var screen = host.children[0];
        compare(screen.percent_text(70), "70%");
        compare(screen.percent_text(45.2), "45%");
        var texts = visible_texts(screen, []);
        var seen_percent = false;
        for (var i = 0; i < texts.length; ++i) {
            verify(!/^[IVXLCDMN]+%$/.test(texts[i].text), "a slider still reads in Roman numerals: " + texts[i].text);
            if (/^\d+%$/.test(texts[i].text))
                seen_percent = true;
        }
        verify(seen_percent, "no slider shows an Arabic percentage");
        host.destroy();
    }

    function test_audio_restore_does_not_write_back_to_the_mixer() {
        var writes = [];
        var mixer = {
            "get_listening_preset": () => 1,
            "get_master_volume": () => 0.75,
            "get_music_volume": () => 0.4,
            "get_sound_volume": () => 0.3,
            "get_voice_volume": () => 0.9,
            "get_ambience_volume": () => 0.8,
            "set_master_volume": value => writes.push(["master", value]),
            "set_music_volume": value => writes.push(["music", value]),
            "set_sound_volume": value => writes.push(["sound", value]),
            "set_voice_volume": value => writes.push(["voice", value]),
            "set_ambience_volume": value => writes.push(["ambience", value])
        };
        var page = createTemporaryObject(audioComponent, testCase, {
                "audio": mixer
            });
        verify(page !== null);
        var slider = findChild(page, "music_volume_slider");
        compare(slider.value, 40);
        slider.value = 25;
        compare(writes.length, 0);
        slider.moved();
        compare(writes, [["music", 0.25]]);
        page.refresh();
        compare(slider.value, 40);
        compare(writes.length, 1);
    }

    function test_window_mode_reflects_the_real_window() {
        var host = make(settingsComponent);
        var combo = findChild(host, "windowModeComboBox");
        verify(combo !== null);
        var expected = Window.window.visibility === Window.FullScreen ? "fullscreen" : "windowed";
        compare(combo.currentText, expected, "the combo must show what the window is, not the saved preference");
        host.destroy();
    }

    function test_camera_speed_description_introduces_the_group() {
        var host = make(settingsComponent);
        host.children[0].show_page(2);
        wait(60);
        var description = findChild(host, "cameraSpeedGroupDescription");
        verify(description !== null);
        verify(description.text.indexOf("three") !== -1, description.text);
        var texts = visible_texts(host, []);
        var pan = null;
        for (var i = 0; i < texts.length; ++i) {
            if (texts[i].text === qsTr("Camera pan speed:"))
                pan = texts[i];
        }
        verify(pan !== null);
        verify(description.mapToItem(null, 0, 0).y < pan.mapToItem(null, 0, 0).y, "the group description must sit above the first camera slider");
        host.destroy();
    }

    function test_settings_scrollbar_is_visible_when_the_panel_scrolls() {
        var host = make(settingsComponent);
        host.children[0].show_page(2);
        wait(60);
        var bar = findChild(host, "settingsScrollBar");
        verify(bar !== null);
        verify(bar.visible && bar.width > 0, "the settings panel scrolls without a visible scrollbar");
        host.destroy();
    }

    function section_headings(host) {
        var texts = visible_texts(host, []);
        var out = [];
        for (var i = 0; i < texts.length; ++i) {
            if (texts[i].objectName === "sectionHeadingText")
                out.push(texts[i].text);
        }
        return out;
    }

    function test_settings_rail_shows_one_page_at_a_time() {
        var host = make(settingsComponent);
        var screen = host.children[0];
        var seen = {};
        for (var page = 0; page < screen.pages.length; ++page) {
            screen.show_page(page);
            wait(60);
            var tab = findChild(host, "settingsSectionTab" + page);
            verify(tab !== null, "page " + page + " has no entry in the rail");
            verify(tab.selected, "the rail does not mark the page it is showing");
            verify(!findChild(tab, "navRowLabel").truncated, "rail label clipped: " + tab.text);
            for (var other = 0; other < screen.pages.length; ++other) {
                if (other !== page)
                    verify(!findChild(host, "settingsSectionTab" + other).selected, "two pages are marked at once");
            }
            var headings = section_headings(host);
            verify(headings.length > 0, "page " + page + " is empty");
            for (var i = 0; i < headings.length; ++i) {
                verify(seen[headings[i]] === undefined, headings[i] + " is shown on two pages");
                seen[headings[i]] = page;
            }
        }
        compare(Object.keys(seen).length, 10, "a settings group fell off every page");
        host.destroy();
    }

    function test_credits_show_the_whole_roster_in_the_settings_rail() {
        var host = make(settingsComponent);
        var screen = host.children[0];
        var tab = findChild(host, "settingsSectionTab" + screen.credits_page);
        verify(tab !== null && tab.visible);
        mouseClick(tab);
        wait(60);
        compare(screen.current_page, screen.credits_page);
        verify(Credits.people.length > 0);
        for (var i = 0; i < Credits.people.length; ++i) {
            var name = findChild(host, "contributorName" + i);
            verify(name !== null && name.visible && !name.truncated);
            compare(name.text, Credits.people[i].name);
            compare(name.textFormat, Text.PlainText);
            if (Credits.people[i].login) {
                var login = findChild(host, "contributorLogin" + i);
                verify(login.visible && !login.truncated);
                compare(login.text, "@" + Credits.people[i].login);
                compare(login.workUrl, "https://github.com/djeada/Standard-of-Iron/commits/main/?author=" + Credits.people[i].login);
                verify(login.activeFocusOnTab);
            }
        }
        screen.show_page(0);
        verify(!findChild(host, "contributorName0").visible);
        host.destroy();
    }

    function test_settings_rail_is_clicked_not_scrolled_to() {
        var host = make(settingsComponent);
        var screen = host.children[0];
        var tab = findChild(host, "settingsSectionTab3");
        mouseClick(tab);
        wait(60);
        compare(screen.current_page, 3);
        verify(section_headings(host).indexOf(qsTr("Accessibility")) !== -1);
        verify(section_headings(host).indexOf(qsTr("Audio Settings")) === -1, "the page left behind is still on screen");
        host.destroy();
    }

    function test_every_screen_is_headed_the_same_way() {
        var c = testCase.campaign;
        var screens = [{
                "name": "settings",
                "component": settingsComponent,
                "props": {}
            }, {
                "name": "missions",
                "component": missionsComponent,
                "props": {
                    "missions": testCase.missions,
                    "selected_index": 0
                }
            }, {
                "name": "help",
                "component": helpComponent,
                "props": {}
            }, {
                "name": "load",
                "component": loadComponent,
                "props": {}
            }, {
                "name": "save",
                "component": saveComponent,
                "props": {}
            }, {
                "name": "briefing",
                "component": briefingComponent,
                "props": {}
            }];
        var family = "";
        for (var i = 0; i < screens.length; ++i) {
            var host = make(screens[i].component, screens[i].props);
            var title = findChild(host, "screenHeaderTitle");
            verify(title !== null, screens[i].name + " builds its own header");
            verify(title.text.length > 0 && !title.truncated, screens[i].name + ": the title is cut off");
            // The title plaque says where you are; nothing repeats it above.
            compare(findChild(host, "screenHeaderEyebrow"), null, screens[i].name + " still draws an eyebrow over its title");
            if (i === 0)
                family = title.font.family;
            compare(title.font.family, family, screens[i].name + " titles itself in another face");
            host.destroy();
        }
    }

    function test_a_picked_mission_is_marked_the_same_even_when_it_is_won() {
        var host = make(missionsComponent, {
                "missions": testCase.missions,
                "selected_index": 0
            });
        var screen = host.children[0];
        verify(testCase.missions[0].completed, "the first sample mission is the completed one");
        verify(Qt.colorEqual(screen.selected_tone, Design.Theme.rubric), "selection takes the colour of the mission's status");
        verify(Qt.colorEqual(screen.status_tone, Design.Theme.success), "a won mission no longer says so");
        screen.selected_index = 1;
        wait(30);
        verify(Qt.colorEqual(screen.selected_tone, Design.Theme.rubric));
        verify(Qt.colorEqual(screen.status_tone, Design.Theme.rubric));
        host.destroy();
    }

    function test_only_a_won_mission_wears_stars_for_its_difficulty() {
        var host = make(missionsComponent, {
                "missions": testCase.missions,
                "selected_index": 1
            });
        var screen = host.children[0];
        var stars = findChild(host, "missionCompletionStars");
        var note = findChild(host, "missionCarriedOutNote");
        verify(!stars.visible && !note.visible, "an open order claims it was carried out");
        screen.selected_index = 0;
        wait(60);
        verify(stars.visible && note.visible, "a won mission no longer says it was carried out");
        verify(note.width >= note.implicitWidth, "the note is cut short");
        stars.difficulty_id = "hard";
        compare(stars.earned, 3);
        stars.difficulty_id = "";
        compare(stars.earned, 0, "an old save must not be awarded a difficulty");
        host.destroy();
    }

    function test_missions_counts_and_titles_read_in_full() {
        var host = make(missionsComponent, {
                "missions": testCase.missions,
                "selected_index": 1
            });
        findChild(host, "missionDifficultySelector").presets = testCase.presets;
        wait(120);
        compare(findChild(host, "missionsCompletedCount").text, "1 / 3");
        var texts = visible_texts(host, []);
        var titles = 0;
        for (var i = 0; i < texts.length; ++i) {
            if (texts[i].objectName === "missionRowTitle") {
                titles++;
                verify(!texts[i].truncated, "mission title clipped: " + texts[i].text);
            }
            if (texts[i].objectName === "difficultyCompactSummary")
                verify(!texts[i].truncated && texts[i].text.length > 0, "difficulty summary clipped: " + texts[i].text);
        }
        compare(titles, 3);
        host.destroy();
    }

    function test_missions_brief_surfaces_player_faction_badge() {
        var customMissions = [];
        for (var k = 0; k < 8; ++k) {
            customMissions.push({
                    "mission_id": "crossing_rhone_" + k,
                    "title": "Crossing the Rhône " + (k + 1),
                    "player_nation": k === 0 ? "carthage" : "roman_republic",
                    "map_name": "Rhône Valley",
                    "map_width": 400,
                    "map_height": 400,
                    "objectives": [{
                            "description": "Reach the crossing."
                        }]
                });
        }
        var host = make(missionsComponent, {
                "missions": customMissions,
                "selected_index": 0
            });
        findChild(host, "missionDifficultySelector").presets = testCase.presets;
        wait(60);
        var factionBadge = findChild(host, "missionPlayerFactionBadge");
        verify(factionBadge !== null && factionBadge.visible);
        compare(factionBadge.text, qsTr("Carthage"));
        var scrollBar = findChild(host, "missionListScrollBar");
        verify(scrollBar !== null && scrollBar.visible, "8 missions should overflow at 720p");
        var texts = visible_texts(host, []);
        for (var j = 0; j < texts.length; ++j) {
            if (texts[j].objectName === "missionRowTitle") {
                var card = texts[j].parent.parent.parent;
                var cardRight = card.mapToItem(host, card.width, 0).x;
                var barLeft = scrollBar.mapToItem(host, 0, 0).x;
                verify(cardRight <= barLeft + 0.5, "mission card overlaps scrollbar (cardW=" + card.width + " cardRight=" + cardRight + " barLeft=" + barLeft + " barW=" + scrollBar.width + " barX=" + scrollBar.x + ")");
            }
        }
        host.destroy();
    }

    function test_campaign_map_fills_the_window_at_720p() {
        var host = make(campaignComponent, {
                "campaigns": [testCase.campaign],
                "current_campaign": testCase.campaign,
                "selected_mission_index": 2
            });
        var screen = host.children[0];
        var map = findChild(host, "campaignMapPanel");
        compare(map.width, host.width);
        compare(map.height, host.height);
        compare(map.reached_mission, 2, "the map does not know which battles are won");
        var names = ["campaignOrdersWord", "recordMatchWord", "campaignStartWord", "campaignBackWord"];
        for (var preset of testCase.presets)
            names.push("difficultyWord_" + preset.id);
        for (var name of names) {
            var word = findChild(host, name);
            verify(word && word.visible, name + " is missing at 720p");
            var at = word.mapToItem(host, 0, 0);
            verify(at.x >= 0 && at.x + word.width <= host.width && at.y + word.height <= host.height, name + " runs off the screen");
        }
        findChild(host, "campaignOrdersWord").chosen();
        verify(findChild(host, "campaignOrders").visible, "the orders do not open");
        map.mission_chosen(0);
        compare(screen.selected_mission_index, 0, "a battle picked on the map is not opened");
        host.destroy();
    }

    function test_campaign_dispatch_and_preview_do_not_move_the_standard() {
        var missions = campaign_missions();
        missions[2].summary = "Win the cavalry duel. Take the reserve camp before reinforcements arrive.";
        missions[3].intro_text = "Hold the line. Break all three crossings. Then hunt down the officers.";
        var campaign = {
            "id": "test",
            "missions": missions
        };
        var host = make(campaignComponent, {
                "current_campaign": campaign
            });
        var screen = host.children[0];
        var map = findChild(host, "campaignMapPanel");
        var description = findChild(host, "campaignMissionDescription");
        compare(screen.selected_mission_index, 2);
        compare(description.text, missions[2].summary);
        verify(!description.truncated);
        compare(findChild(host, "campaignMissionTitle").text, missions[2].title);
        compare(findChild(host, "campaignProgress").text, qsTr("%1 of %2 won").arg(2).arg(8));
        var next = findChild(host, "campaignStop_3");
        verify(next && next.visible);
        mouseClick(next, next.width / 2, next.height / 2);
        compare(screen.selected_mission_index, 3);
        compare(map.current_index, 2);
        compare(map.reached_mission, 2);
        compare(description.text, missions[3].intro_text);
        verify(!description.truncated);
        verify(findChild(host, "campaignMissionNote").text.indexOf(missions[2].title) !== -1);
        verify(!findChild(host, "campaignStartWord").painted);
        var launches = [];
        screen.mission_selected.connect(function (campaign_id, mission_id, difficulty) {
                launches.push(mission_id);
            });
        screen.start();
        compare(launches.length, 0);
        map.mission_chosen(0);
        screen.start();
        compare(launches, [missions[0].mission_id]);
        compare(map.current_index, 2);
        host.destroy();
    }

    function test_campaign_progress_after_a_win_and_the_last_battle() {
        var host = make(campaignComponent, {
                "current_campaign": testCase.campaign
            });
        var screen = host.children[0];
        var map = findChild(host, "campaignMapPanel");
        var advanced = campaign_missions();
        advanced[2].completed = true;
        advanced[3].unlocked = true;
        screen.current_campaign = {
            "id": testCase.campaign.id,
            "missions": advanced
        };
        compare(screen.selected_mission_index, 3);
        compare(map.current_index, 3);
        compare(map.reached_mission, 3);
        var finished = campaign_missions();
        for (var entry of finished) {
            entry.unlocked = true;
            entry.completed = true;
        }
        screen.current_campaign = {
            "id": testCase.campaign.id,
            "missions": finished
        };
        compare(map.current_index, -1);
        compare(map.reached_mission, finished.length);
        compare(screen.selected_mission_index, finished.length - 1);
        compare(findChild(host, "campaignProgress").text, qsTr("Campaign complete"));
        verify(findChild(host, "campaignStartWord").painted);
        host.destroy();
    }

    function test_each_difficulty_is_marked_with_its_own_icon_not_only_a_colour() {
        var seen = {};
        var ids = ["easy", "normal", "hard", "very_hard"];
        for (var i = 0; i < ids.length; ++i) {
            var icon = DifficultyCatalog.icon_for(ids[i]);
            verify(icon !== "", ids[i] + " has no icon");
            verify(!seen[icon], ids[i] + " reuses another difficulty's icon");
            seen[icon] = true;
        }
    }

    function test_save_rows_show_a_readable_title_and_date() {
        var row = slotRowComponent.createObject(testCase, {
                "width": 820,
                "slot_name": "autosave_3",
                "title": "autosave_3",
                "kind": "autosave",
                "timestamp": "2026-10-16T22:20:00",
                "play_time_seconds": 1080
            });
        wait(30);
        compare(findChild(row, "saveSlotTitle").text, qsTr("Autosave 3"));
        compare(row.slot_name, "autosave_3", "operations keep the raw slot id");
        compare(row.human_title("quicksave", "quicksave"), qsTr("Quicksave"));
        compare(row.human_title("Before the ford", "Before the ford"), "Before the ford");
        var states = [false, true];
        for (var i = 0; i < states.length; ++i) {
            row.selected = states[i];
            var background = over(Design.Theme.rowColor(row.selected, false), Design.Theme.parchment);
            var saved = findChild(row, "saveSlotSavedAt");
            verify(contrast(saved.color, background) >= 4.5, "the saved-at line is unreadable (selected=" + states[i] + "): " + contrast(saved.color, background).toFixed(2));
        }
        row.destroy();
    }

    function selected_save_is_visible(list) {
        var row = list.itemAtIndex(list.selected_index);
        if (!row || !row.selected)
            return false;
        var top = row.mapToItem(list, 0, 0).y;
        return top >= -1 && top + row.height <= list.height + 1;
    }

    function test_load_game_keyboard_keeps_selected_save_visible() {
        var entries = [];
        for (var i = 0; i < 24; ++i)
            entries.push({
                    "slot_name": "save_" + i,
                    "loadable": i !== 22
                });
        var saves = createTemporaryObject(mockSavesComponent, testCase, {
                "slots": entries
            });
        verify(saves !== null);
        var host = make(loadComponent, {
                "saves": saves
            });
        try {
            var screen = host.children[0];
            var list = findChild(screen, "loadGameListView");
            verify(list !== null);
            tryCompare(list, "count", entries.length);
            tryCompare(screen, "activeFocus", true);
            tryCompare(list, "selected_index", 0);
            verify(list.contentHeight > list.height);
            tryVerify(function () {
                    return selected_save_is_visible(list);
                });
            var start_y = list.contentY;
            var loaded = createTemporaryObject(restartSpy, testCase, {
                    "target": screen,
                    "signalName": "load_requested"
                });
            verify(loaded.valid);
            for (var down = 1; down < entries.length; ++down) {
                keyClick(Qt.Key_Down);
                compare(list.selected_index, down);
                tryVerify(function () {
                        return selected_save_is_visible(list);
                    });
            }
            verify(list.contentY > start_y);
            keyClick(Qt.Key_Down);
            compare(list.selected_index, 23);
            keyClick(Qt.Key_Return);
            compare(loaded.count, 1);
            compare(loaded.signalArguments[0][0], "save_23");
            keyClick(Qt.Key_Up);
            compare(list.selected_index, 22);
            keyClick(Qt.Key_Return);
            compare(loaded.count, 1);
            for (var up = 21; up >= 0; --up) {
                keyClick(Qt.Key_Up);
                compare(list.selected_index, up);
                tryVerify(function () {
                        return selected_save_is_visible(list);
                    });
            }
            keyClick(Qt.Key_Up);
            compare(list.selected_index, 0);
            compare(loaded.count, 1);
        } finally {
            host.destroy();
        }
    }

    function test_empty_load_game_ignores_arrow_keys_and_enter() {
        var saves = createTemporaryObject(mockSavesComponent, testCase);
        verify(saves !== null);
        var host = make(loadComponent, {
                "saves": saves
            });
        try {
            var screen = host.children[0];
            var list = findChild(screen, "loadGameListView");
            verify(list !== null);
            tryCompare(screen, "activeFocus", true);
            compare(list.count, 0);
            var loaded = createTemporaryObject(restartSpy, testCase, {
                    "target": screen,
                    "signalName": "load_requested"
                });
            verify(loaded.valid);
            keyClick(Qt.Key_Down);
            keyClick(Qt.Key_Up);
            keyClick(Qt.Key_Return);
            compare(list.selected_index, -1);
            compare(loaded.count, 0);
        } finally {
            host.destroy();
        }
    }

    function test_field_manual_tabs_fit_720p() {
        var tabs = [4, 5];
        for (var t = 0; t < tabs.length; ++t) {
            var host = make(helpComponent, {
                    "current_tab": tabs[t]
                });
            wait(120);
            for (var i = 0; i < 9; ++i) {
                var tab = findChild(host, "fieldManualTab" + i);
                verify(tab !== null, "tab " + i + " missing");
                verify(!tab.contentItem.truncated, "tab label clipped: " + tab.text);
            }
            host.destroy();
        }
    }

    function test_in_match_menu_leads_with_resume_and_hides_start_here() {
        var host = make(menuComponent, {
                "game_started": true,
                "can_restart": true
            });
        var menu = host.children[0];
        verify(!menu.tutorial_pending, "START HERE must not show during a battle");
        compare(menu.index_of_entry("resume"), 0, "Resume battle comes first in the battle menu");
        verify(menu.index_of_entry("restart") > 0);
        verify(menu.index_of_entry("abandon") > 0);
        compare(menu.index_of_entry("continue"), -1, "the save-loading Continue is not offered mid-battle");
        var restart = restartSpy.createObject(testCase, {
                "target": menu,
                "signalName": "restart_requested"
            });
        var abandon = restartSpy.createObject(testCase, {
                "target": menu,
                "signalName": "abandon_requested"
            });
        menu.trigger_selection(menu.index_of_entry("restart"));
        menu.trigger_selection(menu.index_of_entry("abandon"));
        compare(restart.count, 1);
        compare(abandon.count, 1);
        menu.game_started = false;
        wait(30);
        compare(menu.index_of_entry("resume"), -1, "the front-end menu has no battle to resume");
        compare(menu.index_of_entry("abandon"), -1);
        restart.destroy();
        abandon.destroy();
        host.destroy();
    }

    function test_start_here_hides_once_the_tutorial_was_started() {
        var host = make(menuComponent, {
                "game_started": false
            });
        var menu = host.children[0];
        var pending = !UiPreferences.tutorialCompleted;
        compare(menu.tutorial_pending, pending);
        menu.tutorial_started = true;
        verify(!menu.tutorial_pending);
        host.destroy();
    }

    Component {
        id: hostComponent

        Item {
        }
    }

    Component {
        id: audioComponent

        AudioSettings {
            label_column: 180
        }
    }

    Component {
        id: settingsComponent

        SettingsPanel {
        }
    }

    Component {
        id: missionsComponent

        MissionsScreen {
        }
    }

    Component {
        id: campaignComponent

        CampaignScreen {
        }
    }

    Component {
        id: helpComponent

        HelpPanel {
        }
    }

    Component {
        id: menuComponent

        MainMenu {
        }
    }

    Component {
        id: slotRowComponent

        SaveSlotRow {
        }
    }

    Component {
        id: mockSavesComponent

        QtObject {
            property bool storage_healthy: true
            property string recovered_database_path: ""
            property string storage_error: ""
            property var slots: []

            signal save_slots_changed

            function get_save_slots() {
                return slots;
            }
        }
    }

    Component {
        id: loadComponent

        LoadGamePanel {
        }
    }

    Component {
        id: saveComponent

        SaveGamePanel {
        }
    }

    Component {
        id: briefingComponent

        ObjectivesPanel {
        }
    }

    Component {
        id: restartSpy

        SignalSpy {
        }
    }
}
