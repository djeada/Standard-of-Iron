import QtQuick 2.15
import QtQuick.Window 2.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design

// The wall of somebody who watches others fight: the map, then every army on a stone of
// its own nation. The camera follows the one you click.
Item {
    id: wall

    required property StateBook facts
    property bool game_is_paused: false
    property real current_speed: 1
    property bool speed_locked: false
    property int selection_tick: 0
    property var engine: (typeof game !== 'undefined') ? game : null

    signal follow_requested(int owner_id)
    signal pause_toggled
    signal speed_changed(real speed)

    readonly property real natural_unit: WallStyle.unit_for(Window.height > 0 ? Window.height : 1080)
    readonly property int most_men: board.length > 4 ? 6 : board.length > 2 ? 12 : 24
    // What the wall would measure at its natural size, the broken stones at its ends included.
    readonly property real length: {
        let total = WallStyle.map_side + 12 + 90;
        for (const army of wall.board)
            total += Math.max(WallStyle.length_of(army.name) + 24, 210);
        return total;
    }
    readonly property real unit: natural_unit * Math.max(0.6, Math.min(1, wall.width / (wall.length * natural_unit)))

    readonly property real standing_height: Math.round((WallStyle.stone_height + WallStyle.rise) * unit)
    readonly property rect map_zone: Qt.rect(map_stone.map_zone.x, row.y + map_stone.map_zone.y, map_stone.map_zone.width, map_stone.map_zone.height)
    readonly property bool map_drag_active: map_stone.map_drag_active

    readonly property int followed: engine && engine.selected_player_id > 0 ? engine.selected_player_id : -1
    property var board: []

    function contenders() {
        if (!wall.engine)
            return [];
        return wall.engine.owner_info.filter(owner => (owner.type === "Player" || owner.type === "AI") && owner.is_contender !== false).map(owner => {
                const stats = wall.engine.get_player_stats(owner.id);
                const state = owner.state || {};
                return {
                    "ownerId": owner.id,
                    "name": owner.name,
                    "accent": owner.color,
                    "teamId": owner.team_id,
                    "nation": owner.nation || "",
                    "manpower": state.manpower || 0,
                    "manpowerCap": state.manpower_cap || 0,
                    "kills": stats.enemiesKilled,
                    "losses": stats.losses,
                    "lossesToWild": stats.lossesToWild || 0,
                    "trained": stats.troopsRecruited,
                    "holdings": stats.barracksOwned
                };
            }).sort((a, b) => a.teamId - b.teamId || a.ownerId - b.ownerId);
    }

    function refresh() {
        wall.board = wall.contenders();
    }

    function follow_next(step) {
        const count = wall.board.length;
        if (count === 0)
            return;
        const at = Math.max(0, wall.board.findIndex(army => army.ownerId === wall.followed));
        wall.follow_requested(wall.board[(at + step + count) % count].ownerId);
    }

    function blocks_pointer(px, py) {
        return px < row.width && py >= row.y;
    }

    onEngineChanged: refresh()
    onSelection_tickChanged: refresh()
    Component.onCompleted: refresh()

    Timer {
        interval: 500
        repeat: true
        running: wall.visible
        onTriggered: wall.refresh()
    }

    TroopReport {
        id: report
    }

    Row {
        id: row

        anchors.left: parent.left
        anchors.bottom: parent.bottom
        height: Math.round(WallStyle.stone_height * wall.unit)

        MapStone {
            id: map_stone

            objectName: "mapStone"
            unit: wall.unit
            nation: wall.board.length > 0 ? wall.board[0].nation : ""
            facts: wall.facts
            game_is_paused: wall.game_is_paused
            current_speed: wall.current_speed
            speed_locked: wall.speed_locked
            words: qsTr("You are watching")
            live: false
            onPause_toggled: wall.pause_toggled()
            onSpeed_changed: function (speed) {
                wall.speed_changed(speed);
            }
        }

        Repeater {
            // By number: the stones stay while the figures on them change.
            model: wall.board.length

            delegate: SquadStone {
                id: army_stone

                required property int index
                readonly property var army: wall.board[index] || ({})
                readonly property bool beaten: army.manpower === 0 && army.holdings === 0

                objectName: "armyStone_" + index
                unit: wall.unit
                nation: army.nation || ""
                pattern: index + 1
                least_width: Math.max(210, least_width_of(most_men))
                most_men: wall.most_men
                chosen: army.ownerId === wall.followed
                possible: !beaten
                group: ({
                        "typeKey": "swordsman",
                        "name": army.name,
                        "nation": army.nation,
                        "soldiers": army.manpower,
                        "maxSoldiers": army.manpowerCap
                    })
                about: beaten ? qsTr("This army is beaten.") : qsTr("Click to follow this army.")
                tooltip.summary: army.nation ? Design.FactionTheme.nameFor(army.nation) : ""
                tooltip.details: tooltip.visible ? [report.fact(qsTr("Men"), qsTr("%1 of %2").arg(army.manpower).arg(army.manpowerCap)), report.fact(qsTr("Barracks"), army.holdings), report.fact(qsTr("Recruited"), army.trained), report.fact(qsTr("Enemies killed"), army.kills), report.fact(qsTr("Men lost"), army.lossesToWild > 0 ? qsTr("%1, of them %2 to beasts and the dead").arg(army.losses).arg(army.lossesToWild) : army.losses)] : []
                tooltip.status: about
                onTaken: wall.follow_requested(army.ownerId)

                // The colour by which the army is known in the field and on the map.
                Rectangle {
                    parent: army_stone
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: Math.round((WallStyle.stone_height - 7) * wall.unit)
                    width: parent.width - 20 * wall.unit
                    height: Math.max(3, Math.round(5 * wall.unit))
                    color: army_stone.army.accent || "transparent"
                }
            }
        }
    }

    WallEnd {
        anchors.bottom: parent.bottom
        anchors.left: row.right
        unit: wall.unit
        nation: wall.board.length > 0 ? wall.board[wall.board.length - 1].nation : ""
    }
}
