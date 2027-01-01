import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design
import StandardOfIron.Core 1.0
import "skirmish_rules.js" as Rules

Item {
    id: root

    required property var catalog
    required property bool show_player_maps
    required property bool maps_loading
    required property bool narrow
    required property int current_index
    property string editor_error: ""

    signal selected(int index)
    signal accepted
    signal show_builtin
    signal refresh_requested
    signal new_map_requested

    function reset() {
        map_thumbnails.cache = ({});
        map_thumbnails.queue = [];
        editor_error = "";
    }

    function reveal_selection() {
        list.currentIndex = root.current_index;
        if (root.current_index >= 0)
            list.positionViewAtIndex(root.current_index, ListView.Contain);
    }

    onCurrent_indexChanged: Qt.callLater(reveal_selection)

    MapThumbnails {
        id: map_thumbnails
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.spacingSmall

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingSmall

            Label {
                text: root.show_player_maps ? qsTranslate("MapSelect", "My Maps") : qsTranslate("MapSelect", "Battlefields")
                Layout.fillWidth: true
                elide: Text.ElideRight
                color: Design.Theme.ink
                font.pixelSize: Design.Typography.subheading
                font.bold: true
                font.family: Design.Typography.displayFamily
            }

            Text {
                text: qsTranslate("MapSelect", "Loading maps...")
                visible: !root.narrow && maps_loading && list.count > 0
                color: Design.Theme.inkMuted
                font.pixelSize: Design.Typography.caption
            }

            Design.IronBadge {
                text: Design.Numerals.grouped(list.count)
                visible: list.count > 0
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingSmall
            visible: typeof game !== "undefined" && !!game.setup.refresh_player_maps

            StyledButton {
                objectName: "skirmishCatalog"
                button_style: "small"
                Layout.fillWidth: true
                text: root.show_player_maps ? qsTranslate("MapSelect", "Built-in") : qsTranslate("MapSelect", "My Maps")
                onClicked: root.show_player_maps ? root.show_builtin() : root.refresh_requested()
            }

            StyledButton {
                objectName: "skirmishEditor"
                button_style: "small"
                Layout.fillWidth: true
                text: qsTranslate("MapSelect", "Editor")
                onClicked: root.editor_error = game.setup.open_map_editor() ? "" : qsTranslate("MapSelect", "Could not start the editor. Verify your game installation.")
            }
        }

        Text {
            Layout.fillWidth: true
            visible: root.editor_error !== ""
            text: root.editor_error
            wrapMode: Text.WordWrap
            color: Design.Theme.inkMuted
            font.pixelSize: Design.Typography.label
        }

        Item {
            id: list_frame

            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true

            ListView {
                id: list

                anchors.fill: parent
                model: root.catalog
                spacing: Theme.spacingSmall
                keyNavigationWraps: false
                boundsBehavior: Flickable.StopAtBounds
                visible: count > 0

                ScrollBar.vertical: Design.IronScrollBar {
                    id: map_list_scroll_bar
                }

                delegate: Rectangle {
                    id: map_card

                    required property int index
                    readonly property var entry: Rules.map_entry(root.catalog, index)
                    readonly property bool current: index === root.current_index
                    readonly property int slot_count: Number(Rules.field(entry, "playerCount") || 0)

                    width: list.width - (map_list_scroll_bar.overflowing ? map_list_scroll_bar.thickness + Theme.spacingTiny : 0)
                    height: 84
                    clip: true
                    color: "transparent"

                    Design.IronRowFace {
                        anchors.fill: parent
                        selected: map_card.current
                        hovered: map_mouse.containsMouse
                    }

                    Rectangle {
                        id: thumb_wrap

                        width: root.narrow ? 64 : 92
                        height: root.narrow ? 48 : 64
                        color: Design.Theme.wash
                        clip: true

                        anchors {
                            left: parent.left
                            leftMargin: Theme.spacingSmall
                            verticalCenter: parent.verticalCenter
                        }

                        Image {
                            id: thumb_image
                            cache: !root.show_player_maps

                            anchors.fill: parent
                            source: map_thumbnails.source_for(Rules.field(map_card.entry, "thumbnail"), Rules.field(map_card.entry, "path"))
                            asynchronous: true
                            fillMode: Image.PreserveAspectCrop
                            visible: status === Image.Ready
                        }

                        Text {
                            anchors.centerIn: parent
                            visible: !thumb_image.visible
                            text: Design.Icons.map
                            font.pixelSize: Design.Typography.glyphSmall
                            color: map_card.current ? Design.Theme.ink : Design.Theme.inkFaint
                        }
                    }

                    Item {
                        anchors {
                            left: thumb_wrap.right
                            right: parent.right
                            top: parent.top
                            bottom: parent.bottom
                            leftMargin: Theme.spacingSmall
                            rightMargin: Theme.spacingSmall
                            topMargin: Theme.spacingSmall
                            bottomMargin: Theme.spacingSmall
                        }

                        Text {
                            id: map_name

                            text: typeof map_card.entry === "string" ? map_card.entry : Rules.field(map_card.entry, "name")
                            textFormat: Text.PlainText
                            color: Design.Theme.ink
                            font.pixelSize: Design.Typography.body
                            font.bold: true
                            font.family: Design.Typography.displayFamily
                            elide: Text.ElideRight

                            anchors {
                                top: parent.top
                                left: parent.left
                                right: slot_badge.left
                                rightMargin: Theme.spacingSmall
                            }
                        }

                        Design.IronBadge {
                            id: slot_badge

                            text: Design.Icons.population + " " + Design.Numerals.grouped(map_card.slot_count)
                            tone: map_card.current ? Design.Theme.focus : Design.Theme.inkMuted
                            visible: map_card.slot_count > 0

                            anchors {
                                top: parent.top
                                right: parent.right
                            }
                        }

                        Text {
                            text: Rules.field(map_card.entry, "description")
                            textFormat: Text.PlainText
                            color: Design.Theme.inkMuted
                            font.pixelSize: Design.Typography.caption
                            wrapMode: Text.WordWrap
                            maximumLineCount: 2
                            elide: Text.ElideRight

                            anchors {
                                left: parent.left
                                right: parent.right
                                top: map_name.bottom
                                bottom: parent.bottom
                                topMargin: Theme.spacingTiny
                            }
                        }
                    }

                    MouseArea {
                        id: map_mouse

                        anchors.fill: parent
                        hoverEnabled: true
                        acceptedButtons: Qt.LeftButton
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            Design.UiSound.activate();
                            root.selected(index);
                        }
                        onDoubleClicked: root.accepted()
                        onContainsMouseChanged: {
                            if (containsMouse)
                                Design.UiSound.hover();
                        }
                    }
                }
            }

            Column {
                anchors.centerIn: parent
                spacing: Theme.spacingSmall
                visible: maps_loading && list.count === 0

                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: Design.Icons.autoGather
                    font.pixelSize: Design.Typography.glyph
                    color: Design.Theme.rubric

                    RotationAnimator on rotation  {
                        from: 0
                        to: 360
                        duration: 1500
                        loops: Animation.Infinite
                        running: maps_loading
                    }
                }

                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: qsTranslate("MapSelect", "Loading maps...")
                    color: Design.Theme.inkMuted
                    font.pixelSize: Design.Typography.label
                }
            }

            Text {
                anchors.centerIn: parent
                visible: !maps_loading && list.count === 0
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                text: root.show_player_maps ? qsTranslate("MapSelect", "No playable maps yet. In the editor, choose File → Export to My Maps, then refresh.") : qsTranslate("MapSelect", "No maps available")
                color: Design.Theme.inkMuted
                font.pixelSize: Design.Typography.label
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingSmall

            StyledButton {
                button_style: "small"
                visible: root.show_player_maps
                enabled: !root.maps_loading
                Layout.fillWidth: true
                text: qsTranslate("MapSelect", "Refresh")
                onClicked: root.refresh_requested()
            }

            StyledButton {
                objectName: "skirmishNewMap"
                button_style: "small"
                Layout.fillWidth: true
                text: "+ " + qsTranslate("SkirmishMapGenerator", "New Map")
                onClicked: root.new_map_requested()
                Keys.onReturnPressed: root.new_map_requested()
                Keys.onEnterPressed: root.new_map_requested()
            }
        }
    }
}
