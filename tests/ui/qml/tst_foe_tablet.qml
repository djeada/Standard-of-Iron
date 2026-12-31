import QtQuick 2.15
import QtTest 1.15
import StandardOfIron.Design 1.0 as Design
import "../../../ui/qml" as UI

TestCase {
    id: bench

    name: "FoeTablet"
    when: windowShown
    visible: true
    width: 1280
    height: 720

    readonly property var hanno: ({
            "id": 7,
            "name": "Hanno the Great",
            "epithet": "Master of the Libyan Spears",
            "nation": "carthage",
            "kind": "carthage_spear_commander",
            "building": false,
            "ratio": 1,
            "guard": 1,
            "guard_broken": false,
            "staggered": false,
            "joints": [],
            "phase": 0,
            "breath_tenths": 0
        })

    UI.FoeTablet {
        id: tablet

        anchors.horizontalCenter: parent.horizontalCenter
        unit: 0.75
    }

    function but(foe, changes) {
        return Object.assign({}, foe, changes);
    }

    function part(name) {
        return findChild(tablet, name);
    }

    function init() {
        tablet.foe = null;
        tryVerify(() => !tablet.visible, 1000);
    }

    function test_nobody_leaves_the_field_free() {
        compare(tablet.reach, 0);
        tablet.foe = ({});
        verify(!tablet.shown, "an empty record is nobody");
    }

    function test_he_is_named_with_his_life_and_his_guard() {
        tablet.foe = but(hanno, {
                "ratio": 0.42,
                "guard": 0.5
            });
        tryCompare(tablet, "opacity", 1);
        verify(tablet.reach > 0);
        compare(part("foeName").text, "Hanno the Great");
        verify(part("foeName").flanked);
        compare(part("foeLife").held, 42);
        verify(part("foeGuard").visible && !part("foePicture").visible);
        compare(part("foeNews").text, "Master of the Libyan Spears");
        tryCompare(part("foeVerdict"), "opacity", 0, 200);
    }

    function test_a_scratch_leaves_the_last_flake() {
        tablet.foe = but(hanno, {
                "ratio": 0.001
            });
        compare(part("foeLife").held, 1, "he is still alive");
    }

    function test_a_broken_guard_is_called_out() {
        tablet.foe = hanno;
        tablet.foe = but(hanno, {
                "guard": 0,
                "guard_broken": true
            });
        compare(part("foeNews").text, "Guard broken");
        verify(part("foeGuard").broken);
    }

    function test_the_verdict_stands_until_he_is_gone() {
        tablet.foe = hanno;
        tablet.foe = but(hanno, {
                "ratio": 0
            });
        tryCompare(part("foeVerdict"), "opacity", 1, 2000);
        compare(part("foeVerdict").text, "Slain");
        tablet.foe = null;
        compare(part("foeName").text, "Hanno the Great", "the name left before the tablet");
    }

    function test_a_barracks_is_razed_and_has_a_picture_for_a_shield() {
        tablet.foe = but(hanno, {
                "id": 10,
                "name": "Barracks",
                "epithet": "",
                "kind": "barracks",
                "building": true,
                "guard": -1,
                "ratio": 0
            });
        tryCompare(tablet, "opacity", 1);
        verify(!part("foeGuard").visible && part("foePicture").visible);
        compare(tablet.verdict, "Razed");
    }

    function test_the_dragon_shows_where_he_changes() {
        tablet.foe = but(hanno, {
                "id": 9,
                "name": "Cinder Warden",
                "epithet": "",
                "nation": "iron_sepulcher",
                "kind": "iron_dragon",
                "guard": -1,
                "joints": [2 / 3, 1 / 3],
                "phase": 2
            });
        compare(part("foeNews").text, "II · Lingering fire");
        tablet.foe = but(tablet.foe, {
                "breath_tenths": 15
            });
        verify(part("foeNews").text.indexOf("1.5") >= 0, "the fire is announced");
    }

    function test_the_longest_name_stays_on_the_stone() {
        tablet.foe = but(hanno, {
                "name": "Quintus Fabius Maximus Verrucosus Cunctator"
            });
        const name = part("foeName");
        verify(!name.flanked);
        verify(!name.truncated);
        verify(name.paintedWidth <= 480 * tablet.unit + 1);
    }
}
