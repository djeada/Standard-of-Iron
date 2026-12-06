import QtQuick 2.15
import QtTest 1.15
import StandardOfIron.Design 1.0
import "../../../ui/qml"

TestCase {
    id: testCase

    name: "MultiplayerLobby"
    when: windowShown
    width: 1280
    height: 720
    visible: true

    Component {
        id: sessionComponent

        QtObject {
            property int default_port: 47624
            property var chat: []
            property var calls: []
            property bool hosting: true
            property bool host_ready: false
            property var state: ({
                    "phase": "lobby",
                    "role": hosting ? "host" : "guest",
                    "port": 47624,
                    "local_addresses": ["192.168.1.20"],
                    "map": ":/assets/maps/map_forest.json",
                    "starting_gold": -1,
                    "can_start": false,
                    "waiting_for_ready": true,
                    "blocker": "Waiting for every player to be ready.",
                    "seats": [{
                            "owner": 1,
                            "kind": "human",
                            "name": "Scipio",
                            "nation": "roman_republic",
                            "commander": "",
                            "color": 0,
                            "color_hex": "#e74c3c",
                            "base": "west",
                            "team": 1,
                            "ready": host_ready,
                            "host": true,
                            "local": hosting
                        }, {
                            "owner": 2,
                            "kind": "human",
                            "name": "Hasdrubal",
                            "nation": "carthage",
                            "commander": "",
                            "color": 1,
                            "color_hex": "#3c78de",
                            "base": "east",
                            "team": 2,
                            "ready": true,
                            "host": false,
                            "local": !hosting
                        }]
                })

            function say(text) {
                calls = calls.concat([["say", text]]);
            }

            function set_ready(ready) {
                calls = calls.concat([["ready", ready]]);
            }

            function set_seat_base(owner, key) {
                calls = calls.concat([["base", owner, key]]);
            }
        }
    }

    Component {
        id: setupComponent

        QtObject {
            property var maps: [{
                    "name": "Forest",
                    "path": ":/assets/maps/map_forest.json",
                    "description": "Woods and a ford."
                }]
            property var nations: [{
                    "id": "roman_republic",
                    "name": "Roman Republic"
                }, {
                    "id": "carthage",
                    "name": "Carthage"
                }]

            function start_loading_maps() {
            }

            function map_bases(path) {
                return [{
                        "key": "west",
                        "name": "West",
                        "previewX": 0.2,
                        "previewY": 0.5
                    }, {
                        "key": "east",
                        "name": "East",
                        "previewX": 0.8,
                        "previewY": 0.5
                    }, {
                        "key": "north",
                        "name": "North",
                        "previewX": 0.5,
                        "previewY": 0.2
                    }];
            }

            function commanders_for_nation(nation) {
                return [{
                        "troop": nation + "_first",
                        "display_name": "First of " + nation
                    }];
            }
        }
    }

    Component {
        id: panelComponent

        MultiplayerPanel {
            width: testCase.width
            height: testCase.height
        }
    }

    function make(hosting) {
        var session = createTemporaryObject(sessionComponent, testCase, {
                "hosting": hosting
            });
        var setup = createTemporaryObject(setupComponent, testCase);
        var panel = createTemporaryObject(panelComponent, testCase, {
                "session": session,
                "setup": setup
            });
        verify(panel !== null, "the multiplayer panel was not created");
        waitForRendering(panel);
        return panel;
    }

    function test_the_host_marks_ready_like_everyone_else() {
        var panel = make(true);
        var button = findChild(panel, "multiplayerReadyButton");
        compare(button.visible, true);
        compare(findChild(panel, "multiplayerStartButton").enabled, false);
        compare(panel.ready_human_count, 1);
        mouseClick(button);
        compare(panel.session.calls, [["ready", true]]);
    }

    function test_the_chat_is_open_for_as_long_as_the_lobby_is() {
        var panel = make(false);
        var chat = findChild(panel, "multiplayerChat");
        compare(chat.visible, true);
        var input = findChild(chat, "chatInput");
        mouseClick(input);
        input.text = "ave";
        keyClick(Qt.Key_Return);
        compare(panel.session.calls, [["say", "ave"]]);
        compare(chat.visible, true);
    }

    function test_a_base_click_places_the_side_being_edited() {
        var panel = make(true);
        panel.claim_base("north");
        panel.focused_owner = 2;
        panel.claim_base("west");
        compare(panel.session.calls, [["base", 1, "north"], ["base", 2, "west"]]);
    }

    function test_a_guest_only_places_their_own_army() {
        var panel = make(false);
        panel.focused_owner = 1;
        panel.claim_base("north");
        compare(panel.session.calls, [["base", 2, "north"]]);
    }
}
