import QtQuick 2.15
import StandardOfIron 1.0
import StandardOfIron.Core 1.0
import StandardOfIron.Design 1.0 as Design

// The first stone of every wall: the map stands on it, and on its face are the task and
// the words that hold time still, set its pace and turn the page.
WallStone {
    id: root

    // What there is to tell of the match as a whole.
    required property StateBook facts
    property bool game_is_paused: false
    property real current_speed: 1
    property bool speed_locked: false
    // The wall has a second page, and shows it now.
    property bool has_more: false
    property bool more_open: false
    property string watch_target: ""
    property var tutorial_pins: []
    property bool map_pointed_out: false

    readonly property rect map_zone: Qt.rect(map.x, map.y, map.width, map.height)
    readonly property bool map_drag_active: map.pressed
    readonly property real map_right: map.x + map.width

    signal pause_toggled
    signal speed_changed(real speed)
    signal more_toggled

    pattern: 0
    implicitWidth: Math.round(Math.max((WallStyle.map_side + 12) * unit, small_words_row.implicitWidth + 24 * unit))
    rise: 0
    sentence: true

    // A word of the small line that can be clicked.
    component Word: Text {
        id: word

        property string about: ""
        property bool chosen: false

        signal taken

        color: WallStyle.ink(root.nation)
        font.family: Design.Typography.family
        font.pixelSize: Design.Typography.painted(20, root.unit)
        font.bold: true
        font.underline: word_pointer.containsMouse || activeFocus || chosen
        activeFocusOnTab: true
        Accessible.role: Accessible.Button
        Accessible.name: text
        Accessible.description: about
        Accessible.onPressAction: word.taken()
        Keys.onSpacePressed: word.taken()
        Keys.onReturnPressed: word.taken()

        MouseArea {
            id: word_pointer

            anchors.fill: parent
            anchors.margins: -7 * root.unit
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: {
                Design.UiSound.activate();
                word.taken();
            }
        }

        Design.IronTooltip {
            // Clear of the wall, whose words it would cover.
            y: -height - word.mapToItem(root, 0, 0).y - 8 * root.unit
            visible: word_pointer.containsMouse && word.about !== ""
            text: word.about
        }
    }

    Row {
        id: small_words_row

        parent: root
        anchors.horizontalCenter: parent.horizontalCenter
        y: Math.round((root.words === "" ? 65 : 85) * root.unit - height / 2)
        spacing: 20 * root.unit

        Word {
            objectName: "pauseWord"
            text: root.game_is_paused ? qsTr("Resume") : qsTr("Pause")
            chosen: root.game_is_paused
            about: (root.game_is_paused ? qsTr("Resume (%1)") : qsTr("Pause (%1)")).arg(InputBindings.display_shortcut_for("rts.pause"))
            onTaken: root.pause_toggled()
        }

        Word {
            objectName: "speedWord"
            visible: !root.speed_locked
            text: qsTr("Speed %1").arg(GameSpeeds.label(root.current_speed))
            about: qsTr("Click for the next speed.") + "\n" + qsTr("Speed up %1, slow down %2").arg(InputBindings.display_shortcut_for("rts.speed_up")).arg(InputBindings.display_shortcut_for("rts.speed_down"))
            onTaken: {
                const all = GameSpeeds.options;
                root.speed_changed(all[(GameSpeeds.index_of(root.current_speed) + 1) % all.length]);
            }
        }

        Word {
            objectName: "moreWord"
            visible: root.has_more
            text: root.more_open ? qsTr("Back") : qsTr("More")
            chosen: root.more_open
            about: qsTr("Objectives, camera, and the field manual")
            onTaken: root.more_toggled()
        }
    }

    MinimapView {
        id: map

        parent: root
        objectName: "minimap"
        x: 6 * root.unit
        y: WallStyle.feet * root.unit - height
        width: Math.round(WallStyle.map_side * root.unit)
        height: width
        accessibleName: qsTr("Minimap")
        tip: qsTr("Left click moves the camera, right click orders selected troops.\nVisible: currently scouted, enemies shown.\nExplored: seen before, terrain only.\nUnseen: never scouted.")
        minimap: root.facts.game_ready() ? game.minimap : null
        waveAlerts: root.facts.game_ready() && game.waves ? game.waves.alerts : []
        currentTask: root.watch_target
        tutorialPins: root.tutorial_pins
        taskPins: root.facts.task_pins

        Design.IronSpotlight {
            active: root.map_pointed_out
        }
    }
}
