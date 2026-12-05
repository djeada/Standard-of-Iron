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
    readonly property bool compact: width < Design.A11y.scaled(980)
    readonly property bool narrow: width < Design.A11y.scaled(720)
    readonly property int frame_margin: Math.max(Design.Metrics.space12, Math.min(Design.Metrics.space32, Math.round(Math.min(width, height) * 0.032)))
    property string copied_address: ""

    readonly property var local_seat: {
        for (var i = 0; i < seats.length; ++i) {
            if (seats[i].local)
                return seats[i];
        }
        return null;
    }

    readonly property var selected_host_map: (host_map.currentIndex >= 0 && host_map.currentIndex < maps.length) ? maps[host_map.currentIndex] : null
    readonly property var lobby_map_entry: {
        var idx = map_index(info.map);
        return idx >= 0 && idx < maps.length ? maps[idx] : null;
    }

    readonly property int filled_seat_count: {
        var count = 0;
        for (var i = 0; i < seats.length; ++i) {
            var s = seats[i];
            if (s.kind === "computer" || (s.kind === "human" && s.name))
                count++;
        }
        return count;
    }

    readonly property int open_seat_count: {
        var count = 0;
        for (var i = 0; i < seats.length; ++i) {
            if (seats[i].kind !== "closed")
                count++;
        }
        return count;
    }

    readonly property int ready_human_count: {
        var count = 0;
        for (var i = 0; i < seats.length; ++i) {
            var s = seats[i];
            if (s.kind === "human" && s.name && (s.host || s.ready))
                count++;
        }
        return count;
    }

    readonly property int total_human_count: {
        var count = 0;
        for (var i = 0; i < seats.length; ++i) {
            var s = seats[i];
            if (s.kind === "human" && s.name)
                count++;
        }
        return count;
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
        return gold < 0 ? qsTr("Map default") : qsTr("%1 gold").arg(Design.Numerals.grouped(gold));
    }

    function seat_title(seat) {
        if (seat.kind === "computer")
            return qsTr("Computer Commander");
        if (seat.kind === "closed")
            return qsTr("Closed Seat");
        if (!seat.name)
            return qsTr("Open Seat — waiting for player…");
        return seat.name;
    }

    function parse_and_join() {
        var raw = join_address.text.trim();
        if (raw.length === 0 || !session)
            return;
        var address = raw;
        var port = parseInt(join_port.text) || (session ? session.default_port : 0);
        // Support pasting "host:port" directly into the address field.
        var lastColon = raw.lastIndexOf(":");
        if (lastColon > 0 && raw.indexOf(":") === lastColon) {
            var maybePort = parseInt(raw.slice(lastColon + 1));
            if (maybePort >= 1 && maybePort <= 65535) {
                address = raw.slice(0, lastColon).trim();
                port = maybePort;
                join_address.text = address;
                join_port.text = String(port);
            }
        }
        session.join(address, name_field.text.trim() || qsTr("Commander"), port);
    }

    function copy_invite(text) {
        if (!session || !text)
            return;
        if (session.copy_to_clipboard)
            session.copy_to_clipboard(text);
        copied_address = text;
        copy_reset_timer.restart();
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
            if (phase === "idle")
                name_field.forceActiveFocus();
        }
    }
    Keys.onEscapePressed: root.leave()

    Timer {
        id: copy_reset_timer
        interval: 2200
        repeat: false
        onTriggered: root.copied_address = ""
    }

    MapThumbnails {
        id: map_thumbnails
    }

    component Eyebrow: Label {
        color: Design.Theme.accent
        font.family: Design.Typography.family
        font.pixelSize: Design.Typography.eyebrow
        font.bold: true
        font.letterSpacing: Design.Typography.trackingEyebrow
        textFormat: Text.PlainText
    }

    component FieldLabel: Label {
        color: Design.Theme.textSecondary
        font.family: Design.Typography.family
        font.pixelSize: Design.Typography.caption
        font.bold: true
        font.letterSpacing: 0.6
        textFormat: Text.PlainText
    }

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
        font.pixelSize: Design.Typography.subheading
        font.bold: true
    }

    component Field: TextField {
        id: field

        color: Design.Theme.textPrimary
        font.family: Design.Typography.family
        font.pixelSize: Design.Typography.body
        selectByMouse: true
        placeholderTextColor: Design.Theme.textDisabled
        leftPadding: Design.Metrics.space12
        rightPadding: Design.Metrics.space12
        implicitHeight: Math.max(Design.Metrics.controlHeight + 2, Design.Metrics.minTouchTarget)

        background: Rectangle {
            color: Design.Theme.backgroundDeep
            border.width: field.activeFocus ? Design.Metrics.borderFocus : Design.Metrics.borderThin
            border.color: field.activeFocus ? Design.Theme.focus : (field.hovered ? Design.Theme.borderStrong : Design.Theme.borderSubtle)
            radius: Design.Metrics.radiusSmall

            Behavior on border.color  {
                ColorAnimation {
                    duration: Design.Motion.fast
                }
            }
        }
    }

    Design.IronScreenBackdrop {
        art: StyleGuide.backdrops[1]
        z: -2
    }

    Design.IronScreenFrame {
        id: frame

        anchors.centerIn: parent
        width: Math.min(parent.width - root.frame_margin * 2, Design.A11y.scaled(1240))
        height: Math.min(parent.height - root.frame_margin * 2, Design.A11y.scaled(860))
        accessibleName: qsTr("Multiplayer")

        ColumnLayout {
            anchors.fill: parent
            spacing: Design.Metrics.space16

            // ── TOP HEADER BAR ─────────────────────────────────────────
            RowLayout {
                Layout.fillWidth: true
                spacing: Design.Metrics.space16

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Design.Metrics.space4

                    RowLayout {
                        spacing: Design.Metrics.space8

                        Rectangle {
                            implicitWidth: 8
                            implicitHeight: 8
                            radius: 4
                            color: root.phase === "lobby" ? Design.Theme.success : (root.phase === "connecting" || root.phase === "starting" ? Design.Theme.warning : Design.Theme.accent)
                            Layout.alignment: Qt.AlignVCenter
                        }

                        Eyebrow {
                            text: {
                                if (root.phase === "lobby")
                                    return root.hosting ? qsTr("WAR COUNCIL · HOSTING LOBBY") : qsTr("WAR COUNCIL · JOINED LOBBY");
                                if (root.phase === "connecting")
                                    return qsTr("WAR COUNCIL · CONNECTING");
                                if (root.phase === "starting")
                                    return qsTr("WAR COUNCIL · DEPLOYING");
                                return qsTr("WAR COUNCIL · DIRECT MULTIPLAYER");
                            }
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        text: root.phase === "lobby" ? root.map_name(root.info.map) : qsTr("Multiplayer")
                        color: Design.Theme.textPrimary
                        font.family: Design.Typography.titleFamily
                        font.pixelSize: root.narrow ? Design.Typography.heading : Design.Typography.title
                        font.bold: true
                        font.capitalization: Font.AllUppercase
                        font.letterSpacing: Design.Typography.trackingTitle
                        font.hintingPreference: Design.Typography.titleHinting
                        font.kerning: true
                        elide: Text.ElideRight
                    }

                    Caption {
                        Layout.fillWidth: true
                        visible: root.phase === "idle"
                        text: qsTr("Host a war room or join a commander over LAN or direct IP. All players must run the same version and OS.")
                        font.pixelSize: Design.Typography.label
                    }
                }

                // Commander callsign badge in lobby
                Rectangle {
                    visible: root.phase === "lobby" && root.local_seat && root.local_seat.name
                    Layout.alignment: Qt.AlignTop
                    implicitWidth: callsign_row.implicitWidth + Design.Metrics.space16 * 2
                    implicitHeight: Design.Metrics.controlHeight
                    radius: Design.Metrics.radiusSmall
                    color: Design.Theme.backgroundDeep
                    border.color: Design.Theme.borderSubtle

                    RowLayout {
                        id: callsign_row
                        anchors.centerIn: parent
                        spacing: Design.Metrics.space8

                        Label {
                            text: qsTr("COMMANDER")
                            color: Design.Theme.textDisabled
                            font.pixelSize: Design.Typography.scaled(10)
                            font.bold: true
                            font.letterSpacing: 1.2
                        }

                        Label {
                            text: root.local_seat ? (root.local_seat.name || "") : ""
                            color: Design.Theme.textPrimary
                            font.family: Design.Typography.displayFamily
                            font.pixelSize: Design.Typography.label
                            font.bold: true
                        }
                    }
                }

                Design.IronButton {
                    objectName: "multiplayerBackButton"
                    Layout.alignment: Qt.AlignTop
                    text: root.phase === "idle" ? qsTr("← Back") : qsTr("Leave Lobby")
                    tone: "secondary"
                    onClicked: root.leave()
                }
            }

            Design.IronRule {
                Layout.fillWidth: true
            }

            // ── ERROR ALERT BANNER ─────────────────────────────────────
            Rectangle {
                Layout.fillWidth: true
                visible: (root.info.error || "").length > 0
                implicitHeight: error_row.implicitHeight + Design.Metrics.space12 * 2
                radius: Design.Metrics.radiusSmall
                color: Qt.rgba(Design.Theme.danger.r, Design.Theme.danger.g, Design.Theme.danger.b, 0.14)
                border.color: Design.Theme.danger
                border.width: 1

                RowLayout {
                    id: error_row
                    anchors.fill: parent
                    anchors.margins: Design.Metrics.space12
                    spacing: Design.Metrics.space12

                    Label {
                        text: "!"
                        color: Design.Theme.danger
                        font.pixelSize: Design.Typography.bodyLarge
                        font.bold: true
                    }

                    Label {
                        objectName: "multiplayerError"
                        Layout.fillWidth: true
                        text: root.info.error || ""
                        textFormat: Text.PlainText
                        color: Design.Theme.textPrimary
                        font.pixelSize: Design.Typography.label
                        wrapMode: Text.WordWrap
                    }
                }
            }

            // ── PHASE 1: IDLE (COMMANDER IDENTITY + HOST / JOIN CARDS) ─
            ScrollView {
                id: idle_scroll

                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: root.phase === "idle"
                clip: true
                contentWidth: availableWidth
                ScrollBar.vertical: Design.IronScrollBar {
                }

                ColumnLayout {
                    width: idle_scroll.availableWidth
                    spacing: Design.Metrics.space16

                    // Identity Bar
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: identity_layout.implicitHeight + Design.Metrics.space16 * 2
                        radius: Design.Metrics.radiusMedium
                        color: Design.Theme.panelIron
                        border.color: Design.Theme.borderSubtle

                        GridLayout {
                            id: identity_layout
                            anchors.fill: parent
                            anchors.margins: Design.Metrics.space16
                            columns: root.narrow ? 1 : 3
                            columnSpacing: Design.Metrics.space16
                            rowSpacing: Design.Metrics.space8

                            ColumnLayout {
                                spacing: 2
                                Eyebrow {
                                    text: qsTr("STEP 1 · IDENTITY")
                                }
                                Label {
                                    text: qsTr("Your Commander Name")
                                    color: Design.Theme.textPrimary
                                    font.family: Design.Typography.displayFamily
                                    font.pixelSize: Design.Typography.bodyLarge
                                    font.bold: true
                                }
                            }

                            Field {
                                id: name_field

                                objectName: "multiplayerName"
                                Layout.fillWidth: true
                                Layout.maximumWidth: root.narrow ? 9999 : 340
                                maximumLength: 32
                                text: qsTr("Commander")
                                placeholderText: qsTr("Enter your callsign…")
                                Accessible.name: qsTr("Your name")
                            }

                            Caption {
                                Layout.fillWidth: true
                                font.pixelSize: Design.Typography.caption
                                text: qsTr("Shown to allies and rivals in the lobby and during battle.")
                            }
                        }
                    }

                    // Two-Path Choice: Host vs Join
                    GridLayout {
                        Layout.fillWidth: true
                        columns: root.compact ? 1 : 2
                        columnSpacing: Design.Metrics.space16
                        rowSpacing: Design.Metrics.space16

                        // ── CARD I: HOST A BATTLE ──────────────────────
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            Layout.alignment: Qt.AlignTop
                            implicitHeight: host_card_col.implicitHeight + Design.Metrics.space24 * 2
                            radius: Design.Metrics.radiusMedium
                            color: Design.Theme.panelIron
                            border.color: Design.Theme.borderStrong

                            // Burnished gold top accent bar
                            Rectangle {
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                height: 3
                                radius: 2
                                color: Design.Theme.accent
                            }

                            ColumnLayout {
                                id: host_card_col
                                anchors.fill: parent
                                anchors.margins: Design.Metrics.space24
                                spacing: Design.Metrics.space12

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: Design.Metrics.space12

                                    Rectangle {
                                        implicitWidth: 34
                                        implicitHeight: 34
                                        radius: 17
                                        color: Qt.rgba(Design.Theme.accent.r, Design.Theme.accent.g, Design.Theme.accent.b, 0.16)
                                        border.color: Design.Theme.accent

                                        Label {
                                            anchors.centerIn: parent
                                            text: "I"
                                            color: Design.Theme.focus
                                            font.family: Design.Typography.displayFamily
                                            font.pixelSize: Design.Typography.body
                                            font.bold: true
                                        }
                                    }

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 2

                                        Heading {
                                            text: qsTr("Host a Battle")
                                        }
                                        Caption {
                                            Layout.fillWidth: true
                                            font.pixelSize: Design.Typography.caption
                                            text: qsTr("Choose a battlefield, open a war room, and invite others.")
                                        }
                                    }
                                }

                                // Live Map Preview
                                Rectangle {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: Design.A11y.scaled(148)
                                    radius: Design.Metrics.radiusSmall
                                    color: Design.Theme.backgroundDeep
                                    border.color: Design.Theme.borderSubtle
                                    clip: true

                                    Image {
                                        id: host_map_preview
                                        anchors.fill: parent
                                        source: root.selected_host_map ? map_thumbnails.source_for(root.selected_host_map.thumbnail || "", root.selected_host_map.path || "") : ""
                                        fillMode: Image.PreserveAspectCrop
                                        asynchronous: true
                                        smooth: true
                                        visible: status === Image.Ready
                                    }

                                    Rectangle {
                                        anchors.fill: parent
                                        gradient: Gradient {
                                            GradientStop {
                                                position: 0.0
                                                color: "#10000000"
                                            }
                                            GradientStop {
                                                position: 0.65
                                                color: "#35000000"
                                            }
                                            GradientStop {
                                                position: 1.0
                                                color: "#D90D0A08"
                                            }
                                        }
                                    }

                                    Label {
                                        anchors.centerIn: parent
                                        visible: !host_map_preview.visible
                                        text: root.maps.length > 0 ? qsTr("Preparing battlefield map…") : qsTr("Loading battlefields…")
                                        color: Design.Theme.textDisabled
                                        font.pixelSize: Design.Typography.caption
                                    }

                                    RowLayout {
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.bottom: parent.bottom
                                        anchors.margins: Design.Metrics.space12
                                        visible: root.selected_host_map !== null

                                        Label {
                                            Layout.fillWidth: true
                                            text: root.selected_host_map ? root.selected_host_map.name : ""
                                            color: Design.Theme.textPrimary
                                            font.family: Design.Typography.displayFamily
                                            font.pixelSize: Design.Typography.body
                                            font.bold: true
                                            elide: Text.ElideRight
                                        }

                                        Design.IronBadge {
                                            text: qsTr("HOST")
                                            tone: Design.Theme.accent
                                        }
                                    }
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: Design.Metrics.space4

                                    FieldLabel {
                                        text: qsTr("BATTLEFIELD")
                                    }

                                    Design.IronDropdown {
                                        id: host_map

                                        objectName: "multiplayerHostMap"
                                        Layout.fillWidth: true
                                        accessibleName: qsTr("Battlefield")
                                        model: root.maps
                                        labelFor: function (data) {
                                            return data ? data.name : "";
                                        }
                                        displayText: currentIndex >= 0 && currentIndex < root.maps.length ? root.maps[currentIndex].name : qsTr("Loading maps…")
                                    }
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: Design.Metrics.space12

                                    ColumnLayout {
                                        Layout.preferredWidth: 130
                                        spacing: Design.Metrics.space4

                                        FieldLabel {
                                            text: qsTr("TCP PORT")
                                        }

                                        Field {
                                            id: host_port

                                            Layout.fillWidth: true
                                            text: root.session ? String(root.session.default_port) : ""
                                            validator: IntValidator {
                                                bottom: 1
                                                top: 65535
                                            }
                                            Accessible.name: qsTr("Port")
                                        }
                                    }

                                    Caption {
                                        Layout.fillWidth: true
                                        Layout.alignment: Qt.AlignBottom
                                        Layout.bottomMargin: Design.Metrics.space4
                                        font.pixelSize: Design.Typography.caption
                                        text: qsTr("Keep the default port unless your network requires another.")
                                    }
                                }

                                Item {
                                    Layout.fillHeight: true
                                    Layout.minimumHeight: Design.Metrics.space4
                                }

                                Design.IronButton {
                                    objectName: "multiplayerHostButton"
                                    Layout.fillWidth: true
                                    implicitHeight: Design.Metrics.controlHeight + 6
                                    text: qsTr("Open War Room")
                                    tone: "primary"
                                    enabled: host_map.currentIndex >= 0 && root.maps.length > 0
                                    onClicked: root.session.host(root.maps[host_map.currentIndex].path, name_field.text.trim() || qsTr("Commander"), parseInt(host_port.text) || 0)
                                }
                            }
                        }

                        // ── CARD II: JOIN A BATTLE ─────────────────────
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            Layout.alignment: Qt.AlignTop
                            implicitHeight: join_card_col.implicitHeight + Design.Metrics.space24 * 2
                            radius: Design.Metrics.radiusMedium
                            color: Design.Theme.panelIron
                            border.color: Design.Theme.borderSubtle

                            // Subtle steel-bronze top accent bar
                            Rectangle {
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                height: 3
                                radius: 2
                                color: Design.Theme.borderStrong
                            }

                            ColumnLayout {
                                id: join_card_col
                                anchors.fill: parent
                                anchors.margins: Design.Metrics.space24
                                spacing: Design.Metrics.space12

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: Design.Metrics.space12

                                    Rectangle {
                                        implicitWidth: 34
                                        implicitHeight: 34
                                        radius: 17
                                        color: Qt.rgba(Design.Theme.borderStrong.r, Design.Theme.borderStrong.g, Design.Theme.borderStrong.b, 0.2)
                                        border.color: Design.Theme.borderStrong

                                        Label {
                                            anchors.centerIn: parent
                                            text: "II"
                                            color: Design.Theme.textPrimary
                                            font.family: Design.Typography.displayFamily
                                            font.pixelSize: Design.Typography.body
                                            font.bold: true
                                        }
                                    }

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 2

                                        Heading {
                                            text: qsTr("Join a Battle")
                                        }
                                        Caption {
                                            Layout.fillWidth: true
                                            font.pixelSize: Design.Typography.caption
                                            text: qsTr("Enter the host's IP address or hostname to take a seat.")
                                        }
                                    }
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: Design.Metrics.space4

                                    FieldLabel {
                                        text: qsTr("HOST ADDRESS")
                                    }

                                    Field {
                                        id: join_address

                                        objectName: "multiplayerAddress"
                                        Layout.fillWidth: true
                                        placeholderText: qsTr("e.g. 192.168.1.42 or host:port")
                                        Accessible.name: qsTr("Host's address")
                                        onAccepted: root.parse_and_join()
                                    }
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: Design.Metrics.space12

                                    ColumnLayout {
                                        Layout.preferredWidth: 130
                                        spacing: Design.Metrics.space4

                                        FieldLabel {
                                            text: qsTr("TCP PORT")
                                        }

                                        Field {
                                            id: join_port

                                            Layout.fillWidth: true
                                            text: root.session ? String(root.session.default_port) : ""
                                            validator: IntValidator {
                                                bottom: 1
                                                top: 65535
                                            }
                                            Accessible.name: qsTr("Port")
                                            onAccepted: root.parse_and_join()
                                        }
                                    }

                                    Caption {
                                        Layout.fillWidth: true
                                        Layout.alignment: Qt.AlignBottom
                                        Layout.bottomMargin: Design.Metrics.space4
                                        font.pixelSize: Design.Typography.caption
                                        text: qsTr("Paste address:port above and the port fills automatically.")
                                    }
                                }

                                // Concise connection tips box
                                Rectangle {
                                    Layout.fillWidth: true
                                    implicitHeight: tips_col.implicitHeight + Design.Metrics.space12 * 2
                                    radius: Design.Metrics.radiusSmall
                                    color: Design.Theme.backgroundDeep
                                    border.color: Design.Theme.borderSubtle

                                    ColumnLayout {
                                        id: tips_col
                                        anchors.fill: parent
                                        anchors.margins: Design.Metrics.space12
                                        spacing: Design.Metrics.space4

                                        Eyebrow {
                                            text: qsTr("CONNECTION GUIDE")
                                        }

                                        Caption {
                                            Layout.fillWidth: true
                                            font.pixelSize: Design.Typography.caption
                                            text: qsTr("• Same Wi-Fi / LAN: ask the host for their local IP shown inside the lobby.")
                                        }

                                        Caption {
                                            Layout.fillWidth: true
                                            font.pixelSize: Design.Typography.caption
                                            text: qsTr("• Over the internet: the host must forward TCP port %1 on their router.").arg(root.session ? root.session.default_port : 0)
                                        }
                                    }
                                }

                                Item {
                                    Layout.fillHeight: true
                                    Layout.minimumHeight: Design.Metrics.space4
                                }

                                Design.IronButton {
                                    objectName: "multiplayerJoinButton"
                                    Layout.fillWidth: true
                                    implicitHeight: Design.Metrics.controlHeight + 6
                                    text: qsTr("Join War Room")
                                    tone: "primary"
                                    enabled: join_address.text.trim().length > 0
                                    onClicked: root.parse_and_join()
                                }
                            }
                        }
                    }
                }
            }

            // ── PHASE 2: CONNECTING / STARTING ─────────────────────────
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: root.phase === "connecting" || root.phase === "starting"

                Rectangle {
                    anchors.centerIn: parent
                    width: Math.min(parent.width, Design.A11y.scaled(480))
                    height: status_card_col.implicitHeight + Design.Metrics.space32 * 2
                    radius: Design.Metrics.radiusMedium
                    color: Design.Theme.panelIron
                    border.color: Design.Theme.borderStrong

                    ColumnLayout {
                        id: status_card_col
                        anchors.centerIn: parent
                        width: parent.width - Design.Metrics.space32 * 2
                        spacing: Design.Metrics.space16

                        // Animated bronze ring crest
                        Item {
                            Layout.alignment: Qt.AlignHCenter
                            implicitWidth: 56
                            implicitHeight: 56

                            Rectangle {
                                anchors.fill: parent
                                radius: 28
                                color: "transparent"
                                border.width: 2
                                border.color: Design.Theme.borderSubtle
                            }

                            Rectangle {
                                id: spinner_arc
                                anchors.fill: parent
                                radius: 28
                                color: "transparent"
                                border.width: 2
                                border.color: Design.Theme.accent
                                opacity: 0.85

                                SequentialAnimation on opacity  {
                                    running: (root.phase === "connecting" || root.phase === "starting") && Design.Motion.allowAmbientLoops
                                    loops: Animation.Infinite
                                    NumberAnimation {
                                        from: 0.35
                                        to: 1.0
                                        duration: 900
                                        easing.type: Easing.InOutSine
                                    }
                                    NumberAnimation {
                                        from: 1.0
                                        to: 0.35
                                        duration: 900
                                        easing.type: Easing.InOutSine
                                    }
                                }
                            }

                            Label {
                                anchors.centerIn: parent
                                text: root.phase === "connecting" ? "◈" : "⚔"
                                color: Design.Theme.focus
                                font.pixelSize: Design.Typography.heading
                            }
                        }

                        Heading {
                            Layout.alignment: Qt.AlignHCenter
                            text: root.phase === "connecting" ? qsTr("Connecting to War Room…") : qsTr("Marshaling Forces…")
                        }

                        Caption {
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            text: root.phase === "connecting" ? qsTr("Reaching %1 on port %2").arg(root.info.address || "").arg(root.info.port || 0) : qsTr("Synchronizing battlefield %1 with all commanders.").arg(root.map_name(root.info.map))
                        }
                    }
                }
            }

            // ── PHASE 3: LOBBY WAR TABLE (TWO-COLUMN LAYOUT) ───────────
            GridLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: root.phase === "lobby"
                columns: root.compact ? 1 : 2
                columnSpacing: Design.Metrics.space16
                rowSpacing: Design.Metrics.space16

                // LEFT DOSSIER: Battlefield Preview + Match Rules + Invite Card
                ColumnLayout {
                    Layout.fillHeight: !root.compact
                    Layout.fillWidth: root.compact
                    Layout.preferredWidth: root.compact ? -1 : Design.A11y.scaled(350)
                    Layout.maximumWidth: root.compact ? 9999 : Design.A11y.scaled(380)
                    spacing: Design.Metrics.space12

                    // Battlefield & Rules Card
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: dossier_col.implicitHeight + Design.Metrics.space16 * 2
                        radius: Design.Metrics.radiusMedium
                        color: Design.Theme.panelIron
                        border.color: Design.Theme.borderSubtle

                        ColumnLayout {
                            id: dossier_col
                            anchors.fill: parent
                            anchors.margins: Design.Metrics.space16
                            spacing: Design.Metrics.space12

                            Eyebrow {
                                text: qsTr("BATTLEFIELD & RULES")
                            }

                            // Framed Map Preview
                            Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredHeight: Design.A11y.scaled(140)
                                radius: Design.Metrics.radiusSmall
                                color: Design.Theme.backgroundDeep
                                border.color: Design.Theme.borderStrong
                                clip: true

                                Image {
                                    id: lobby_map_preview
                                    anchors.fill: parent
                                    source: root.lobby_map_entry ? map_thumbnails.source_for(root.lobby_map_entry.thumbnail || "", root.lobby_map_entry.path || "") : ""
                                    fillMode: Image.PreserveAspectCrop
                                    asynchronous: true
                                    smooth: true
                                    visible: status === Image.Ready
                                }

                                Rectangle {
                                    anchors.fill: parent
                                    gradient: Gradient {
                                        GradientStop {
                                            position: 0.0
                                            color: "#10000000"
                                        }
                                        GradientStop {
                                            position: 1.0
                                            color: "#CC0D0A08"
                                        }
                                    }
                                }

                                Label {
                                    anchors.centerIn: parent
                                    visible: !lobby_map_preview.visible
                                    text: root.map_name(root.info.map)
                                    color: Design.Theme.textSecondary
                                    font.family: Design.Typography.displayFamily
                                    font.pixelSize: Design.Typography.body
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: Design.Metrics.space4

                                FieldLabel {
                                    text: qsTr("MAP")
                                }

                                Label {
                                    visible: !root.hosting
                                    Layout.fillWidth: true
                                    text: root.map_name(root.info.map)
                                    color: Design.Theme.textPrimary
                                    font.family: Design.Typography.displayFamily
                                    font.pixelSize: Design.Typography.bodyLarge
                                    font.bold: true
                                    elide: Text.ElideRight
                                }

                                Design.IronDropdown {
                                    visible: root.hosting
                                    Layout.fillWidth: true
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
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: Design.Metrics.space4

                                FieldLabel {
                                    text: qsTr("STARTING TREASURY")
                                }

                                Label {
                                    visible: !root.hosting
                                    text: root.gold_label(root.info.starting_gold !== undefined ? root.info.starting_gold : -1)
                                    color: Design.Theme.focus
                                    font.pixelSize: Design.Typography.body
                                    font.bold: true
                                }

                                Design.IronDropdown {
                                    visible: root.hosting
                                    Layout.fillWidth: true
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
                        }
                    }

                    // Invite / Connection Card
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: invite_col.implicitHeight + Design.Metrics.space16 * 2
                        radius: Design.Metrics.radiusMedium
                        color: Design.Theme.panelIron
                        border.color: root.hosting ? Design.Theme.borderStrong : Design.Theme.borderSubtle

                        ColumnLayout {
                            id: invite_col
                            anchors.fill: parent
                            anchors.margins: Design.Metrics.space16
                            spacing: Design.Metrics.space8

                            RowLayout {
                                Layout.fillWidth: true

                                Eyebrow {
                                    Layout.fillWidth: true
                                    text: root.hosting ? qsTr("INVITE COMMANDERS") : qsTr("CONNECTION")
                                }

                                Design.IronBadge {
                                    text: qsTr("PORT %1").arg(root.info.port || 0)
                                    tone: root.hosting ? Design.Theme.accent : Design.Theme.success
                                }
                            }

                            Caption {
                                Layout.fillWidth: true
                                visible: root.hosting
                                font.pixelSize: Design.Typography.caption
                                text: qsTr("Share an address below with players on your network:")
                            }

                            Repeater {
                                model: root.hosting ? (root.info.local_addresses || []) : []

                                delegate: Rectangle {
                                    required property string modelData
                                    readonly property string full_invite: modelData + ":" + String(root.info.port || 0)
                                    readonly property bool is_copied: root.copied_address === full_invite

                                    Layout.fillWidth: true
                                    implicitHeight: Design.Metrics.controlHeight
                                    radius: Design.Metrics.radiusSmall
                                    color: Design.Theme.backgroundDeep
                                    border.color: is_copied ? Design.Theme.success : Design.Theme.borderSubtle

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: Design.Metrics.space12
                                        anchors.rightMargin: Design.Metrics.space4
                                        spacing: Design.Metrics.space8

                                        Label {
                                            Layout.fillWidth: true
                                            text: full_invite
                                            color: Design.Theme.textPrimary
                                            font.family: "monospace"
                                            font.pixelSize: Design.Typography.caption
                                            elide: Text.ElideRight
                                        }

                                        Design.IronButton {
                                            implicitWidth: 74
                                            implicitHeight: Design.Metrics.compactControlHeight + 2
                                            text: is_copied ? qsTr("Copied") : qsTr("Copy")
                                            tone: is_copied ? "primary" : "secondary"
                                            onClicked: root.copy_invite(full_invite)
                                        }
                                    }
                                }
                            }

                            Caption {
                                Layout.fillWidth: true
                                visible: !root.hosting
                                font.pixelSize: Design.Typography.caption
                                text: qsTr("Connected to %1 on port %2.").arg(root.info.address || qsTr("host")).arg(root.info.port || 0)
                            }
                        }
                    }

                    Item {
                        Layout.fillHeight: !root.compact
                    }
                }

                // RIGHT COLUMN: COMMAND ROSTER (SEATS)
                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    radius: Design.Metrics.radiusMedium
                    color: Design.Theme.panelIron
                    border.color: Design.Theme.borderSubtle

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: Design.Metrics.space16
                        spacing: Design.Metrics.space12

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Design.Metrics.space8

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2
                                Eyebrow {
                                    text: qsTr("COMMAND ROSTER")
                                }
                                Heading {
                                    text: qsTr("Forces & Alliances")
                                }
                            }

                            Design.IronBadge {
                                text: qsTr("%1 / %2 SEATS").arg(root.filled_seat_count).arg(root.open_seat_count)
                                tone: Design.Theme.accent
                            }

                            Design.IronBadge {
                                visible: root.total_human_count > 0
                                text: qsTr("%1 / %2 READY").arg(root.ready_human_count).arg(root.total_human_count)
                                tone: root.ready_human_count === root.total_human_count ? Design.Theme.success : Design.Theme.warning
                            }
                        }

                        ScrollView {
                            id: seats_scroll

                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true
                            contentWidth: availableWidth
                            ScrollBar.vertical: Design.IronScrollBar {
                            }

                            ColumnLayout {
                                width: seats_scroll.availableWidth
                                spacing: Design.Metrics.space8

                                Repeater {
                                    model: root.seats.length

                                    delegate: Rectangle {
                                        id: seat_card

                                        required property int index
                                        readonly property var seat: root.seats[index] || ({})
                                        readonly property bool is_closed: seat.kind === "closed"
                                        readonly property bool is_computer: seat.kind === "computer"
                                        readonly property bool is_open_human: seat.kind === "human" && !seat.name
                                        readonly property bool may_pick_nation: root.hosting || seat.local === true
                                        readonly property var faction_info: Design.FactionTheme.describe(seat.nation || "")
                                        readonly property color faction_accent: is_closed ? Design.Theme.borderSubtle : faction_info.accent

                                        Layout.fillWidth: true
                                        implicitHeight: seat_content.implicitHeight + Design.Metrics.space12 * 2
                                        radius: Design.Metrics.radiusSmall
                                        color: seat.local ? Design.Theme.panelLeather : (is_closed ? Design.Theme.backgroundDeep : Design.Theme.backgroundRaised)
                                        border.width: seat.local ? 1.5 : 1
                                        border.color: seat.local ? Design.Theme.accent : Design.Theme.borderSubtle
                                        opacity: is_closed ? 0.52 : 1.0

                                        // Left vertical faction accent stripe
                                        Rectangle {
                                            anchors.left: parent.left
                                            anchors.top: parent.top
                                            anchors.bottom: parent.bottom
                                            width: seat.local ? 4 : 3
                                            radius: 1
                                            color: seat_card.faction_accent
                                        }

                                        ColumnLayout {
                                            id: seat_content
                                            anchors.fill: parent
                                            anchors.leftMargin: Design.Metrics.space16
                                            anchors.rightMargin: Design.Metrics.space12
                                            anchors.topMargin: Design.Metrics.space12
                                            anchors.bottomMargin: Design.Metrics.space12
                                            spacing: Design.Metrics.space8

                                            // Top row: Faction Emblem + Player Name + Status Badges
                                            RowLayout {
                                                Layout.fillWidth: true
                                                spacing: Design.Metrics.space12

                                                Rectangle {
                                                    implicitWidth: 34
                                                    implicitHeight: 34
                                                    radius: 17
                                                    color: Design.Theme.backgroundDeep
                                                    border.color: seat_card.faction_accent
                                                    visible: !seat_card.is_closed

                                                    Image {
                                                        id: seat_emblem
                                                        anchors.centerIn: parent
                                                        width: 24
                                                        height: 24
                                                        source: seat_card.faction_info.emblem || ""
                                                        fillMode: Image.PreserveAspectFit
                                                        smooth: true
                                                        mipmap: true
                                                        visible: source.toString() !== "" && status === Image.Ready
                                                    }

                                                    Label {
                                                        anchors.centerIn: parent
                                                        visible: !seat_emblem.visible
                                                        text: seat_card.faction_info.glyph || "◈"
                                                        color: seat_card.faction_accent
                                                        font.pixelSize: Design.Typography.caption
                                                        font.bold: true
                                                    }
                                                }

                                                Label {
                                                    Layout.fillWidth: true
                                                    text: root.seat_title(seat_card.seat)
                                                    textFormat: Text.PlainText
                                                    color: seat_card.is_open_human || seat_card.is_closed ? Design.Theme.textSecondary : Design.Theme.textPrimary
                                                    font.family: seat_card.is_open_human || seat_card.is_closed ? Design.Typography.family : Design.Typography.displayFamily
                                                    font.pixelSize: Design.Typography.body
                                                    font.bold: !seat_card.is_open_human && !seat_card.is_closed
                                                    font.italic: seat_card.is_open_human
                                                    elide: Text.ElideRight
                                                }

                                                Design.IronBadge {
                                                    visible: seat_card.seat.local === true
                                                    text: qsTr("YOU")
                                                    tone: Design.Theme.accent
                                                }

                                                Design.IronBadge {
                                                    visible: seat_card.seat.host === true
                                                    text: qsTr("HOST")
                                                    tone: Design.Theme.accent
                                                }

                                                Design.IronBadge {
                                                    visible: seat_card.is_computer
                                                    text: qsTr("AI")
                                                    tone: Design.Theme.borderStrong
                                                }

                                                Design.IronBadge {
                                                    visible: seat_card.seat.kind === "human" && !!seat_card.seat.name && seat_card.seat.host !== true
                                                    text: seat_card.seat.ready ? qsTr("READY") : qsTr("NOT READY")
                                                    tone: seat_card.seat.ready ? Design.Theme.success : Design.Theme.warning
                                                }
                                            }

                                            // Bottom row: Cleanly grouped controls
                                            Flow {
                                                Layout.fillWidth: true
                                                spacing: Design.Metrics.space8

                                                Design.IronDropdown {
                                                    visible: root.hosting && seat_card.seat.host !== true
                                                    width: 132
                                                    accessibleName: qsTr("Seat")
                                                    model: root.seat_kinds
                                                    currentIndex: root.seat_kinds.indexOf(seat_card.seat.kind)
                                                    labelFor: function (data) {
                                                        return root.kind_label(data);
                                                    }
                                                    displayText: root.kind_label(seat_card.seat.kind)
                                                    onActivated: function (index) {
                                                        root.session.set_seat_kind(seat_card.seat.owner, root.seat_kinds[index]);
                                                    }
                                                }

                                                Design.IronDropdown {
                                                    width: 196
                                                    visible: !seat_card.is_closed
                                                    enabled: seat_card.may_pick_nation
                                                    accessibleName: qsTr("Nation")
                                                    model: root.nations
                                                    currentIndex: root.nation_index(seat_card.seat.nation)
                                                    labelFor: function (data) {
                                                        return data ? data.name : "";
                                                    }
                                                    displayText: currentIndex >= 0 ? root.nations[currentIndex].name : ""
                                                    onActivated: function (index) {
                                                        root.session.set_seat_nation(seat_card.seat.owner, root.nations[index].id);
                                                    }
                                                }

                                                Design.IronDropdown {
                                                    width: 118
                                                    visible: !seat_card.is_closed
                                                    enabled: root.hosting
                                                    accessibleName: qsTr("Team")
                                                    model: root.seats.length
                                                    currentIndex: (seat_card.seat.team || 1) - 1
                                                    labelFor: function (data) {
                                                        return qsTr("Team %1").arg(Number(data) + 1);
                                                    }
                                                    displayText: qsTr("Team %1").arg(seat_card.seat.team || 1)
                                                    onActivated: function (index) {
                                                        root.session.set_seat_team(seat_card.seat.owner, index + 1);
                                                    }
                                                }

                                                Design.IronDropdown {
                                                    width: 138
                                                    visible: seat_card.is_computer
                                                    enabled: root.hosting
                                                    accessibleName: DifficultyCatalog.label
                                                    model: DifficultyCatalog.entries
                                                    currentIndex: {
                                                        var wanted = seat_card.seat.difficulty || DifficultyCatalog.defaultId;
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
                                                        root.session.set_seat_difficulty(seat_card.seat.owner, DifficultyCatalog.entries[index].id);
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // ── BOTTOM ACTION FOOTER (LOBBY / REJOIN) ──────────────────
            Rectangle {
                Layout.fillWidth: true
                visible: root.phase === "lobby" || root.info.can_rejoin === true
                height: 1
                color: Design.Theme.borderSubtle
                opacity: 0.85
            }

            RowLayout {
                Layout.fillWidth: true
                visible: root.phase === "lobby" || root.info.can_rejoin === true
                spacing: Design.Metrics.space16

                // Live readiness / blocker guidance
                RowLayout {
                    Layout.fillWidth: true
                    spacing: Design.Metrics.space8
                    visible: root.phase === "lobby"

                    Rectangle {
                        implicitWidth: 10
                        implicitHeight: 10
                        radius: 5
                        color: {
                            if (root.hosting)
                                return root.info.can_start === true ? Design.Theme.success : Design.Theme.warning;
                            return root.local_seat && root.local_seat.ready ? Design.Theme.success : Design.Theme.accent;
                        }
                    }

                    Caption {
                        Layout.fillWidth: true
                        color: (root.hosting && root.info.can_start === true) ? Design.Theme.success : Design.Theme.textSecondary
                        text: {
                            if (root.hosting)
                                return root.info.can_start === true ? qsTr("All forces are ready for deployment.") : (root.info.blocker || "");
                            return root.local_seat && root.local_seat.ready ? qsTr("You are ready. Waiting for the host to launch the battle.") : qsTr("Choose your nation above, then mark yourself Ready.");
                        }
                    }
                }

                Design.IronButton {
                    objectName: "multiplayerStartButton"
                    visible: root.phase === "lobby" && root.hosting
                    implicitHeight: Design.Metrics.controlHeight + 6
                    implicitWidth: 200
                    text: qsTr("Start Battle")
                    tone: "primary"
                    enabled: root.info.can_start === true
                    onClicked: root.session.start()
                }

                Design.IronButton {
                    objectName: "multiplayerReadyButton"
                    visible: root.phase === "lobby" && !root.hosting
                    implicitHeight: Design.Metrics.controlHeight + 6
                    implicitWidth: 180
                    text: root.local_seat && root.local_seat.ready ? qsTr("Cancel Ready") : qsTr("Mark Ready")
                    tone: root.local_seat && root.local_seat.ready ? "secondary" : "primary"
                    onClicked: root.session.set_ready(!(root.local_seat && root.local_seat.ready))
                }

                Design.IronButton {
                    visible: root.info.can_rejoin === true
                    implicitHeight: Design.Metrics.controlHeight + 6
                    text: qsTr("Rejoin Battle")
                    tone: "primary"
                    onClicked: root.session.rejoin()
                }
            }
        }
    }
}
