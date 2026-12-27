import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design

ScrollView {
    id: idle_scroll

    required property var session
    required property var maps
    required property bool shallow
    required property bool compact
    required property bool narrow
    readonly property string callsign: name_field.text.trim() || qsTranslate("MultiplayerPanel", "Commander")
    readonly property var selected_host_map: maps[host_map.currentIndex] || null

    function focus_name() {
        name_field.forceActiveFocus();
    }

    function parse_and_join() {
        const raw = join_address.text.trim();
        if (!raw || !session)
            return;
        // A single colon separates a pasted host and port. Leave IPv6 intact.
        const colon = raw.lastIndexOf(":");
        const port = colon > 0 && raw.indexOf(":") === colon ? parseInt(raw.slice(colon + 1)) : 0;
        if (port >= 1 && port <= 65535) {
            join_address.text = raw.slice(0, colon).trim();
            join_port.text = String(port);
        }
        session.join(join_address.text.trim(), callsign, parseInt(join_port.text) || session.default_port);
    }

    readonly property MapThumbnails thumbnails: MapThumbnails {
    }

    component PortField: ColumnLayout {
        required property int defaultPort
        property alias text: field.text
        signal accepted

        Layout.preferredWidth: 130
        spacing: Design.Metrics.space4

        LobbyFieldLabel {
            text: qsTranslate("MultiplayerPanel", "TCP PORT")
        }

        Design.IronTextField {
            id: field

            Layout.fillWidth: true
            text: String(parent.defaultPort)
            validator: IntValidator {
                bottom: 1
                top: 65535
            }
            Accessible.name: qsTranslate("MultiplayerPanel", "Port")
            onAccepted: parent.accepted()
        }
    }

    clip: true
    contentWidth: availableWidth
    ScrollBar.vertical: Design.IronScrollBar {
        parent: idle_scroll
        x: idle_scroll.mirrored ? 0 : idle_scroll.width - width
        y: idle_scroll.topPadding
        height: idle_scroll.availableHeight
    }

    ColumnLayout {
        width: idle_scroll.availableWidth
        spacing: Design.Metrics.space16

        Item {
            Layout.fillWidth: true
            implicitHeight: identity_layout.implicitHeight

            GridLayout {
                id: identity_layout
                anchors.fill: parent
                columns: idle_scroll.narrow ? 1 : 3
                columnSpacing: Design.Metrics.space16
                rowSpacing: Design.Metrics.space8

                ColumnLayout {
                    spacing: 2
                    Label {
                        text: qsTranslate("MultiplayerPanel", "Your Commander Name")
                        color: Design.Theme.ink
                        font.family: Design.Typography.displayFamily
                        font.pixelSize: Design.Typography.bodyLarge
                        font.bold: true
                    }
                }

                Design.IronTextField {
                    id: name_field

                    objectName: "multiplayerName"
                    Layout.fillWidth: true
                    Layout.maximumWidth: idle_scroll.narrow ? 9999 : 340
                    maximumLength: 32
                    text: qsTranslate("MultiplayerPanel", "Commander")
                    placeholderText: qsTranslate("MultiplayerPanel", "Enter your callsign…")
                    Accessible.name: qsTranslate("MultiplayerPanel", "Your name")
                }

                LobbyCaption {
                    Layout.fillWidth: true
                    font.pixelSize: Design.Typography.caption
                    text: qsTranslate("MultiplayerPanel", "Shown to allies and rivals in the lobby and during battle.")
                }
            }
        }

        Design.IronRule {
            Layout.fillWidth: true
        }
        GridLayout {
            Layout.fillWidth: true
            columns: idle_scroll.compact ? 1 : 2
            columnSpacing: Design.Metrics.space32
            rowSpacing: Design.Metrics.space16

            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.alignment: Qt.AlignTop
                implicitHeight: host_card_col.implicitHeight

                ColumnLayout {
                    id: host_card_col
                    anchors.fill: parent
                    spacing: Design.Metrics.space12

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Design.Metrics.space12

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2

                            LobbyHeading {
                                text: qsTranslate("MultiplayerPanel", "Host a Battle")
                            }
                            LobbyCaption {
                                Layout.fillWidth: true
                                font.pixelSize: Design.Typography.caption
                                text: qsTranslate("MultiplayerPanel", "Choose a battlefield, open a war room, and invite others.")
                            }
                        }
                    }

                    // Live Map Preview
                    Design.IronWell {
                        Layout.fillWidth: true
                        Layout.preferredHeight: Design.A11y.scaled(idle_scroll.shallow ? 116 : 148)
                        color: Design.Theme.wash
                        clip: true

                        Image {
                            id: host_map_preview
                            anchors.fill: parent
                            source: idle_scroll.selected_host_map ? idle_scroll.thumbnails.source_for(idle_scroll.selected_host_map.thumbnail || "", idle_scroll.selected_host_map.path || "") : ""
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
                            text: idle_scroll.maps.length > 0 ? qsTranslate("MultiplayerPanel", "Preparing battlefield map…") : qsTranslate("MultiplayerPanel", "Loading battlefields…")
                            color: Design.Theme.inkFaint
                            font.pixelSize: Design.Typography.caption
                        }

                        RowLayout {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.bottom: parent.bottom
                            anchors.margins: Design.Metrics.space12
                            visible: idle_scroll.selected_host_map !== null

                            Label {
                                Layout.fillWidth: true
                                text: idle_scroll.selected_host_map ? idle_scroll.selected_host_map.name : ""
                                color: Design.Theme.ink
                                font.family: Design.Typography.displayFamily
                                font.pixelSize: Design.Typography.body
                                font.bold: true
                                elide: Text.ElideRight
                            }

                            Design.IronBadge {
                                text: qsTranslate("MultiplayerPanel", "HOST")
                                tone: Design.Theme.rubric
                            }
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: Design.Metrics.space4

                        LobbyFieldLabel {
                            text: qsTranslate("MultiplayerPanel", "BATTLEFIELD")
                        }

                        Design.IronDropdown {
                            id: host_map

                            objectName: "multiplayerHostMap"
                            Layout.fillWidth: true
                            accessibleName: qsTranslate("MultiplayerPanel", "Battlefield")
                            model: idle_scroll.maps
                            labelFor: function (data) {
                                return data ? data.name : "";
                            }
                            displayText: idle_scroll.selected_host_map ? idle_scroll.selected_host_map.name : qsTranslate("MultiplayerPanel", "Loading maps…")
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Design.Metrics.space12

                        PortField {
                            id: host_port
                            defaultPort: idle_scroll.session ? idle_scroll.session.default_port : 0
                        }

                        LobbyCaption {
                            Layout.fillWidth: true
                            Layout.alignment: Qt.AlignBottom
                            Layout.bottomMargin: Design.Metrics.space4
                            font.pixelSize: Design.Typography.caption
                            text: qsTranslate("MultiplayerPanel", "Keep the default port unless your network requires another.")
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
                        text: qsTranslate("MultiplayerPanel", "Open War Room")
                        tone: "primary"
                        enabled: idle_scroll.selected_host_map !== null
                        onClicked: idle_scroll.session.host(idle_scroll.selected_host_map.path, idle_scroll.callsign, parseInt(host_port.text) || 0)
                    }
                }
            }

            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.alignment: Qt.AlignTop
                implicitHeight: join_card_col.implicitHeight

                ColumnLayout {
                    id: join_card_col
                    anchors.fill: parent
                    spacing: Design.Metrics.space12

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Design.Metrics.space12

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2

                            LobbyHeading {
                                text: qsTranslate("MultiplayerPanel", "Join a Battle")
                            }
                            LobbyCaption {
                                Layout.fillWidth: true
                                font.pixelSize: Design.Typography.caption
                                text: qsTranslate("MultiplayerPanel", "Enter the host's IP address or hostname to take a seat.")
                            }
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: Design.Metrics.space4

                        LobbyFieldLabel {
                            text: qsTranslate("MultiplayerPanel", "HOST ADDRESS")
                        }

                        Design.IronTextField {
                            id: join_address

                            objectName: "multiplayerAddress"
                            Layout.fillWidth: true
                            placeholderText: qsTranslate("MultiplayerPanel", "e.g. 192.168.1.42 or host:port")
                            Accessible.name: qsTranslate("MultiplayerPanel", "Host's address")
                            onAccepted: idle_scroll.parse_and_join()
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Design.Metrics.space12

                        PortField {
                            id: join_port
                            defaultPort: idle_scroll.session ? idle_scroll.session.default_port : 0
                            onAccepted: idle_scroll.parse_and_join()
                        }

                        LobbyCaption {
                            Layout.fillWidth: true
                            Layout.alignment: Qt.AlignBottom
                            Layout.bottomMargin: Design.Metrics.space4
                            font.pixelSize: Design.Typography.caption
                            text: qsTranslate("MultiplayerPanel", "Paste address:port above and the port fills automatically.")
                        }
                    }

                    // Concise connection tips box
                    Design.IronWell {
                        Layout.fillWidth: true
                        implicitHeight: tips_col.implicitHeight + Design.Metrics.space12 * 2

                        ColumnLayout {
                            id: tips_col
                            anchors.fill: parent
                            anchors.margins: Design.Metrics.space12
                            spacing: Design.Metrics.space4

                            LobbySectionLabel {
                                text: qsTranslate("MultiplayerPanel", "CONNECTION GUIDE")
                            }

                            LobbyCaption {
                                Layout.fillWidth: true
                                font.pixelSize: Design.Typography.caption
                                text: qsTranslate("MultiplayerPanel", "• Same Wi-Fi / LAN: ask the host for their local IP shown inside the lobby.")
                            }

                            LobbyCaption {
                                Layout.fillWidth: true
                                font.pixelSize: Design.Typography.caption
                                text: qsTranslate("MultiplayerPanel", "• Over the internet: the host must forward TCP port %1 on their router.").arg(idle_scroll.session ? idle_scroll.session.default_port : 0)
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
                        text: qsTranslate("MultiplayerPanel", "Join War Room")
                        tone: "primary"
                        enabled: join_address.text.trim().length > 0
                        onClicked: idle_scroll.parse_and_join()
                    }
                }
            }
        }
    }
}
