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
    // One row of names and a line about the chosen one, for a screen's footer.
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

    implicitWidth: root.segmented ? 480 : root.preferred_width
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

        Rectangle {
            width: parent.width
            height: Design.Metrics.controlHeight + Design.Metrics.space4
            visible: root.segmented
            radius: Design.Metrics.radiusSmall
            color: "transparent"
            border.width: Design.Metrics.borderThin
            border.color: root.activeFocus ? Design.Theme.borderStrong : Design.Theme.borderSubtle

            Row {
                anchors.fill: parent
                anchors.margins: Design.Metrics.borderThin

                Repeater {
                    model: root.segmented ? root.entries : []

                    delegate: Rectangle {
                        id: segment

                        required property int index
                        required property var modelData

                        readonly property bool selected: root.selected_id === segment.modelData.id

                        width: parent.width / root.entries.length
                        height: parent.height
                        radius: Design.Metrics.radiusSmall
                        color: segment.selected ? Qt.alpha(segment.modelData.accent, 0.2) : (segment_mouse.containsMouse ? Design.Theme.rowHoverFill : "transparent")
                        border.width: segment.selected ? Design.Metrics.borderThin : 0
                        border.color: segment.modelData.accent

                        Accessible.role: Accessible.RadioButton
                        Accessible.name: segment.modelData.name
                        Accessible.description: DifficultyCatalog.summary_for(root.presets, segment.modelData.id)
                        Accessible.checked: segment.selected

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
                                width: Math.min(implicitWidth, Math.max(0, segment.width - segment_icon.width - parent.spacing - Design.Metrics.space8))
                                text: segment.modelData.name
                                color: segment.selected ? Design.Theme.textPrimary : Design.Theme.textSecondary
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
                    radius: 8
                    color: card.selected ? Qt.lighter(Design.Theme.panelIron, 1.35) : Design.Theme.panelIron
                    border.width: card.selected || card.focused ? 2 : 1
                    border.color: card.selected ? card.modelData.accent : (hover.containsMouse ? Design.Theme.borderStrong : Design.Theme.borderSubtle)

                    Accessible.role: Accessible.RadioButton
                    Accessible.name: card.modelData.name
                    Accessible.description: card.summary_text
                    Accessible.checked: card.selected

                    Behavior on border.color  {
                        ColorAnimation {
                            duration: Design.Motion.fast
                        }
                    }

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

                    Rectangle {
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: 6
                        width: 14
                        height: 14
                        radius: 7
                        visible: card.selected
                        color: card.modelData.accent

                        Text {
                            anchors.centerIn: parent
                            text: "✓"
                            color: Design.Theme.backgroundDeep
                            font.pixelSize: Design.Typography.caption
                            font.bold: true
                        }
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
