import QtQuick 2.15
import QtTest 1.15
import StandardOfIron.Core 1.0 as Core
import StandardOfIron.Design 1.0

TestCase {
    id: testCase

    name: "ComponentLibrary"
    when: windowShown
    width: 640
    height: 480
    visible: true

    function init() {
        Core.UiPreferences.reset_to_defaults();
    }

    function cleanupTestCase() {
        Core.UiPreferences.reset_to_defaults();
    }

    function test_a_progress_fill_does_not_sweep_when_the_bar_is_laid_out() {
        var host = Qt.createQmlObject('import QtQuick 2.15; import StandardOfIron.Design 1.0 as Design; Item { width: 0; height: 20; property alias bar: inner; Design.IronProgressBar { id: inner; anchors.fill: parent; value: 0.75 } }', testCase, "progressLayoutHost");
        verify(host !== null);
        wait(0);
        host.width = 200;
        wait(0);
        var fill = host.bar.contentItem.children[0];
        verify(fill !== null, "progress bar should expose its fill rectangle");
        fuzzyCompare(fill.width, 150.0, 1.0, "the fill must follow the layout immediately, not animate up from empty");
        host.destroy();
    }

    function test_a_progress_fill_still_animates_a_real_value_change() {
        var host = Qt.createQmlObject('import QtQuick 2.15; import StandardOfIron.Design 1.0 as Design; Item { width: 200; height: 20; property alias bar: inner; Design.IronProgressBar { id: inner; anchors.fill: parent; value: 0.0 } }', testCase, "progressValueHost");
        verify(host !== null);
        wait(0);
        host.bar.value = 1.0;
        var fill = host.bar.contentItem.children[0];
        verify(fill.width < 200.0, "a value change should still ease rather than jump");
        tryCompare(fill, "width", 200.0, 2000);
        host.destroy();
    }

    function test_every_published_control_instantiates_data() {
        return [{
                "tag": "IronPanel",
                "qml": "IronPanel {}"
            }, {
                "tag": "IronButton",
                "qml": "IronButton { text: \"Attack\" }"
            }, {
                "tag": "IronIconButton",
                "qml": "IronIconButton {}"
            }, {
                "tag": "IronTabBar",
                "qml": "IronTabBar {}"
            }, {
                "tag": "IronTooltip",
                "qml": "IronTooltip {}"
            }, {
                "tag": "IronCommandTooltip",
                "qml": "IronCommandTooltip { title: \"Guard\" }"
            }, {
                "tag": "IronDialog",
                "qml": "IronDialog {}"
            }, {
                "tag": "IronDropdown",
                "qml": "IronDropdown { model: [\"a\", \"b\"] }"
            }, {
                "tag": "IronSlider",
                "qml": "IronSlider {}"
            }, {
                "tag": "IronProgressBar",
                "qml": "IronProgressBar {}"
            }, {
                "tag": "IronListRow",
                "qml": "IronListRow {}"
            }, {
                "tag": "IronTreeRow",
                "qml": "IronTreeRow {}"
            }, {
                "tag": "IronContextMenu",
                "qml": "IronContextMenu {}"
            }, {
                "tag": "IronBadge",
                "qml": "IronBadge { text: \"3\" }"
            }, {
                "tag": "IronDivider",
                "qml": "IronDivider {}"
            }, {
                "tag": "IronSearchField",
                "qml": "IronSearchField {}"
            }, {
                "tag": "IronHotkeyLabel",
                "qml": "IronHotkeyLabel { text: \"Q\" }"
            }, {
                "tag": "IronUnitCard",
                "qml": "IronUnitCard { unitName: \"Spearmen\" }"
            }, {
                "tag": "IronCommandButton",
                "qml": "IronCommandButton {}"
            }, {
                "tag": "IronVectorIcon",
                "qml": "IronVectorIcon { iconId: \"repair\" }"
            }, {
                "tag": "IronActivityIcon",
                "qml": "IronActivityIcon { activity: \"chop_wood\" }"
            }, {
                "tag": "IronOutcomeOverlay",
                "qml": "IronOutcomeOverlay {}"
            }, {
                "tag": "IronObjectiveRow",
                "qml": "IronObjectiveRow {}"
            }, {
                "tag": "IronResourceCounter",
                "qml": "IronResourceCounter { amount: 12 }"
            }, {
                "tag": "IronInspectorSection",
                "qml": "IronInspectorSection {}"
            }, {
                "tag": "IronCheckBox",
                "qml": "IronCheckBox { text: \"Reduced motion\" }"
            }, {
                "tag": "IronSelectionSummary",
                "qml": "IronSelectionSummary {}"
            }, {
                "tag": "IronSpotlight",
                "qml": "IronSpotlight {}"
            }, {
                "tag": "IronNotification",
                "qml": "IronNotification { message: \"Ready\" }"
            }, {
                "tag": "NotificationHost",
                "qml": "NotificationHost {}"
            }, {
                "tag": "BriefingLayout",
                "qml": "BriefingLayout {}"
            }, {
                "tag": "OutcomeLayout",
                "qml": "OutcomeLayout {}"
            }, {
                "tag": "GameShell",
                "qml": "GameShell {}"
            }, {
                "tag": "ToolShell",
                "qml": "ToolShell {}"
            }, {
                "tag": "ComponentGallery",
                "qml": "ComponentGallery {}"
            }, {
                "tag": "IronScreenBackdrop",
                "qml": "IronScreenBackdrop {}"
            }, {
                "tag": "IronScreenFrame",
                "qml": "IronScreenFrame {}"
            }, {
                "tag": "IronScreenHeader",
                "qml": "IronScreenHeader { title: \"Skirmish\" }"
            }, {
                "tag": "IronSetupLayout",
                "qml": "IronSetupLayout { title: \"Missions\"; listTitle: \"Dispatches\" }"
            }, {
                "tag": "IronSectionHeading",
                "qml": "IronSectionHeading { text: \"Battlefields\" }"
            }, {
                "tag": "IronRule",
                "qml": "IronRule {}"
            }, {
                "tag": "IronNavRow",
                "qml": "IronNavRow { text: \"Audio\" }"
            }, {
                "tag": "IronWell",
                "qml": "IronWell {}"
            }, {
                "tag": "IronTextField",
                "qml": "IronTextField { placeholderText: \"Name\" }"
            }, {
                "tag": "IronTab",
                "qml": "IronTab { text: \"Economy\" }"
            }, {
                "tag": "IronEmptyState",
                "qml": "IronEmptyState { text: \"Nothing recorded yet.\" }"
            }];
    }

    function test_every_published_control_instantiates(data) {
        var object = Qt.createQmlObject("import QtQuick 2.15\nimport StandardOfIron.Design 1.0\n" + data.qml, testCase, data.tag);
        verify(object !== null, data.tag + " failed to instantiate");
        object.destroy();
    }

    function test_button_exposes_its_disabled_reason_to_assistive_tech() {
        var button = buttonComponent.createObject(testCase, {
                "text": "Recruit",
                "enabled": false,
                "disabledReason": "Not enough supplies"
            });
        compare(button.Accessible.name, "Recruit");
        compare(button.Accessible.description, "Not enough supplies");
        button.destroy();
    }

    function test_focus_ring_can_be_forced_on_for_pointer_focus() {
        var button = buttonComponent.createObject(testCase, {
                "text": "Recruit"
            });
        button.forceActiveFocus(Qt.MouseFocusReason);
        verify(!button.showFocusRing, "pointer focus should stay quiet by default");
        Core.UiPreferences.alwaysShowFocus = true;
        verify(button.showFocusRing, "forced focus ring did not appear");
        button.destroy();
    }

    function test_ui_scale_grows_the_button_height() {
        var button = buttonComponent.createObject(testCase, {
                "text": "Recruit"
            });
        var baseHeight = button.implicitHeight;
        Core.UiPreferences.uiScale = 1.75;
        verify(button.implicitHeight > baseHeight, "button ignored the UI scale");
        button.destroy();
    }

    function test_a_screen_backdrop_keeps_clicks_and_wheel_from_what_is_below() {
        var host = createTemporaryObject(backdropHostComponent, testCase);
        verify(host !== null);
        mouseClick(host, 40, 40);
        mouseWheel(host, 40, 40, 0, -120);
        compare(host.clicks, 0, "a click went through the screen to what is behind it");
        compare(host.wheelEvents, 0, "the wheel scrolled what is behind the screen");
        verify(!host.backdrop.showsArt, "a backdrop with no art claims to show some");
        host.backdrop.art = "qrc:/missing.png";
        verify(host.backdrop.showsArt);
        host.backdrop.overBattle = true;
        verify(!host.backdrop.showsArt, "the camp is painted over a running battle");
    }

    function test_a_screen_frame_pads_whatever_is_put_in_it() {
        var host = createTemporaryObject(frameHostComponent, testCase);
        verify(host !== null);
        var inside = host.inside.mapToItem(host.frame, 0, 0);
        compare(inside.x, host.frame.framePadding);
        compare(inside.y, host.frame.framePadding);
        compare(host.inside.width, host.frame.width - host.frame.framePadding * 2);
    }

    function test_a_screen_header_drops_its_subtitle_when_compact() {
        var header = Qt.createQmlObject("import QtQuick 2.15\nimport StandardOfIron.Design 1.0\nIronScreenHeader { width: 600; title: \"Skirmish\"; subtitle: \"Pick a battlefield.\" }", testCase, "header");
        var subtitle = findChild(header, "screenHeaderSubtitle");
        var title = findChild(header, "screenHeaderTitle");
        verify(subtitle.visible);
        var full = title.font.pixelSize;
        header.compact = true;
        verify(!subtitle.visible, "a compact header still spends a line on its subtitle");
        verify(title.font.pixelSize < full, "a compact header keeps the full-size title");
        header.destroy();
    }

    function test_a_question_dims_what_is_behind_it_without_hiding_it() {
        var host = Qt.createQmlObject('import QtQuick 2.15; import QtQuick.Controls 2.15; import StandardOfIron.Design 1.0 as Design; Item { width: 640; height: 480; property alias dialog: question; readonly property Item above: Overlay.overlay; Design.IronDialog { id: question } }', testCase, "dialogHost");
        verify(host !== null);
        host.dialog.open();
        tryCompare(host.dialog, "opened", true);
        var shades = Array.from(host.above.children).filter(function (item) {
                return item.color !== undefined;
            });
        compare(shades.length, 1, "an open question lays one shade over the screen");
        var cover = shades[0].color.a * shades[0].opacity;
        verify(cover > 0.4 && cover < 0.8, "the shade covers " + cover + " of the battle behind the question");
        host.dialog.close();
        host.destroy();
    }

    function test_a_picked_row_is_leather_not_red() {
        verify(!Qt.colorEqual(Theme.rowColor(true, false), Theme.rowColor(false, false)), "a picked row looks like the rest");
        verify(!Qt.colorEqual(Theme.rowColor(false, true), Theme.rowColor(false, false)), "hovering a row shows nothing");
        verify(!Qt.colorEqual(Theme.rowColor(true, false), Theme.selection), "selection borrowed the colour of the order to march");
    }

    function test_a_panel_can_pass_wheel_input_without_passing_clicks() {
        var host = createTemporaryObject(panelHostComponent, testCase);
        verify(host !== null);
        mouseWheel(host, 50, 50, 0, -120);
        compare(host.wheelEvents, 0);
        host.panel.shieldsWheel = false;
        mouseWheel(host, 50, 50, 0, -120);
        compare(host.wheelEvents, 1);
        mouseClick(host, 50, 50);
        compare(host.clicks, 0);
    }

    Component {
        id: panelHostComponent

        Item {
            id: host

            property alias panel: panel
            property int wheelEvents: 0
            property int clicks: 0

            width: 120
            height: 120

            MouseArea {
                anchors.fill: parent
                onWheel: host.wheelEvents++
                onClicked: host.clicks++
            }

            IronPanel {
                id: panel

                anchors.fill: parent
            }
        }
    }

    Component {
        id: backdropHostComponent

        Item {
            id: backdropHost

            property alias backdrop: backdrop
            property int wheelEvents: 0
            property int clicks: 0

            width: 120
            height: 120

            MouseArea {
                anchors.fill: parent
                onWheel: backdropHost.wheelEvents++
                onClicked: backdropHost.clicks++
            }

            IronScreenBackdrop {
                id: backdrop
            }
        }
    }

    Component {
        id: frameHostComponent

        Item {
            property alias frame: frame
            property alias inside: inside

            width: 400
            height: 300

            IronScreenFrame {
                id: frame

                anchors.fill: parent

                Item {
                    id: inside

                    anchors.fill: parent
                }
            }
        }
    }

    Component {
        id: buttonComponent

        IronButton {
        }
    }
}
