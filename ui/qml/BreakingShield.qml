import QtQuick 2.15

// A guard on a stone: a shield from which a piece breaks with every quarter of the strain
// it can take. It stands with its foot at the origin.
Miniature {
    id: shield

    // From 0, a sound shield, to 1, when it gives way.
    property real strain: 0
    property bool broken: false

    x: -width / 2
    y: below_feet - height
    picture: "gear/shield_" + (broken ? 4 : Math.min(3, Math.floor(Math.max(0, strain) * 4)))
}
