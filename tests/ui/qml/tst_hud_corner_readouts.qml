import QtQuick 2.15
import QtTest 1.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0
import "../../../ui/qml"
import StandardOfIron.Core 1.0

TestCase {
    id: testCase

    name: "HudCornerReadouts"
    when: windowShown
    width: 1280
    height: 720
    visible: true

    property bool showed_fps: false

    HUD {
        id: hud

        anchors.fill: parent
    }

    function initTestCase() {
        testCase.showed_fps = UiPreferences.showFps;
    }

    function cleanupTestCase() {
        UiPreferences.showFps = testCase.showed_fps;
    }

    // Playtest: the counter was switched on in the settings and nothing appeared.
    function test_the_frame_rate_counts_the_pictures_shown() {
        UiPreferences.showFps = true;
        var readout = findChild(hud, "fpsReadout");
        verify(readout !== null);
        verify(readout.visible);
        tryVerify(function () {
                readout.color = readout.color === Theme.textPrimary ? Theme.textSecondary : Theme.textPrimary;
                return parseInt(readout.text) > 0;
            }, 5000, "the counter stays at '" + readout.text + "'");
    }

    // Playtest: the camera hint lay over the card of the order being placed.
    function test_the_camera_hint_ends_above_what_stands_on_the_bottom_bar() {
        var dock = findChild(hud, "cameraLegendDock");
        verify(dock !== null);
        var free = hud.height - hud.bottom_panel_height - hud.bottom_left_badge_height;
        verify(dock.y + dock.height <= free);
        var panel = findChild(hud, "formationPanel");
        verify(panel !== null);
        panel.placing = true;
        panel.visible = true;
        verify(panel.height > 0);
        verify(hud.bottom_left_badge_height >= panel.height);
        verify(!dock.visible || dock.y + dock.height <= panel.y, "hint ends at " + (dock.y + dock.height) + ", panel starts at " + panel.y);
    }
}
