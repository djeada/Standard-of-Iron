import QtQuick 2.15
import QtQuick.Controls 2.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design

// The whole of an order, written on a piece of wall that stands on the painted line.
Item {
    id: root

    property var mission: null
    property var definition: null
    property real unit: 1
    property real room: 600
    readonly property int text_size: Math.max(Design.Typography.caption, Math.round(19 * unit))

    function sentences(entries) {
        var found = [];
        for (var i = 0; entries && i < entries.length; ++i)
            if (entries[i].description)
                found.push(entries[i].description);
        return found;
    }

    function titleize(value) {
        return Design.Icons.humanise(String(value || ""));
    }

    function troops(setup) {
        var counted = {};
        var units = setup && setup.starting_units ? setup.starting_units : [];
        for (var i = 0; i < units.length; ++i)
            counted[units[i].type] = (counted[units[i].type] || 0) + (units[i].count || 1);
        var found = [];
        for (var type in counted)
            found.push(titleize(type) + " " + counted[type]);
        return found.length > 0 ? [found.join(", ")] : [];
    }

    // Who leads, and what he brings to his side.
    function leaders(setup) {
        var found = [];
        if (!setup)
            return found;
        if (setup.commander && setup.commander.display_name)
            found.push(setup.commander.battlefield_role ? setup.commander.display_name + ", " + setup.commander.battlefield_role : setup.commander.display_name);
        if (setup.commander && setup.commander.bonus_summary)
            found.push(setup.commander.bonus_summary);
        var others = setup.historical_commanders || [];
        for (var i = 0; i < others.length; ++i)
            if (others[i] && others[i].display_name)
                found.push(others[i].display_name);
        return found;
    }

    function enemies() {
        var found = [];
        var setups = definition && definition.ai_setups ? definition.ai_setups : [];
        for (var i = 0; i < setups.length; ++i)
            leaders(setups[i]).forEach(function (leader) {
                    if (!found.some(known => known.indexOf(leader) === 0))
                        found.push(leader);
                });
        return found;
    }

    readonly property var parts: definition ? [{
            "title": "",
            "lines": mission && mission.intro_text ? [mission.intro_text] : []
        }, {
            "title": definition.victory_mode === "all" ? qsTr("To win, do all of this") : qsTr("To win, do one of these"),
            "lines": sentences(definition.victory_conditions)
        }, {
            "title": qsTr("If you can"),
            "lines": sentences(definition.optional_objectives)
        }, {
            "title": qsTr("How it can be lost"),
            "lines": sentences(definition.defeat_conditions)
        }, {
            "title": qsTr("Your army"),
            "lines": troops(definition.player_setup)
        }, {
            "title": qsTr("In command"),
            "lines": leaders(definition.player_setup)
        }, {
            "title": qsTr("Against you"),
            "lines": enemies()
        }, {
            "title": qsTr("What really happened"),
            "lines": definition.historical_context ? [definition.historical_context] : []
        }] : []

    width: 690 * unit
    height: Math.min(room, writing.implicitHeight + 44 * unit)

    BorderImage {
        anchors.fill: parent
        source: "qrc:/assets/ui/wall_piece.png"
        border.left: 12
        border.right: 12
        border.top: 12
        border.bottom: 2
    }

    MouseArea {
        anchors.fill: parent
        onWheel: function (wheel) {
            wheel.accepted = true;
        }
    }

    Flickable {
        id: page

        anchors.fill: parent
        anchors.leftMargin: 26 * root.unit
        anchors.rightMargin: 14 * root.unit
        anchors.topMargin: 20 * root.unit
        anchors.bottomMargin: 10 * root.unit
        contentHeight: writing.implicitHeight + 14 * root.unit
        clip: true
        boundsBehavior: Flickable.StopAtBounds

        ScrollBar.vertical: ScrollBar {
            policy: page.contentHeight > page.height + 1 ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
            contentItem: Rectangle {
                implicitWidth: Math.round(4 * root.unit)
                color: "#7a2468"
                opacity: 0.7
            }
        }

        Column {
            id: writing

            width: page.width - 22 * root.unit
            spacing: 15 * root.unit

            Repeater {
                model: root.parts

                delegate: Column {
                    id: part

                    required property var modelData

                    width: writing.width
                    visible: modelData.lines.length > 0
                    spacing: 5 * root.unit

                    Text {
                        visible: part.modelData.title.length > 0
                        text: part.modelData.title
                        color: "#6c1c5c"
                        font.family: Design.Typography.family
                        font.bold: true
                        font.pixelSize: Design.Typography.painted(23, root.unit)
                    }

                    Repeater {
                        model: part.modelData.lines

                        delegate: Text {
                            required property string modelData

                            width: part.width
                            text: modelData
                            wrapMode: Text.WordWrap
                            color: "#2e1c1b"
                            font.family: Design.Typography.family
                            font.pixelSize: root.text_size
                        }
                    }
                }
            }
        }
    }
}
