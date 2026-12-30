import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

// A stone that is laid in rows with others of its size: an order, or something a house or a
// crew can make. The thing stands in a niche of its face, every one in the same room, with
// the name under it.
WallStone {
    id: tile

    property string picture: ""
    property string picture_nation: nation
    property real painted: 1
    property url otherwise: ""
    // The key that does the same, in the corner of the niche.
    property string key_word: ""
    // How many more of them wait their turn.
    property int waiting: 0
    // The price, at the foot of the stone: [{ key, amount, lacking }]
    property var costs: []
    // How high the niche is.
    property real niche: 46

    readonly property real edge: 5

    Accessible.name: [called, small_words, key_word].filter(Boolean).join(", ")
    rise: 0
    letters: 20
    stands_at: edge + niche - 4
    words_at: edge + niche + 13

    Rectangle {
        id: hollow

        parent: tile
        z: -0.5
        visible: tile.niche > 0
        x: Math.round(tile.edge * tile.unit)
        y: x
        width: tile.width - 2 * x
        height: Math.round(tile.niche * tile.unit)
        gradient: Gradient {
            GradientStop {
                position: 0
                color: Qt.alpha(WallStyle.ink(tile.nation), 0.34)
            }
            GradientStop {
                position: 0.3
                color: Qt.alpha(WallStyle.ink(tile.nation), 0.2)
            }
            GradientStop {
                position: 1
                color: Qt.alpha(WallStyle.ink(tile.nation), 0.1)
            }
        }

        // The light falls on the sill.
        Rectangle {
            anchors.top: parent.bottom
            width: parent.width
            height: Math.max(1, Math.round(1.5 * tile.unit))
            color: Qt.alpha(Design.Theme.limewash, 0.55)
        }
    }

    Miniature {
        x: -width / 2
        y: below_feet - height
        unit: tile.unit
        room: Qt.size(tile.width / tile.unit, tile.niche - 6)
        picture: tile.picture
        nation: tile.picture_nation
        painted: tile.painted
        otherwise: tile.otherwise
    }

    // Written over the figure where there is no room beside it.
    component Mark: Text {
        parent: tile
        y: Math.round((tile.edge + 1) * tile.unit)
        textFormat: Text.PlainText
        color: WallStyle.ink(tile.nation)
        style: Text.Outline
        styleColor: Qt.alpha(Design.Theme.limewash, 0.75)
        font.family: Design.Typography.family
        font.pixelSize: Design.Typography.painted(18, tile.unit)
        font.bold: true
    }

    Mark {
        x: Math.round((tile.edge + 4) * tile.unit)
        text: tile.key_word
    }

    Mark {
        x: tile.width - width - Math.round((tile.edge + 4) * tile.unit)
        visible: tile.waiting > 0
        text: "+" + tile.waiting
        color: WallStyle.paint
    }

    Row {
        id: price

        parent: tile
        x: Math.round((tile.width - width) / 2)
        y: Math.round(tile.small_words_at * tile.unit - height / 2)
        spacing: 5 * tile.unit
        visible: tile.costs.length > 0
        scale: Math.min(1, (tile.width - 8 * tile.unit) / Math.max(1, implicitWidth))

        Repeater {
            model: tile.costs.length

            delegate: Row {
                id: entry

                required property int index
                readonly property var cost: tile.costs[index] || ({})

                spacing: 1 * tile.unit

                Image {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 20 * tile.unit
                    height: width
                    source: entry.cost.key ? "qrc:/assets/visuals/miniatures/costs/" + entry.cost.key + ".png" : ""
                    fillMode: Image.PreserveAspectFit
                    mipmap: true
                }

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: entry.cost.amount !== undefined ? entry.cost.amount : ""
                    color: entry.cost.lacking ? WallStyle.paint : tile.possible ? WallStyle.ink(tile.nation) : WallStyle.faded_ink(tile.nation)
                    font.family: Design.Typography.family
                    font.pixelSize: Design.Typography.painted(19.5, tile.unit)
                    font.bold: true
                    font.underline: !!entry.cost.lacking
                }
            }
        }
    }
}
