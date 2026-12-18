import QtQuick 2.15
import QtQuick.Controls 2.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design

FocusScope {
    id: root

    property var presets: (typeof game !== "undefined" && game.setup) ? game.setup.difficulty_presets : []
    property string selected_id: DifficultyCatalog.defaultId
    property bool compact: false
    property bool show_heading: true
    // Show one summary for the chosen preset when there is little room.
    property bool segmented: false

    signal chosen(string difficulty_id)

    readonly property var entries: DifficultyCatalog.entries
    readonly property int compact_card_minimum_width: 200
    readonly property int standard_card_width: 168
    readonly property int card_spacing: 8
    readonly property int preferred_columns: root.compact ? 2 : root.entries.length
    readonly property int preferred_card_width: root.compact ? root.compact_card_minimum_width : root.standard_card_width
    readonly property int preferred_width: root.preferred_columns * root.preferred_card_width + root.card_spacing * (root.preferred_columns - 1)
    readonly property int single_row_card_minimum_width: 230
    readonly property bool compact_single_row: root.compact && column.width >= root.entries.length * root.single_row_card_minimum_width + root.card_spacing * (root.entries.length - 1)
    readonly property int compact_columns: root.compact_single_row ? root.entries.length : Math.max(1, Math.min(2, Math.floor((column.width + root.card_spacing) / (root.compact_card_minimum_width + root.card_spacing))))
    readonly property int card_width: root.compact ? Math.floor((column.width - root.card_spacing * (root.compact_columns - 1)) / root.compact_columns) : root.standard_card_width
    property real compact_content_height: 0
    readonly property int card_height: root.compact ? Math.max(root.compact_single_row ? 58 : 46, Math.ceil(root.compact_content_height) + 8) : 158

    function refresh_compact_content_height() {
        let tallest = 0;
        for (let i = 0; i < card_repeater.count; i++) {
            let card = card_repeater.itemAt(i);
            if (card)
                tallest = Math.max(tallest, card.compact_content_height);
        }
        root.compact_content_height = tallest;
    }

    function index_of(difficultyId) {
        for (let i = 0; i < root.entries.length; i++) {
            if (root.entries[i].id === difficultyId)
                return i;
        }
        return 1;
    }

    function select_index(index) {
        let clamped = Math.max(0, Math.min(root.entries.length - 1, index));
        let next = root.entries[clamped].id;
        if (next === root.selected_id)
            return;
        root.selected_id = next;
        Design.UiSound.activate();
        root.chosen(next);
    }

    function segment_summary() {
        let preset = DifficultyCatalog.preset_for(root.presets, root.selected_id);
        if (preset && preset.resource_multiplier === 1 && preset.unit_multiplier === 1 && preset.wave_multiplier === 1)
            return qsTr("The enemy fights at the strength the scenario sets.");
        return DifficultyCatalog.summary(preset);
    }

    function step(delta) {
        root.select_index(root.index_of(root.selected_id) + delta);
    }

    implicitWidth: root.segmented && !root.compact ? 480 : root.preferred_width
    implicitHeight: column.implicitHeight

    Keys.onLeftPressed: root.step(-1)
    Keys.onRightPressed: root.step(1)
    Keys.onUpPressed: root.step(-1)
    Keys.onDownPressed: root.step(1)

    Column {
        id: column

        width: parent.width
        spacing: 8

        Row {
            id: heading_row

            width: column.width
            visible: root.show_heading && !root.segmented
            spacing: 8

            Text {
                id: difficulty_label

                anchors.verticalCenter: parent.verticalCenter
                text: DifficultyCatalog.label
                color: Design.Theme.textPrimary
                font.pixelSize: Design.Typography.body
                font.bold: true
            }

            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: DifficultyCatalog.scopeNote
                color: Design.Theme.textSecondary
                font.pixelSize: Design.Typography.caption
                width: Math.max(0, heading_row.width - difficulty_label.implicitWidth - heading_row.spacing)
                wrapMode: Text.WordWrap
                elide: Text.ElideRight
            }
        }

        Design.IronWell {
            width: parent.width
            height: segments.implicitHeight + Design.Metrics.space2 * 2
            visible: root.segmented

            Grid {
                id: segments

                anchors.left: parent.left
                anchors.top: parent.top
                anchors.right: parent.right
                anchors.margins: Design.Metrics.space2
                columns: root.preferred_columns

                Repeater {
                    model: root.segmented ? root.entries : []

                    delegate: Item {
                        id: segment

                        required property int index
                        required property var modelData

                        readonly property bool selected: root.selected_id === segment.modelData.id

                        objectName: "difficultySegment_" + modelData.id
                        width: segments.width / segments.columns
                        height: Design.Metrics.controlHeight + Design.Metrics.space4 - Design.Metrics.borderThin * 2

                        Accessible.role: Accessible.RadioButton
                        Accessible.name: segment.modelData.name
                        Accessible.description: DifficultyCatalog.summary_for(root.presets, segment.modelData.id)
                        Accessible.checked: segment.selected

                        // The one block left proud of the slot is the one chosen.
                        Design.IronPlate {
                            anchors.fill: parent
                            visible: segment.selected || segment_mouse.containsMouse
                            fill: segment.selected ? Design.Theme.rowSelectedFill : Design.Theme.panelIron
                            chamfer: Design.Metrics.chamferSmall
                            edge: segment.selected && root.activeFocus ? Design.Theme.focus : "transparent"
                            edgeWidth: segment.selected && root.activeFocus ? Design.Metrics.borderFocus : 0
                        }

                        Row {
                            anchors.centerIn: parent
                            spacing: Design.Metrics.space8

                            Design.IronVectorIcon {
                                id: segment_icon

                                anchors.verticalCenter: parent.verticalCenter
                                iconId: segment.modelData.icon
                                accent: segment.modelData.accent
                                width: Design.Metrics.iconMedium
                                height: width
                                opacity: segment.selected ? 1 : 0.82
                            }

                            Text {
                                anchors.verticalCenter: parent.verticalCenter
                                width: Math.min(implicitWidth, Math.max(0, segment.width - segment_icon.width - Design.Metrics.space8 * 2))
                                text: segment.modelData.name
                                color: segment.selected ? Design.Theme.accent : Design.Theme.textSecondary
                                font.family: Design.Typography.family
                                font.pixelSize: Design.Typography.label
                                font.weight: segment.selected ? Design.Typography.bold : Design.Typography.medium
                                elide: Text.ElideRight
                            }
                        }

                        MouseArea {
                            id: segment_mouse

                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onContainsMouseChanged: {
                                if (containsMouse)
                                    Design.UiSound.hover();
                            }
                            onClicked: {
                                root.forceActiveFocus();
                                root.select_index(segment.index);
                            }
                        }

                        ToolTip.visible: segment_mouse.containsMouse
                        ToolTip.delay: Design.Metrics.tooltipDelay
                        ToolTip.text: segment.modelData.quip + "\n" + DifficultyCatalog.summary_for(root.presets, segment.modelData.id)
                    }
                }
            }
        }

        Text {
            objectName: "difficultyCompactSummary"
            width: parent.width
            visible: root.segmented
            text: root.segmented ? root.segment_summary() : ""
            color: Design.Theme.textSecondary
            font.family: Design.Typography.family
            font.pixelSize: Design.Typography.caption
            wrapMode: Text.WordWrap
        }

        Flow {
            visible: !root.segmented
            width: parent.width
            spacing: root.card_spacing

            Repeater {
                id: card_repeater

                model: root.segmented ? [] : root.entries
                onItemAdded: Qt.callLater(root.refresh_compact_content_height)

                delegate: Rectangle {
                    id: card

                    required property int index
                    required property var modelData

                    readonly property bool selected: root.selected_id === card.modelData.id
                    readonly property bool focused: root.activeFocus && card.selected
                    readonly property string summary_text: DifficultyCatalog.summary_for(root.presets, card.modelData.id)
                    readonly property real compact_content_height: compact_column.implicitHeight

                    onCompact_content_heightChanged: Qt.callLater(root.refresh_compact_content_height)

                    width: root.card_width
                    height: root.card_height
                    color: "transparent"

                    Design.IronRowFace {
                        anchors.fill: parent
                        selected: card.selected
                        hovered: hover.containsMouse
                        focusRing: card.focused
                    }

                    Accessible.role: Accessible.RadioButton
                    Accessible.name: card.modelData.name
                    Accessible.description: card.summary_text
                    Accessible.checked: card.selected

                    Column {
                        anchors.fill: parent
                        anchors.margins: 8
                        spacing: 4
                        visible: !root.compact

                        Design.IronVectorIcon {
                            anchors.horizontalCenter: parent.horizontalCenter
                            iconId: card.modelData.icon
                            accent: card.modelData.accent
                            width: Design.Metrics.iconMedium * 2
                            height: width
                            opacity: card.selected ? 1 : 0.82
                        }

                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: card.modelData.name
                            color: card.selected ? card.modelData.accent : Design.Theme.textPrimary
                            font.pixelSize: Design.Typography.label
                            font.bold: true
                        }

                        Text {
                            width: parent.width
                            text: card.summary_text
                            color: Design.Theme.textSecondary
                            font.pixelSize: Design.Typography.caption
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.WordWrap
                            maximumLineCount: 3
                            elide: Text.ElideRight
                        }
                    }

                    Row {
                        anchors.fill: parent
                        anchors.leftMargin: 8
                        anchors.rightMargin: 22
                        anchors.topMargin: 4
                        anchors.bottomMargin: 4
                        spacing: 8
                        visible: root.compact

                        Design.IronVectorIcon {
                            anchors.verticalCenter: parent.verticalCenter
                            iconId: card.modelData.icon
                            accent: card.modelData.accent
                            width: Design.Metrics.iconMedium
                            height: width
                            opacity: card.selected ? 1 : 0.82
                        }

                        Column {
                            id: compact_column

                            anchors.verticalCenter: parent.verticalCenter
                            width: Math.max(0, parent.width - Design.Metrics.iconMedium - 8)
                            spacing: 1

                            Text {
                                text: card.modelData.name
                                color: card.selected ? card.modelData.accent : Design.Theme.textPrimary
                                font.pixelSize: Design.Typography.caption
                                font.bold: true
                            }

                            Text {
                                objectName: "difficultyCompactSummary"
                                width: parent.width
                                text: card.summary_text
                                color: Design.Theme.textSecondary
                                font.pixelSize: Design.Typography.caption
                                wrapMode: Text.WordWrap
                            }
                        }
                    }

                    Design.IronHedera {
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: Design.Metrics.space8
                        width: Design.Metrics.iconSmall
                        height: Math.round(width * 0.74)
                        visible: card.selected
                        color: Design.Theme.accent
                    }

                    MouseArea {
                        id: hover

                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onContainsMouseChanged: {
                            if (containsMouse)
                                Design.UiSound.hover();
                        }
                        onClicked: {
                            root.forceActiveFocus();
                            root.select_index(card.index);
                        }
                    }

                    ToolTip {
                        visible: hover.containsMouse || card.focused
                        delay: hover.containsMouse ? 400 : 0
                        text: card.modelData.quip + "\n" + card.summary_text
                    }
                }
            }
        }
    }
}
