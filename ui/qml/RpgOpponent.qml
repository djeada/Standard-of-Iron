import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

// Whom the commander is up against, on a piece of wall of his own at the right edge of
// the screen: his life as battlements, his guard as a shield. A champion stays there
// while other men come and go, and when he falls, until his name has been read.
Item {
    id: opponent

    // { id, name, nation, epithet, health, max_health, ratio, poise, state } or null.
    // `poise` runs from 1 to 0 as his guard gives way; it is negative without one.
    property var champion: null
    // The man in the sights, or the one the commander has locked on.
    property var faced: null
    property bool locked: false
    property real unit: 1

    readonly property var against: {
        if (slain.running)
            return slain.champion;
        const great = champion && champion.ratio > 0 ? champion : null;
        const common = faced && faced.ratio > 0 ? faced : null;
        return great && !(locked && common && common.id !== great.id) ? great : common;
    }
    // Who is on the wall. He keeps his place until the wall has gone.
    property var said: ({})
    readonly property bool shown: against !== null
    readonly property bool fallen: slain.running
    readonly property bool open: !fallen && !!said.state

    // The last champion seen alive.
    property int _standing: 0

    onAgainstChanged: {
        if (against)
            said = against;
    }

    // The game forgets a dead champion within a second, and a living one the moment he is
    // out of reach.
    onChampionChanged: {
        if (!champion)
            return;
        if (champion.ratio > 0) {
            slain.stop();
            _standing = champion.id;
        } else if (_standing === champion.id) {
            _standing = 0;
            slain.champion = champion;
            slain.restart();
        }
    }

    Timer {
        id: slain

        property var champion: null

        interval: 2600
    }

    implicitWidth: stones.width + ruin.width
    implicitHeight: Math.round(WallStyle.stone_height * unit)
    opacity: shown ? 1 : 0
    visible: opacity > 0

    Behavior on opacity  {
        id: turn

        NumberAnimation {
            duration: turn.targetValue > 0 ? Design.Motion.fast : Design.Motion.normal
        }
    }

    WallEnd {
        id: ruin

        anchors.bottom: parent.bottom
        anchors.right: stones.left
        leftward: true
        unit: opponent.unit
        nation: opponent.said.nation || ""
    }

    Row {
        id: stones

        anchors.right: parent.right

        WallStone {
            objectName: "rpgOpponentGuard"
            live: false
            unit: opponent.unit
            nation: opponent.said.nation || ""
            pattern: 1
            least_width: 118
            visible: opponent.said.poise >= 0 && !opponent.fallen
            words: qsTr("Guard")
            small_words: WallStyle.guard_words(1 - (opponent.said.poise || 0), opponent.open)
            pressing: opponent.open

            BreakingShield {
                unit: opponent.unit
                nation: opponent.said.nation || ""
                strain: 1 - (opponent.said.poise || 0)
                broken: opponent.open
            }
        }

        WallStone {
            id: stone

            objectName: "rpgOpponentStone"
            live: false
            unit: opponent.unit
            nation: opponent.said.nation || ""
            pattern: 2
            width: Math.round(330 * unit)
            words: opponent.said.name || ""
            small_words: opponent.fallen ? qsTr("Slain") : opponent.said.state || qsTr("%1 of %2").arg(opponent.said.health || 0).arg(opponent.said.max_health || 0)
            about: opponent.said.epithet || ""
            pressing: opponent.fallen || opponent.open

            Battlements {
                objectName: "rpgOpponentLife"
                x: stone.width / 2 - width - 12 * unit
                y: 4 * unit - height
                unit: opponent.unit
                nation: opponent.said.nation || ""
                mirrored: true
                value: opponent.said.ratio || 0
                subject: opponent.said.id || 0
            }
        }
    }

    // Who a champion is, over his name.
    Lime {
        objectName: "rpgOpponentEpithet"
        anchors.right: parent.right
        anchors.rightMargin: 14 * opponent.unit
        anchors.bottom: parent.top
        anchors.bottomMargin: 20 * opponent.unit
        text: opponent.said.epithet || ""
        visible: text !== ""
        font.pixelSize: Design.Typography.painted(24, opponent.unit)
    }
}
