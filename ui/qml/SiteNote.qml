import QtQuick 2.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design

// What stands beside the ground a building will take: its price, and why it cannot stand
// there. It travels with the pointer, as the ground does.
Item {
    id: note

    property var placement: null
    // What the site costs: { key, amount, lacking }.
    property var costs: []
    property point pointer: Qt.point(0, 0)
    property rect room: Qt.rect(0, 0, 0, 0)
    property real unit: 1

    readonly property bool placing: note.placement !== null && note.placement.is_placing_construction === true && note.placement.construction_preview_active === true
    readonly property int pieces: note.placing ? (note.placement.construction_preview_segment_count || 0) : 0
    readonly property bool refused: note.placing && !note.placement.construction_preview_valid
    // A run of wall is paid by the piece, so its price grows while it is drawn.
    readonly property var price: note.pieces > 0 ? [{
            "key": "wood",
            "amount": note.placement.construction_preview_total_cost,
            "lacking": false
        }] : note.costs
    readonly property string said: {
        if (!note.placing)
            return "";
        if (note.refused)
            return note.placement.construction_preview_reason || "";
        return note.placement.construction_preview_replacement || "";
    }

    objectName: "siteNote"
    visible: note.placing && (note.price.length > 0 || note.said !== "")
    x: Math.max(note.room.x, Math.min(note.pointer.x + 34 * note.unit, note.room.x + note.room.width - width))
    y: Math.max(note.room.y, Math.min(note.pointer.y + 30 * note.unit, note.room.y + note.room.height - height))
    width: Math.max(price_row.width, reason.width)
    height: price_row.height + reason.height
    Accessible.role: Accessible.StaticText
    Accessible.name: note.said

    component Figure: Lime {
        font.pixelSize: Design.Typography.painted(30, note.unit)
    }

    Row {
        id: price_row

        height: note.price.length > 0 ? implicitHeight : 0
        spacing: Math.round(16 * note.unit)

        Figure {
            visible: note.pieces > 1
            text: note.pieces + " ×"
        }

        Repeater {
            model: note.price.length

            delegate: Row {
                required property int index
                readonly property var cost: note.price[index] || ({})

                spacing: Math.round(5 * note.unit)

                Figure {
                    text: parent.cost.amount !== undefined ? parent.cost.amount : ""
                    refused: parent.cost.lacking === true
                }

                Image {
                    anchors.verticalCenter: parent.verticalCenter
                    height: Math.round(30 * note.unit)
                    width: implicitHeight > 0 ? Math.round(height * implicitWidth / implicitHeight) : 0
                    source: parent.cost.key ? "qrc:/assets/visuals/miniatures/costs/" + parent.cost.key + ".png" : ""
                    mipmap: true
                }
            }
        }
    }

    Lime {
        id: reason

        anchors.top: price_row.bottom
        height: note.said !== "" ? implicitHeight : 0
        width: Math.min(implicitWidth, Math.round(460 * note.unit))
        wrapMode: Text.WordWrap
        text: note.said
        refused: note.refused
        font.pixelSize: Design.Typography.painted(24, note.unit)
    }
}
