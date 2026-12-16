import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import StandardOfIron 1.0
import StandardOfIron.Core 1.0
import StandardOfIron.Design 1.0 as Design

// One side of a shared battle, with the choices the skirmish screen offers it.
Rectangle {
    id: root

    required property var session
    required property var seat
    property bool hosting: false
    property bool focused: false
    property var nations: []
    property var commanders: []
    // Colour indices other sides in play already wear.
    property var taken_colors: []
    property string base_name: ""
    property int team_count: 2

    readonly property var seat_kinds: ["human", "computer", "closed"]
    readonly property bool is_closed: seat.kind === "closed"
    readonly property bool is_computer: seat.kind === "computer"
    readonly property bool is_open_human: seat.kind === "human" && !seat.name
    readonly property bool may_edit: !is_closed && (hosting || seat.local === true)
    readonly property var faction_info: Design.FactionTheme.describe(seat.nation || "")
    readonly property color faction_accent: is_closed ? Design.Theme.borderSubtle : faction_info.accent
    readonly property var free_colors: {
        var result = [];
        var total = Theme.playerColors.length;
        for (var i = 0; i < total; ++i) {
            if (taken_colors.indexOf(i) === -1 || i === seat.color)
                result.push(i);
        }
        return result;
    }

    signal focus_requested

    function kind_label(kind) {
        if (kind === "human")
            return qsTr("Player");
        if (kind === "computer")
            return qsTr("Computer");
        return qsTr("Closed");
    }

    function title() {
        if (seat.kind === "computer")
            return qsTr("Computer Commander");
        if (seat.kind === "closed")
            return qsTr("Closed Seat");
        if (!seat.name)
            return qsTr("Open Seat — waiting for player…");
        return seat.name;
    }

    function index_by(list, key, wanted) {
        for (var i = 0; i < list.length; ++i) {
            if (list[i][key] === wanted)
                return i;
        }
        return -1;
    }

    function color_name(index) {
        var colors = Theme.playerColors;
        return index >= 0 && index < colors.length ? colors[index].name : "";
    }

    objectName: "lobbySeatCard"
    implicitHeight: content.implicitHeight + Design.Metrics.space12 * 2
    radius: Design.Metrics.radiusSmall
    color: seat.local ? Design.Theme.panelLeather : (is_closed ? Design.Theme.backgroundDeep : Design.Theme.backgroundRaised)
    border.width: focused ? 2 : 1
    border.color: focused ? Design.Theme.focus : (seat.local ? Design.Theme.accent : Design.Theme.borderSubtle)
    opacity: is_closed ? 0.52 : 1.0

    MouseArea {
        anchors.fill: parent
        enabled: root.may_edit
        onClicked: root.focus_requested()
    }

    // The colour the side wears on the battlefield.
    Rectangle {
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: root.seat.local ? 5 : 4
        radius: 1
        color: root.is_closed ? Design.Theme.borderSubtle : (root.seat.color_hex || root.faction_accent)
    }

    ColumnLayout {
        id: content

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.leftMargin: Design.Metrics.space16
        anchors.rightMargin: Design.Metrics.space12
        anchors.topMargin: Design.Metrics.space12
        spacing: Design.Metrics.space8

        RowLayout {
            Layout.fillWidth: true
            spacing: Design.Metrics.space8

            Rectangle {
                implicitWidth: 34
                implicitHeight: 34
                radius: 17
                color: Design.Theme.backgroundDeep
                border.color: root.faction_accent
                visible: !root.is_closed

                Image {
                    id: emblem

                    anchors.centerIn: parent
                    width: 24
                    height: 24
                    source: root.faction_info.emblem || ""
                    fillMode: Image.PreserveAspectFit
                    smooth: true
                    mipmap: false
                    visible: source.toString() !== "" && status === Image.Ready
                }

                Label {
                    anchors.centerIn: parent
                    visible: !emblem.visible
                    text: root.faction_info.glyph || "◈"
                    color: root.faction_accent
                    font.pixelSize: Design.Typography.caption
                    font.bold: true
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0

                Label {
                    Layout.fillWidth: true
                    text: root.title()
                    textFormat: Text.PlainText
                    color: root.is_open_human || root.is_closed ? Design.Theme.textSecondary : Design.Theme.textPrimary
                    font.family: root.is_open_human || root.is_closed ? Design.Typography.family : Design.Typography.displayFamily
                    font.pixelSize: Design.Typography.body
                    font.bold: !root.is_open_human && !root.is_closed
                    font.italic: root.is_open_human
                    elide: Text.ElideRight
                }

                Label {
                    Layout.fillWidth: true
                    visible: !root.is_closed && root.base_name.length > 0
                    text: qsTr("Starts at %1").arg(root.base_name)
                    textFormat: Text.PlainText
                    color: Design.Theme.textSecondary
                    font.family: Design.Typography.family
                    font.pixelSize: Design.Typography.caption
                    elide: Text.ElideRight
                }
            }

            Design.IronBadge {
                visible: root.seat.local === true
                text: qsTr("YOU")
                tone: Design.Theme.accent
            }

            Design.IronBadge {
                visible: root.seat.host === true
                text: qsTr("HOST")
                tone: Design.Theme.accent
            }

            Design.IronBadge {
                visible: root.is_computer
                text: qsTr("AI")
                tone: Design.Theme.borderStrong
            }

            Design.IronBadge {
                visible: root.seat.kind === "human" && !!root.seat.name
                text: root.seat.ready ? qsTr("READY") : qsTr("NOT READY")
                tone: root.seat.ready ? Design.Theme.success : Design.Theme.warning
            }
        }

        Flow {
            Layout.fillWidth: true
            spacing: Design.Metrics.space8

            Design.IronDropdown {
                visible: root.hosting && root.seat.host !== true
                width: 132
                accessibleName: qsTr("Seat")
                model: root.seat_kinds
                currentIndex: root.seat_kinds.indexOf(root.seat.kind)
                labelFor: function (data) {
                    return root.kind_label(data);
                }
                displayText: root.kind_label(root.seat.kind)
                onActivated: function (index) {
                    root.session.set_seat_kind(root.seat.owner, root.seat_kinds[index]);
                }
            }

            Design.IronDropdown {
                objectName: "lobbyNation"
                width: 196
                visible: !root.is_closed
                enabled: root.may_edit && root.seat.nation_locked !== true
                accessibleName: qsTr("Nation")
                model: root.nations
                currentIndex: root.index_by(root.nations, "id", root.seat.nation)
                labelFor: function (data) {
                    return data ? data.name : "";
                }
                displayText: currentIndex >= 0 ? root.nations[currentIndex].name : ""
                onActivated: function (index) {
                    root.session.set_seat_nation(root.seat.owner, root.nations[index].id);
                }
            }

            Design.IronDropdown {
                objectName: "lobbyCommander"
                width: 240
                visible: !root.is_closed && root.commanders.length > 0
                enabled: root.may_edit
                accessibleName: qsTr("Commander")
                model: root.commanders
                // The first of a nation's commanders is its usual one.
                currentIndex: root.seat.commander ? root.index_by(root.commanders, "troop", root.seat.commander) : 0
                labelFor: function (data) {
                    return data ? data.display_name : "";
                }
                displayText: currentIndex >= 0 && currentIndex < root.commanders.length ? root.commanders[currentIndex].display_name : ""
                onActivated: function (index) {
                    root.session.set_seat_commander(root.seat.owner, root.commanders[index].troop);
                }
            }

            Design.IronDropdown {
                objectName: "lobbyColor"
                width: 128
                visible: !root.is_closed
                enabled: root.may_edit
                accessibleName: qsTr("Colour")
                model: root.free_colors
                currentIndex: root.free_colors.indexOf(root.seat.color)
                labelFor: function (data) {
                    return root.color_name(data);
                }
                displayText: root.color_name(root.seat.color)
                onActivated: function (index) {
                    root.session.set_seat_color(root.seat.owner, root.free_colors[index]);
                }
            }

            Design.IronDropdown {
                width: 118
                visible: !root.is_closed
                enabled: root.hosting
                accessibleName: qsTr("Team")
                model: root.team_count
                currentIndex: (root.seat.team || 1) - 1
                labelFor: function (data) {
                    return qsTr("Team %1").arg(Number(data) + 1);
                }
                displayText: qsTr("Team %1").arg(root.seat.team || 1)
                onActivated: function (index) {
                    root.session.set_seat_team(root.seat.owner, index + 1);
                }
            }

            Design.IronDropdown {
                width: 138
                visible: root.is_computer
                enabled: root.hosting
                accessibleName: DifficultyCatalog.label
                model: DifficultyCatalog.entries
                currentIndex: root.index_by(DifficultyCatalog.entries, "id", root.seat.difficulty || DifficultyCatalog.defaultId)
                labelFor: function (data) {
                    return data ? data.name : "";
                }
                displayText: currentIndex >= 0 ? DifficultyCatalog.entries[currentIndex].name : ""
                onActivated: function (index) {
                    root.session.set_seat_difficulty(root.seat.owner, DifficultyCatalog.entries[index].id);
                }
            }
        }
    }
}
