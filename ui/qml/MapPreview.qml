import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design
import StandardOfIron.Core 1.0

Rectangle {
    id: root

    property var map_path: ""
    property var player_configs: []
    property bool loading: false
    property string preview_id: ""

    property var bases: []

    property var base_owners: ({})
    property string focused_base_key: ""
    property bool bases_interactive: false
    // The army a click will move: {owner, nationId, nationName, colorHex}.
    property var placing: null
    readonly property bool shows_placing: bases_interactive && !!placing

    property string legend_text: bases_interactive ? qsTr("Click a base to reseat") : qsTr("Bases in player colours")

    signal base_activated(string key)

    function refresh_preview() {
        if (!map_path || map_path === "" || !player_configs || player_configs.length === 0) {
            render_timer.stop();
            preview_image.source = "";
            preview_id = "";
            loading = false;
            return;
        }
        if (typeof game === "undefined" || !game.setup.map_preview)
            return;
        loading = true;
        render_timer.restart();
    }

    function render_preview_now() {
        if (!map_path || map_path === "" || !player_configs || player_configs.length === 0) {
            loading = false;
            return;
        }
        if (typeof game === "undefined" || !game.setup.map_preview) {
            loading = false;
            return;
        }
        try {
            var config_str = JSON.stringify(player_configs);
            var hash = 0;
            for (var i = 0; i < config_str.length; i++) {
                var code_point = config_str.charCodeAt(i);
                hash = ((hash << 5) - hash) + code_point;
                hash = hash & hash;
            }
            var new_id = map_path + "_" + hash + "_" + Date.now();
            var preview = game.setup.map_preview(map_path, player_configs);
            if (typeof map_preview_provider !== "undefined") {
                map_preview_provider.set_preview_image(new_id, preview);
                preview_id = new_id;
                preview_image.source = "image://mappreview/" + new_id;
            }
            loading = false;
        } catch (e) {
            console.error("MapPreview: Failed to generate preview:", e);
            loading = false;
        }
    }

    function owner_of(key) {
        if (!base_owners)
            return null;
        var entry = base_owners[String(key)];
        return entry === undefined ? null : entry;
    }

    radius: Design.Metrics.radiusSmall
    color: "#b814100d"
    border.color: "#6b5032"
    border.width: 1
    clip: true
    onMap_pathChanged: refresh_preview()
    onPlayer_configsChanged: refresh_preview()

    Timer {
        id: render_timer

        interval: 60
        repeat: false
        onTriggered: root.render_preview_now()
    }

    Image {
        id: preview_image

        anchors.fill: parent
        anchors.margins: 6
        anchors.bottomMargin: root.shows_placing ? placing_strip.height + 4 : 6
        fillMode: Image.PreserveAspectFit
        smooth: true
        cache: false
        visible: status === Image.Ready
    }

    Item {
        id: painted_area

        x: preview_image.x + (preview_image.width - preview_image.paintedWidth) / 2
        y: preview_image.y + (preview_image.height - preview_image.paintedHeight) / 2
        width: preview_image.paintedWidth
        height: preview_image.paintedHeight
        visible: preview_image.visible && root.bases_interactive

        Repeater {
            model: root.bases

            delegate: Item {
                id: marker

                readonly property var owner_entry: root.owner_of(modelData.key)
                readonly property bool taken: owner_entry !== null
                readonly property bool focused: root.focused_base_key === String(modelData.key)

                readonly property string emblem: taken && owner_entry.nationId ? String(Design.FactionTheme.emblemFor(owner_entry.nationId)) : ""

                width: focused ? Design.Metrics.space32 : Design.Metrics.space24
                height: width
                z: focused ? 1 : 0
                x: Number(modelData.previewX) * painted_area.width - width / 2
                y: Number(modelData.previewY) * painted_area.height - height / 2

                Rectangle {
                    anchors.centerIn: parent
                    width: parent.width
                    height: parent.height
                    radius: width / 2
                    color: "transparent"
                    border.width: marker.focused ? 3 : 2
                    border.color: marker.focused ? Design.Theme.focus : (marker_mouse.containsMouse ? Design.Theme.textPrimary : "transparent")
                    opacity: marker.focused || marker_mouse.containsMouse ? 1 : 0

                    Behavior on opacity  {
                        NumberAnimation {
                            duration: Theme.animFast
                        }
                    }
                }

                Rectangle {
                    objectName: "baseNationBadge"
                    anchors.fill: parent
                    anchors.margins: marker.focused ? 4 : 2
                    radius: width / 2
                    visible: marker.taken && !!marker.owner_entry.nationId
                    color: Design.Theme.backgroundDeep
                    border.width: 2
                    border.color: marker.taken ? marker.owner_entry.colorHex : "transparent"

                    Image {
                        anchors.fill: parent
                        anchors.margins: 2
                        visible: marker.emblem.length > 0
                        source: marker.emblem
                        fillMode: Image.PreserveAspectFit
                        smooth: true
                        mipmap: false
                    }

                    Text {
                        anchors.centerIn: parent
                        visible: marker.emblem.length === 0
                        text: marker.taken && marker.owner_entry.nationName ? String(marker.owner_entry.nationName).charAt(0) : ""
                        color: Design.Theme.textPrimary
                        font.pixelSize: Design.Typography.caption
                        font.bold: true
                    }
                }

                MouseArea {
                    id: marker_mouse

                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    acceptedButtons: Qt.LeftButton
                    onClicked: {
                        Design.UiSound.activate();
                        root.base_activated(String(modelData.key));
                    }
                    onContainsMouseChanged: {
                        if (containsMouse)
                            Design.UiSound.hover();
                    }
                }

                ToolTip.visible: marker_mouse.containsMouse
                ToolTip.delay: Design.Metrics.tooltipDelay
                ToolTip.text: marker.taken ? qsTr("%1 — held by %2").arg(String(modelData.name)).arg(String(marker.owner_entry.owner)) : qsTr("%1 — free, click to claim it").arg(String(modelData.name))
            }
        }
    }

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: legend_label.implicitHeight + Theme.spacingSmall
        color: "#df100c09"
        visible: preview_image.visible && !root.shows_placing && root.legend_text.length > 0

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            height: 1
            color: "#785a35"
        }

        Text {
            id: legend_label

            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.leftMargin: Theme.spacingTiny
            anchors.rightMargin: Theme.spacingTiny
            text: root.legend_text
            color: Design.Theme.textSecondary
            font.pixelSize: Design.Typography.caption
            fontSizeMode: Text.HorizontalFit
            minimumPixelSize: Design.Typography.minimumSize
            font.italic: true
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
        }
    }

    Rectangle {
        id: placing_strip

        objectName: "mapPlacingStrip"
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: root.border.width
        height: placing_row.implicitHeight + Design.Metrics.space8
        visible: root.shows_placing
        color: Design.Theme.backgroundDeep

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            height: 3
            color: root.placing ? root.placing.colorHex : "transparent"
        }

        RowLayout {
            id: placing_row

            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.leftMargin: Design.Metrics.space8
            anchors.rightMargin: Design.Metrics.space8
            spacing: Design.Metrics.space8

            Image {
                Layout.preferredWidth: Design.Metrics.space24
                Layout.preferredHeight: Design.Metrics.space24
                visible: source.toString().length > 0
                source: root.placing ? String(Design.FactionTheme.emblemFor(root.placing.nationId)) : ""
                fillMode: Image.PreserveAspectFit
                smooth: true
                mipmap: false
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0

                Text {
                    objectName: "mapPlacingNation"
                    Layout.fillWidth: true
                    text: root.placing ? String(root.placing.nationName) : ""
                    color: Design.Theme.textPrimary
                    font.pixelSize: Design.Typography.caption
                    font.bold: true
                    fontSizeMode: Text.HorizontalFit
                    minimumPixelSize: Design.Typography.minimumSize
                    elide: Text.ElideRight
                }

                Text {
                    objectName: "mapPlacingOwner"
                    Layout.fillWidth: true
                    text: root.placing ? qsTr("Placing: %1").arg(String(root.placing.owner)) : ""
                    color: Design.Theme.textSecondary
                    font.pixelSize: Design.Typography.caption
                    elide: Text.ElideRight
                }
            }
        }

        HoverHandler {
            id: placing_hover
        }

        ToolTip.visible: placing_hover.hovered
        ToolTip.delay: Design.Metrics.tooltipDelay
        ToolTip.text: qsTr("Click a base to reseat")
    }

    Text {
        anchors.centerIn: parent
        width: parent.width - Theme.spacingMedium * 2
        visible: !loading && !preview_image.visible
        text: map_path === "" ? qsTr("Select a map\nto see preview") : qsTr("No preview available")
        color: Design.Theme.textDisabled
        font.pixelSize: Design.Typography.caption
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
    }

    Text {
        anchors.centerIn: parent
        visible: loading
        text: Design.Icons.autoGather
        font.pixelSize: Design.Typography.glyph
        color: Design.Theme.accent

        RotationAnimator on rotation  {
            from: 0
            to: 360
            duration: 1500
            loops: Animation.Infinite
            running: root.loading
        }
    }
}
