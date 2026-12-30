import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

// The selected men of one kind, on a stone of their own. A man who fell leaves an empty
// ring. Somebody who stands alone loses his paint from the head down as he is wounded.
WallStone {
    id: root

    // What the game says of the group: typeKey, nation, count, soldiers, maxSoldiers, health
    property var group: ({})
    // The most men that are drawn; the wall lowers it when it is crowded.
    property int most_men: 30

    readonly property int strength: group.maxSoldiers || 0
    readonly property bool counted: strength > (group.count || 1)
    readonly property int spots: spots_of(most_men)
    readonly property int standing: counted ? Math.ceil(spots * (group.soldiers || 0) / strength) : spots
    readonly property bool alone: spots <= 3
    readonly property int ranks: ranks_of(spots)
    readonly property int files: Math.ceil(spots / ranks)
    readonly property real file_step: (alone ? 66 : 23) * unit
    readonly property real rank_step: 9 * unit
    readonly property string kind: String(group.typeKey || "")

    function spots_of(most) {
        return Math.max(1, Math.min(most, counted ? strength : group.count || 1));
    }

    function ranks_of(men) {
        return men <= 3 ? 1 : men <= 8 ? 2 : 3;
    }

    // How long the stone has to be, in units, to carry that many men.
    function least_width_of(most) {
        const men = spots_of(most);
        return Math.ceil(men / ranks_of(men)) * (men <= 3 ? 66 : 23) + 38;
    }

    // How many of them are left.
    readonly property string tally: counted ? qsTr("%1 of %2").arg(group.soldiers || 0).arg(strength) : group.count > 1 ? String(group.count) : qsTr("%1%").arg(Math.round((group.health || 0) * 100))
    words: group.name || ""
    small_words: tally
    least_width: least_width_of(most_men)
    rise: alone ? 96 : 62

    Repeater {
        model: root.spots

        delegate: Item {
            id: spot

            required property int index
            // The files are filled from the front, so the gaps open at the end of the line.
            readonly property int file: Math.floor(index / root.ranks)
            readonly property int rank: root.ranks - 1 - index % root.ranks
            readonly property bool here: index < root.standing

            x: (file - (root.files - 1) / 2) * root.file_step + (rank - (root.ranks - 1) / 2) * 5 * root.unit
            y: -rank * root.rank_step + (root.ranks > 1 ? 6 * root.unit : 0)
            z: -rank

            Image {
                x: -width / 2
                y: -height / 2
                width: 20 * root.unit
                height: 8 * root.unit
                visible: !spot.here
                source: "qrc:/assets/ui/wall/empty.png"
                mipmap: true
            }

            Miniature {
                x: -width / 2
                y: below_feet - height
                visible: spot.here
                picture: WallStyle.figure(root.kind)
                nation: root.group.nation || ""
                unit: root.unit * (root.alone ? 1 : 0.56)
                room: root.alone ? WallStyle.alone : Qt.size(0, 0)
                painted: root.counted || root.group.count > 1 ? 1 : root.group.health || 0
                otherwise: Design.Icons.unit(root.kind, root.group.nation || "")
            }
        }
    }
}
