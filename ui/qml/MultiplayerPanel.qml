import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design

FocusScope {
    id: root

    required property var session
    required property var setup

    readonly property var info: session ? session.state : ({})
    readonly property string phase: info.phase || "idle"
    readonly property bool hosting: info.role === "host"
    readonly property var seats: info.seats || []
    readonly property var maps: setup && setup.maps ? setup.maps : []
    readonly property var nations: setup && setup.nations ? setup.nations : []
    readonly property var gold_choices: [-1, 500, 1000, 2000, 5000, 10000]
    readonly property var seat_kinds: ["human", "computer", "closed"]
    readonly property var local_seat: {
        for (var i = 0; i < seats.length; ++i) {
            if (seats[i].local)
                return seats[i];
        }
        return null;
    }

    signal cancelled

    function file_name(path) {
        return String(path || "").split("/").pop();
    }

    function map_index(path) {
        for (var i = 0; i < maps.length; ++i) {
            if (file_name(maps[i].path) === file_name(path))
                return i;
        }
        return -1;
    }

    function map_name(path) {
        var index = map_index(path);
        return index >= 0 ? maps[index].name : file_name(path);
    }

    function nation_index(id) {
        for (var i = 0; i < nations.length; ++i) {
            if (nations[i].id === id)
                return i;
        }
        return -1;
    }

    function kind_label(kind) {
        if (kind === "human")
            return qsTr("Player");
        if (kind === "computer")
            return qsTr("Computer");
        return qsTr("Closed");
    }

    function gold_label(gold) {
        return gold < 0 ? qsTr("Map default") : String(gold);
    }

    function seat_title(seat) {
        if (seat.kind === "computer")
            return qsTr("Computer");
        if (seat.kind === "closed")
            return qsTr("Closed");
        if (!seat.name)
            return qsTr("Waiting for a player…");
        if (seat.host)
            return qsTr("%1 (host)").arg(seat.name);
        return seat.ready ? qsTr("%1 · ready").arg(seat.name) : qsTr("%1 · not ready").arg(seat.name);
    }

    function leave() {
        if (session && phase !== "idle")
            session.leave();
        else
            cancelled();
    }

    objectName: "multiplayerPanel"
    onVisibleChanged: {
        if (visible && setup) {
            setup.start_loading_maps();
            name_field.forceActiveFocus();
        }
    }
    Keys.onEscapePressed: root.leave()

    component Caption: Label {
        color: Design.Theme.textSecondary
        font.family: Design.Typography.family
        font.pixelSize: Design.Typography.label
        textFormat: Text.PlainText
        wrapMode: Text.WordWrap
    }

    component Heading: Label {
        color: Design.Theme.textPrimary
        font.family: Design.Typography.displayFamily
        font.pixelSize: Design.Typography.bodyLarge
    }

    component Field: TextField {
        id: field

        color: Design.Theme.textPrimary
        font.family: Design.Typography.family
        font.pixelSize: Design.Typography.bodyLarge
        selectByMouse: true
        placeholderTextColor: Design.Theme.textDisabled
        implicitHeight: Design.Metrics.controlHeight

        background: Rectangle {
            color: Design.Theme.panelIron
            border.color: field.activeFocus ? Design.Theme.focus : Design.Theme.borderSubtle
            radius: Design.Metrics.radiusSmall
        }
    }

    Rectangle {
        anchors.fill: parent
        color: Design.Theme.backgroundDeep
    }

    Design.IronPanel {
        anchors.centerIn: parent
        width: Math.min(parent.width - Design.Metrics.space24 * 2, 960)
        height: parent.height - Design.Metrics.space24 * 2
        raised: true

        ColumnLayout {
            anchors.fill: parent
            spacing: Design.Metrics.space12

            Label {
                text: qsTr("Multiplayer")
                color: Design.Theme.textPrimary
                font.family: Design.Typography.displayFamily
                font.pixelSize: Design.Typography.title
            }

            Caption {
                Layout.fillWidth: true
                text: qsTr("Play over a local network or a direct internet address. Every player needs the same game version on the same operating system.")
            }

            ScrollView {
                id: scroller

                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                contentWidth: availableWidth

                ColumnLayout {
                    width: scroller.availableWidth
                    spacing: Design.Metrics.space12

                    ColumnLayout {
                        Layout.fillWidth: true
                        visible: root.phase === "idle"
                        spacing: Design.Metrics.space12

                        Caption {
                            text: qsTr("Your name")
                        }

                        Field {
                            id: name_field

                            objectName: "multiplayerName"
                            Layout.preferredWidth: 320
                            maximumLength: 32
                            text: qsTr("Commander")
                        }

                        Heading {
                            text: qsTr("Host a match")
                        }

                        Flow {
                            Layout.fillWidth: true
                            spacing: Design.Metrics.space8

                            Design.IronDropdown {
                                id: host_map

                                objectName: "multiplayerHostMap"
                                width: 320
                                accessibleName: qsTr("Battlefield")
                                model: root.maps
                                labelFor: function (data) {
                                    return data ? data.name : "";
                                }
                                displayText: currentIndex >= 0 && currentIndex < root.maps.length ? root.maps[currentIndex].name : qsTr("Loading maps…")
                            }

                            Field {
                                id: host_port

                                width: 100
                                text: root.session ? String(root.session.default_port) : ""
                                validator: IntValidator {
                                    bottom: 1
                                    top: 65535
                                }
                                Accessible.name: qsTr("Port")
                            }

                            Design.IronButton {
                                objectName: "multiplayerHostButton"
                                text: qsTr("Host")
                                tone: "primary"
                                enabled: host_map.currentIndex >= 0 && root.maps.length > 0
                                onClicked: root.session.host(root.maps[host_map.currentIndex].path, name_field.text, parseInt(host_port.text) || 0)
                            }
                        }

                        Heading {
                            text: qsTr("Join a match")
                        }

                        Flow {
                            Layout.fillWidth: true
                            spacing: Design.Metrics.space8

                            Field {
                                id: join_address

                                objectName: "multiplayerAddress"
                                width: 320
                                placeholderText: qsTr("Host's address")
                                Accessible.name: qsTr("Host's address")
                            }

                            Field {
                                id: join_port

                                width: 100
                                text: root.session ? String(root.session.default_port) : ""
                                validator: IntValidator {
                                    bottom: 1
                                    top: 65535
                                }
                                Accessible.name: qsTr("Port")
                            }

                            Design.IronButton {
                                objectName: "multiplayerJoinButton"
                                text: qsTr("Join")
                                tone: "primary"
                                enabled: join_address.text.trim().length > 0
                                onClicked: root.session.join(join_address.text, name_field.text, parseInt(join_port.text) || 0)
                            }
                        }
                    }

                    Caption {
                        Layout.fillWidth: true
                        visible: root.phase === "connecting" || root.phase === "starting"
                        text: root.phase === "connecting" ? qsTr("Connecting to the host…") : qsTr("The match is starting…")
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        visible: root.phase === "lobby"
                        spacing: Design.Metrics.space8

                        Caption {
                            Layout.fillWidth: true
                            visible: root.hosting
                            text: qsTr("Others join with your address and port %1. Your addresses: %2").arg(root.info.port || 0).arg((root.info.local_addresses || []).join(", "))
                        }

                        Flow {
                            Layout.fillWidth: true
                            spacing: Design.Metrics.space8

                            Heading {
                                visible: !root.hosting
                                text: qsTr("Battlefield: %1").arg(root.map_name(root.info.map))
                            }

                            Design.IronDropdown {
                                visible: root.hosting
                                width: 320
                                accessibleName: qsTr("Battlefield")
                                model: root.maps
                                currentIndex: root.map_index(root.info.map)
                                labelFor: function (data) {
                                    return data ? data.name : "";
                                }
                                displayText: root.map_name(root.info.map)
                                onActivated: function (index) {
                                    root.session.set_map(root.maps[index].path);
                                }
                            }

                            Caption {
                                height: Design.Metrics.controlHeight
                                verticalAlignment: Text.AlignVCenter
                                text: root.hosting ? qsTr("Starting gold") : qsTr("Starting gold: %1").arg(root.gold_label(root.info.starting_gold !== undefined ? root.info.starting_gold : -1))
                            }

                            Design.IronDropdown {
                                visible: root.hosting
                                width: 160
                                accessibleName: qsTr("Starting gold")
                                model: root.gold_choices
                                currentIndex: root.gold_choices.indexOf(root.info.starting_gold !== undefined ? root.info.starting_gold : -1)
                                labelFor: function (data) {
                                    return root.gold_label(data);
                                }
                                displayText: root.gold_label(root.info.starting_gold !== undefined ? root.info.starting_gold : -1)
                                onActivated: function (index) {
                                    root.session.set_starting_gold(root.gold_choices[index]);
                                }
                            }
                        }

                        Repeater {
                            model: root.seats.length

                            delegate: Rectangle {
                                id: seat_row

                                required property int index
                                readonly property var seat: root.seats[index] || ({})
                                readonly property bool may_pick_nation: root.hosting || seat.local === true

                                Layout.fillWidth: true
                                implicitHeight: seat_flow.implicitHeight + Design.Metrics.space8 * 2
                                color: seat.local ? Design.Theme.backgroundRaised : Design.Theme.panelIron
                                border.color: seat.local ? Design.Theme.accent : Design.Theme.borderSubtle
                                radius: Design.Metrics.radiusSmall

                                Flow {
                                    id: seat_flow

                                    anchors.fill: parent
                                    anchors.margins: Design.Metrics.space8
                                    spacing: Design.Metrics.space8

                                    Label {
                                        width: 220
                                        height: Design.Metrics.controlHeight
                                        verticalAlignment: Text.AlignVCenter
                                        text: root.seat_title(seat_row.seat)
                                        textFormat: Text.PlainText
                                        color: Design.Theme.textPrimary
                                        elide: Text.ElideRight
                                    }

                                    // Keeps the host's own row in line with the others.
                                    Item {
                                        visible: root.hosting && seat_row.seat.host === true
                                        width: 140
                                        height: Design.Metrics.controlHeight
                                    }

                                    Design.IronDropdown {
                                        visible: root.hosting && seat_row.seat.host !== true
                                        width: 140
                                        accessibleName: qsTr("Seat")
                                        model: root.seat_kinds
                                        currentIndex: root.seat_kinds.indexOf(seat_row.seat.kind)
                                        labelFor: function (data) {
                                            return root.kind_label(data);
                                        }
                                        displayText: root.kind_label(seat_row.seat.kind)
                                        onActivated: function (index) {
                                            root.session.set_seat_kind(seat_row.seat.owner, root.seat_kinds[index]);
                                        }
                                    }

                                    Design.IronDropdown {
                                        width: 200
                                        visible: seat_row.seat.kind !== "closed"
                                        enabled: seat_row.may_pick_nation
                                        accessibleName: qsTr("Nation")
                                        model: root.nations
                                        currentIndex: root.nation_index(seat_row.seat.nation)
                                        labelFor: function (data) {
                                            return data ? data.name : "";
                                        }
                                        displayText: currentIndex >= 0 ? root.nations[currentIndex].name : ""
                                        onActivated: function (index) {
                                            root.session.set_seat_nation(seat_row.seat.owner, root.nations[index].id);
                                        }
                                    }

                                    Design.IronDropdown {
                                        width: 120
                                        visible: seat_row.seat.kind !== "closed"
                                        enabled: root.hosting
                                        accessibleName: qsTr("Team")
                                        model: root.seats.length
                                        currentIndex: (seat_row.seat.team || 1) - 1
                                        labelFor: function (data) {
                                            return qsTr("Team %1").arg(Number(data) + 1);
                                        }
                                        displayText: qsTr("Team %1").arg(seat_row.seat.team || 1)
                                        onActivated: function (index) {
                                            root.session.set_seat_team(seat_row.seat.owner, index + 1);
                                        }
                                    }

                                    Design.IronDropdown {
                                        width: 140
                                        visible: seat_row.seat.kind === "computer"
                                        enabled: root.hosting
                                        accessibleName: DifficultyCatalog.label
                                        model: DifficultyCatalog.entries
                                        currentIndex: {
                                            var wanted = seat_row.seat.difficulty || DifficultyCatalog.defaultId;
                                            for (var i = 0; i < DifficultyCatalog.entries.length; ++i) {
                                                if (DifficultyCatalog.entries[i].id === wanted)
                                                    return i;
                                            }
                                            return -1;
                                        }
                                        labelFor: function (data) {
                                            return data ? data.name : "";
                                        }
                                        displayText: currentIndex >= 0 ? DifficultyCatalog.entries[currentIndex].name : ""
                                        onActivated: function (index) {
                                            root.session.set_seat_difficulty(seat_row.seat.owner, DifficultyCatalog.entries[index].id);
                                        }
                                    }
                                }
                            }
                        }

                        Caption {
                            Layout.fillWidth: true
                            text: root.hosting ? (root.info.blocker || "") : qsTr("The host starts the match once everyone is ready.")
                            visible: text.length > 0
                        }
                    }
                }
            }

            Label {
                objectName: "multiplayerError"
                Layout.fillWidth: true
                visible: text.length > 0
                text: root.info.error || ""
                textFormat: Text.PlainText
                color: Design.Theme.warning
                wrapMode: Text.WordWrap
            }

            Flow {
                Layout.fillWidth: true
                spacing: Design.Metrics.space8

                Design.IronButton {
                    objectName: "multiplayerStartButton"
                    visible: root.phase === "lobby" && root.hosting
                    text: qsTr("Start match")
                    tone: "primary"
                    enabled: root.info.can_start === true
                    onClicked: root.session.start()
                }

                Design.IronButton {
                    objectName: "multiplayerReadyButton"
                    visible: root.phase === "lobby" && !root.hosting
                    text: root.local_seat && root.local_seat.ready ? qsTr("Not ready") : qsTr("Ready")
                    tone: "primary"
                    onClicked: root.session.set_ready(!(root.local_seat && root.local_seat.ready))
                }

                Design.IronButton {
                    visible: root.info.can_rejoin === true
                    text: qsTr("Rejoin")
                    tone: "primary"
                    onClicked: root.session.rejoin()
                }

                Design.IronButton {
                    objectName: "multiplayerBackButton"
                    text: root.phase === "idle" ? qsTr("Back") : qsTr("Leave")
                    onClicked: root.leave()
                }
            }
        }
    }
}
