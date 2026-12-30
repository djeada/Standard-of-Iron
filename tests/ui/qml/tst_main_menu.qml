import QtQuick 2.15
import QtTest 1.15
import StandardOfIron 1.0
import "../../../ui/qml"

TestCase {
    id: testCase

    name: "MainMenu"
    when: windowShown
    width: 1280
    height: 800
    visible: true

    function make_menu(game_started) {
        var menu = menuComponent.createObject(testCase, {
                "game_started": game_started
            });
        verify(menu !== null, "MainMenu failed to instantiate");
        menu.forceActiveFocus();
        verify(menu.activeFocus, "the menu never took the keyboard");
        return menu;
    }

    function test_escape_asks_to_resume_the_battle() {
        var menu = make_menu(true);
        var spy = spyComponent.createObject(testCase, {
                "target": menu,
                "signalName": "resume_requested"
            });
        keyClick(Qt.Key_Escape);
        compare(spy.count, 1, "Esc did not ask to resume the battle");
        spy.destroy();
        menu.destroy();
    }

    function test_escape_keeps_asking_every_time_the_menu_is_reopened() {
        var menu = make_menu(true);
        var spy = spyComponent.createObject(testCase, {
                "target": menu,
                "signalName": "resume_requested"
            });
        for (var round = 0; round < 3; ++round) {
            menu.visible = false;
            menu.visible = true;
            menu.forceActiveFocus();
            keyClick(Qt.Key_Escape);
        }
        compare(spy.count, 3, "Esc stopped resuming after the menu was reopened");
        spy.destroy();
        menu.destroy();
    }

    function test_escape_does_nothing_without_a_battle_to_return_to() {
        var menu = make_menu(false);
        var spy = spyComponent.createObject(testCase, {
                "target": menu,
                "signalName": "resume_requested"
            });
        keyClick(Qt.Key_Escape);
        compare(spy.count, 0, "Esc resumed a battle that was never started");
        spy.destroy();
        menu.destroy();
    }

    function test_the_menu_swallows_clicks_meant_for_nothing_behind_it() {
        var below = catcherComponent.createObject(testCase);
        below.z = -1;
        var menu = make_menu(true);
        mouseClick(testCase, 6, 6);
        compare(below.hits, 0, "a click on the menu reached the battlefield behind it");
        menu.destroy();
        below.destroy();
    }

    function test_a_click_on_the_menu_leaves_the_keyboard_with_the_menu() {
        var below = catcherComponent.createObject(testCase);
        below.z = -1;
        var menu = make_menu(true);
        mouseClick(testCase, 6, 6);
        verify(menu.activeFocus, "clicking the menu handed the keyboard back to the battlefield");
        menu.destroy();
        below.destroy();
    }

    function command_list(item) {
        if (!item)
            return null;
        if (item.model !== undefined && item.count !== undefined && item.contentHeight !== undefined)
            return item;
        for (var i = 0; i < item.children.length; ++i) {
            var found = command_list(item.children[i]);
            if (found)
                return found;
        }
        return null;
    }

    function test_every_command_fits_on_compact_and_laptop_screens_data() {
        return [{
                "tag": "battle",
                "inBattle": true
            }, {
                "tag": "front",
                "inBattle": false
            }];
    }

    function test_every_command_fits_on_compact_and_laptop_screens(data) {
        var sizes = [[390, 740], [820, 720], [1280, 720], [1366, 768]];
        for (var k = 0; k < sizes.length; ++k) {
            var host = sizedMenuComponent.createObject(testCase, {
                    "width": sizes[k][0],
                    "height": sizes[k][1],
                    "inBattle": data.inBattle
                });
            waitForRendering(host);
            var heading = findChild(host, "mainMenuTitle");
            verify(heading !== null && heading.label.contentWidth > 0);
            verify(!heading.label.truncated, "the full title must fit on a " + host.width + "px screen");
            var list = command_list(host);
            verify(list !== null, "the command list was not found");
            var origin = list.mapToItem(host, 0, 0);
            verify(origin.x >= 0 && origin.x + list.width <= host.width + 1, sizes[k][0] + "px wide window clips the command list");
            verify(list.contentHeight <= list.height + 1, sizes[k][0] + "x" + sizes[k][1] + " hides commands below the fold: " + list.contentHeight + " > " + list.height);
            host.destroy();
        }
    }

    function test_starting_a_battle_selects_resume_battle_instead_of_the_front_menu_mode() {
        var menu = make_menu(false);
        var list = command_list(menu);
        verify(list !== null, "the command list was not found");
        list.currentIndex = menu.index_of_entry("skirmish");
        compare(list.model.get(list.currentIndex).idStr, "skirmish");
        menu.game_started = true;
        compare(list.model.get(list.currentIndex).idStr, "resume", "opening the pause menu kept Play Skirmish selected instead of Resume battle");
        menu.destroy();
    }

    function find_named(item, name) {
        if (!item)
            return null;
        if (item.objectName === name)
            return item;
        for (var i = 0; i < item.children.length; ++i) {
            var found = find_named(item.children[i], name);
            if (found)
                return found;
        }
        return null;
    }

    function test_credits_are_reachable_with_the_keyboard() {
        var menu = make_menu(false);
        var list = command_list(menu);
        var spy = spyComponent.createObject(testCase, {
                "target": menu,
                "signalName": "open_credits"
            });
        var index = menu.index_of_entry("credits");
        verify(index >= 0);
        list.currentIndex = index;
        keyClick(Qt.Key_Return);
        compare(spy.count, 1);
        spy.destroy();
        menu.destroy();
    }

    function test_mods_are_reachable_and_only_active_mods_block_multiplayer() {
        var menu = make_menu(false);
        var list = command_list(menu);
        var mods = spyComponent.createObject(testCase, {
                "target": menu,
                "signalName": "open_mods"
            });
        var network = spyComponent.createObject(testCase, {
                "target": menu,
                "signalName": "open_multiplayer"
            });
        var multiplayer = menu.index_of_entry("multiplayer");
        verify(multiplayer >= 0);
        list.currentIndex = menu.index_of_entry("mods");
        verify(list.currentIndex >= 0);
        keyClick(Qt.Key_Return);
        compare(mods.count, 1);
        list.currentIndex = multiplayer;
        menu.mods_active = true;
        verify(list.currentIndex !== multiplayer);
        menu.trigger_selection(multiplayer);
        compare(network.count, 0);
        menu.mods_active = false;
        menu.trigger_selection(multiplayer);
        compare(network.count, 1);
        menu.game_started = true;
        compare(menu.index_of_entry("mods"), -1);
        mods.destroy();
        network.destroy();
        menu.destroy();
    }

    function test_the_pause_menu_keeps_only_battle_actions() {
        var menu = make_menu(true);
        var list = command_list(menu);
        verify(list !== null, "the command list was not found");
        var ids = [];
        for (var i = 0; i < list.model.count; ++i)
            ids.push(list.model.get(i).idStr);
        compare(ids.join(","), "resume,objectives,save,load,restart,settings,help,abandon,exit", "the pause menu still offers front-menu modes");
        menu.destroy();
    }

    function test_the_pause_menu_lets_the_battlefield_show_through() {
        var menu = make_menu(true);
        var base = find_named(menu, "mainMenuBase");
        var backdrop = find_named(menu, "mainMenuBackdrop");
        verify(base !== null && backdrop !== null, "menu base layers not found");
        verify(base.opacity < 0.6, "the pause menu still paints an opaque base over the battle: " + base.opacity);
        verify(!backdrop.visible, "the pause menu still paints the painted backdrop over the battle");
        menu.game_started = false;
        compare(base.opacity, 1, "the front menu lost its opaque base");
        verify(backdrop.visible, "the front menu lost its painted backdrop");
        menu.destroy();
    }

    function test_the_two_captains_open_their_war() {
        var host = sizedMenuComponent.createObject(testCase, {
                "width": 1600,
                "height": 900
            });
        var menu = host.children[0];
        menu.game_started = false;
        var spy = spyComponent.createObject(testCase, {
                "target": menu,
                "signalName": "open_commander"
            });
        wait(800);
        var keys = ["hannibal", "scipio"];
        var names = ["Hannibal Barca, March the campaign", "Scipio Africanus, Fight a skirmish"];
        for (var k = 0; k < keys.length; ++k) {
            var plaque = find_named(menu, "mainMenuCaptain_" + keys[k]);
            verify(plaque !== null, "plaque " + keys[k] + " not found");
            compare(plaque.Accessible.role, Accessible.Button);
            compare(plaque.Accessible.name, names[k]);
            plaque.Accessible.pressAction();
            compare(spy.count, 2 * k + 1, "accessible press should open " + keys[k] + " exactly once");
            compare(spy.signalArguments[2 * k][0], keys[k]);
            mouseClick(plaque, plaque.width / 2, plaque.height / 2);
            compare(spy.count, 2 * k + 2, "clicking the " + keys[k] + " plaque should open it exactly once");
            compare(spy.signalArguments[2 * k + 1][0], keys[k]);
        }
        spy.destroy();
        host.destroy();
    }

    function test_laptop_menu_keeps_command_descriptions_visible() {
        var host = sizedMenuComponent.createObject(testCase, {
                "width": 1280,
                "height": 720,
                "inBattle": false
            });
        var list = command_list(host);
        verify(list !== null);
        tryVerify(function () {
                return list.currentItem !== null;
            });
        var description = findChild(list.currentItem, "menuCommandDescription");
        verify(description !== null);
        tryVerify(function () {
                return description.visible && description.height > 0;
            });
        host.destroy();
    }

    Component {
        id: sizedMenuComponent

        Item {
            property bool inBattle: true

            MainMenu {
                anchors.fill: parent
                game_started: parent.inBattle
            }
        }
    }

    Component {
        id: menuComponent

        MainMenu {
        }
    }

    Component {
        id: catcherComponent

        MouseArea {
            property int hits: 0

            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            onPressed: {
                hits += 1;
                forceActiveFocus();
            }
        }
    }

    Component {
        id: spyComponent

        SignalSpy {
        }
    }
}
