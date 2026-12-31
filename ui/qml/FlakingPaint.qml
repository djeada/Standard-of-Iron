import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

// A life as a band of red paint. It lies on the stone in a hundred flakes, and a blow
// knocks off as many as it has taken. What was under them stays to be seen.
Item {
    id: paint

    // { id, ratio }: whose life it is, and how much of it he has left.
    property var life: null
    property string quarry: "rome"
    property real unit: 1

    // As tools/miniatures/paint_tablet.py lays them out, in units.
    readonly property size canvas: Qt.size(676, 104)
    readonly property rect band: Qt.rect(88, 58, 500, 20)
    readonly property int count: 100
    readonly property real pitch: band.width / count
    readonly property size cell: Qt.size(27, 28)
    readonly property int cells_in_a_row: 20
    // How far a flake reaches out of its own hundredth, and how many so reach across it.
    readonly property real spill: (cell.width - pitch) / 2
    readonly property int overlap: Math.ceil(2 * spill / pitch)

    // How many hold, and how many held before the last blow.
    property int held: 0
    property int held_before: 0
    property bool struck: false
    property var _subject: null

    implicitWidth: canvas.width * unit
    implicitHeight: canvas.height * unit

    onLifeChanged: {
        if (!life)
            return;
        const next = life.ratio > 0 ? Math.max(1, Math.ceil(Math.min(1, life.ratio) * count)) : 0;
        struck = life.id === _subject && !Design.A11y.reducedMotion;
        _subject = life.id;
        held_before = held;
        held = next;
    }

    Item {
        width: paint.held === paint.count ? paint.width : Math.max(0, paint.band.x + paint.held * paint.pitch - paint.spill) * paint.unit
        height: paint.height
        visible: paint.held > 0
        clip: true

        Image {
            width: paint.width
            height: paint.height
            source: WallStyle.tablet("paint", paint.quarry)
            mipmap: true
        }
    }

    // Only those along the break are drawn one by one, and those that are falling.
    Repeater {
        model: paint.count

        delegate: Item {
            id: flake

            required property int index
            readonly property bool holds: index < paint.held
            readonly property bool at_the_break: holds && paint.held < paint.count && index >= paint.held - paint.overlap - 1
            // Chance, but the same for the same flake.
            readonly property real chance: Math.abs(Math.sin(index * 12.9898) * 43758.5453) % 1
            readonly property int falls_for: 380 + 160 * chance
            // The paint crumbles from the break inwards.
            property int waits: 0
            property real clock: 0
            readonly property real fallen: Math.max(0, clock * (waits + falls_for) - waits) / falls_for

            onHoldsChanged: {
                fall.stop();
                clock = 0;
                if (holds || !paint.struck)
                    return;
                waits = 90 + Math.min(340, 24 * (paint.held_before - 1 - index));
                fall.start();
            }

            x: (paint.band.x + index * paint.pitch - paint.spill + 18 * (chance - 0.5) * fallen) * paint.unit
            y: (paint.band.y + (paint.band.height - paint.cell.height) / 2 + 54 * fallen * fallen) * paint.unit
            width: paint.cell.width * paint.unit
            height: paint.cell.height * paint.unit
            rotation: 150 * (chance - 0.5) * fallen
            opacity: fallen > 0 ? 1 - Math.max(0, fallen - 0.45) / 0.55 : holds ? 1 : 0.7
            visible: at_the_break || fall.running
            clip: true

            Image {
                x: -(flake.index % paint.cells_in_a_row) * flake.width
                y: -Math.floor(flake.index / paint.cells_in_a_row) * flake.height
                width: paint.cells_in_a_row * flake.width
                height: Math.ceil(paint.count / paint.cells_in_a_row) * flake.height
                source: WallStyle.tablet("flakes", paint.quarry)
                mipmap: true
            }

            NumberAnimation {
                id: fall

                target: flake
                property: "clock"
                from: 0
                to: 1
                duration: flake.waits + flake.falls_for
            }
        }
    }
}
