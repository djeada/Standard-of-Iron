import QtQuick 2.15
import QtQuick.Controls 2.15
import StandardOfIron.Design 1.0 as Design

Item {
    id: formationPanel

    property bool placing: false
    property var options: ({})
    property var intents: []
    property bool advanced_expanded: false
    property string hovered_intent: ""
    property var doctrines: []

    property real max_height: 0

    readonly property int content_width: Design.A11y.scaled(single_unit ? 364 : 468)

    readonly property string doctrine_name: options.doctrine_display_name !== undefined ? options.doctrine_display_name : ""
    readonly property string warning: options.warning !== undefined ? options.warning : ""
    readonly property string active_intent: options.intent !== undefined ? options.intent : "faction_default"

    readonly property int unit_count: options.unit_count !== undefined ? options.unit_count : 0
    readonly property int placed_count: options.placed_count !== undefined ? options.placed_count : 0
    readonly property int slot_count: options.slot_count !== undefined ? options.slot_count : 0
    readonly property int blocked_slots: options.blocked_slots !== undefined ? options.blocked_slots : 0
    readonly property int adjusted_slots: options.adjusted_slots !== undefined ? options.adjusted_slots : 0
    readonly property int ranks: options.ranks !== undefined ? options.ranks : 0
    readonly property int files: options.files !== undefined ? options.files : 0
    readonly property real plan_frontage: options.plan_frontage !== undefined ? options.plan_frontage : 0
    readonly property real plan_depth: options.plan_depth !== undefined ? options.plan_depth : 0
    readonly property bool plan_valid: options.plan_valid !== undefined ? options.plan_valid : false
    readonly property bool single_unit: options.single_unit === true
    readonly property string unit_label: options.unit_label !== undefined ? options.unit_label : ""
    readonly property bool right_drag_gesture: options.gesture === "right_drag"
    readonly property real facing_degrees: options.facing_degrees !== undefined ? options.facing_degrees : 0
    readonly property bool facing_explicit: options.facing_explicit === true

    readonly property string described_intent: hovered_intent.length > 0 ? hovered_intent : active_intent
    readonly property bool adjusted: adjusted_slots > 0 || options.shifted === true || options.narrowed === true
    readonly property string fit_label: !plan_valid ? qsTr("Blocked") : blocked_slots > 0 ? qsTr("Partial fit") : adjusted ? qsTr("Adjusted") : qsTr("Ready")
    readonly property color fit_tone: !plan_valid ? Design.Theme.danger : blocked_slots > 0 || adjusted ? Design.Theme.warning : Design.Theme.success

    readonly property var doctrine_names: {
        var out = [];
        for (var i = 0; i < doctrines.length; ++i)
            out.push(doctrines[i].name);
        return out;
    }

    readonly property int doctrine_index: {
        if (options.doctrine_locked !== true)
            return 0;
        for (var i = 0; i < doctrines.length; ++i) {
            if (doctrines[i].id === options.doctrine)
                return i;
        }
        return 0;
    }

    visible: placing
    implicitWidth: card.width
    implicitHeight: card.height

    function game_ready() {
        return typeof game !== 'undefined' && game.placement !== undefined;
    }

    function refresh() {
        if (!game_ready())
            return;
        options = game.placement.formation_options;
        var next_intents = game.placement.formation_intents;
        if (String(next_intents) !== String(intents))
            intents = next_intents;
        if (doctrines.length === 0 && game.placement.formation_doctrine_options)
            doctrines = game.placement.formation_doctrine_options();
    }

    function heading_text() {
        var degrees = Math.round(((facing_degrees % 360) + 360) % 360) % 360;
        return qsTr("%1°").arg(degrees);
    }

    function fit_message() {
        if (warning.length > 0)
            return warning;
        if (!plan_valid)
            return qsTr("Choose another position or formation.");
        if (adjusted_slots === 1)
            return qsTr("A diamond marks the position moved to fit the ground.");
        if (adjusted_slots > 1)
            return qsTr("Diamonds mark %1 positions moved to fit the ground.").arg(adjusted_slots);
        if (options.narrowed)
            return qsTr("The line narrowed to fit the ground.");
        if (options.shifted)
            return qsTr("The centre shifted to nearby open ground.");
        return single_unit ? qsTr("The arrow shows where this unit will face.") : qsTr("Chevrons mark the front of each unit.");
    }

    function gesture_hint() {
        if (right_drag_gesture) {
            if (single_unit)
                return qsTr("Drag to face the unit · Release to move it") + "\n" + qsTr("Wheel to turn · Esc to cancel");
            return qsTr("1–0 to choose · Drag to face · Release to deploy") + "\n" + qsTr("Wheel to turn · Ctrl+wheel for depth · Esc to cancel");
        }
        if (single_unit)
            return qsTr("Click to move or drag to set facing") + "\n" + qsTr("Wheel to turn · Right-click or Esc to cancel");
        return qsTr("Click to deploy or drag to set width and facing") + "\n" + qsTr("Wheel to turn · Ctrl+wheel for depth · Right-click or Esc to cancel");
    }

    function doctrine_id_at(index) {
        return index >= 0 && index < doctrines.length ? doctrines[index].id : "";
    }

    function intent_label(intent_id) {
        if (!game_ready() || !game.placement.formation_intent_display_name)
            return intent_id;
        return game.placement.formation_intent_display_name(intent_id);
    }

    function intent_blocked_reason(intent_id) {
        var reasons = options.unavailable_reasons;
        return reasons && reasons[intent_id] ? reasons[intent_id] : "";
    }

    function intent_shape(intent_id) {
        switch (intent_id) {
        case "faction_default":
            return ".#.#.#." + "#.#.#.#" + "..@@@.." + ".......";
        case "line":
            return "......." + "#######" + "..@@@.." + ".......";
        case "column":
            return "..###.." + "..###.." + "..###.." + "..###..";
        case "defensive":
            return ".#####." + ".#...#." + ".#.@.#." + ".#####.";
        case "assault":
            return "...#..." + "..###.." + ".#####." + "#######";
        case "encirclement":
            return "#.....#" + ".#...#." + "..###.." + "...@...";
        case "siege_escort":
            return "#######" + ".#####." + "..@@@.." + ".......";
        case "triplex_acies":
            return "#.#.#.#" + ".#.#.#." + "#.#.#.#" + ".......";
        case "convex_crescent":
            return "..###.." + ".#####." + "#.....#" + "#.....#";
        case "elephant_screen":
            return "@.@.@.@" + "......." + "#######" + ".#####.";
        }
        return "";
    }

    function intent_purpose(intent_id) {
        switch (intent_id) {
        case "faction_default":
            return qsTr("Arrange units by role using the selected doctrine.");
        case "line":
            return qsTr("Cover a broad front with fewer ranks behind it.");
        case "column":
            return qsTr("Fit through narrow passes with fewer units abreast.");
        case "defensive":
            return qsTr("Face out around support units. Guard raises shields on eligible troops.");
        case "assault":
            return qsTr("Lead with a wedge. A narrow point puts fewer units in the front rank.");
        case "encirclement":
            return qsTr("Curve the wings forward and place cavalry on the flanks.");
        case "siege_escort":
            return qsTr("Place siege engines behind an infantry screen.");
        case "triplex_acies":
            return qsTr("Deploy three staggered lines that open lanes for approaching elephants.");
        case "convex_crescent":
            return qsTr("The centre gives ground under pressure, then the wings turn inward.");
        case "elephant_screen":
            return qsTr("Spread war elephants ahead of the main line.");
        }
        return "";
    }

    function measure(value) {
        return qsTr("%1 m").arg(Math.round(value));
    }

    onPlacingChanged: {
        hovered_intent = "";
        if (placing)
            viewport.contentY = 0;
        refresh();
    }

    Connections {
        function onFormation_options_changed() {
            formationPanel.refresh();
        }

        ignoreUnknownSignals: true
        target: formationPanel.game_ready() ? game.placement : null
    }

    Rectangle {
        id: card

        color: "transparent"
        height: viewport.height + Design.Metrics.space16 * 2
        width: viewport.width + Design.Metrics.space16 * 2

        Design.IronShadow {
        }

        Design.IronPlate {
            anchors.fill: parent
            fill: Qt.lighter(Design.Theme.panelIron, 1.1)
            chamfer: Design.Metrics.chamferMedium
        }

        MouseArea {
            id: pointer_guard

            objectName: "formationPanelPointerGuard"
            acceptedButtons: Qt.AllButtons
            anchors.fill: parent
            hoverEnabled: true
            onWheel: function (wheel) {
                wheel.accepted = true;
            }
        }

        Flickable {
            id: viewport

            readonly property real ceiling: formationPanel.max_height > 0 ? Math.max(Design.A11y.scaled(120), formationPanel.max_height - Design.Metrics.space16 * 2) : body.height

            boundsBehavior: Flickable.StopAtBounds
            clip: true
            contentHeight: body.height
            contentWidth: width
            height: Math.min(body.height, ceiling)
            width: formationPanel.content_width
            x: Design.Metrics.space16
            y: Design.Metrics.space16

            ScrollBar.vertical: ScrollBar {
                policy: viewport.contentHeight > viewport.height ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
            }

            Column {
                id: body

                spacing: Design.Metrics.space4
                width: formationPanel.content_width

                Item {
                    height: title.implicitHeight
                    width: parent.width

                    Text {
                        id: title

                        anchors.left: parent.left
                        anchors.right: roster.left
                        anchors.rightMargin: Design.Metrics.space8
                        anchors.verticalCenter: parent.verticalCenter
                        color: Design.Theme.textPrimary
                        elide: Text.ElideRight
                        font.family: Design.Typography.displayFamily
                        font.pixelSize: Design.Typography.bodyLarge
                        font.weight: Design.Typography.bold
                        text: formationPanel.single_unit ? (formationPanel.unit_label.length > 0 ? qsTr("Position %1").arg(formationPanel.unit_label) : qsTr("Position unit")) : qsTr("Army order · %1").arg(formationPanel.options.intent_display_name || formationPanel.intent_label(formationPanel.active_intent))

                        Accessible.role: Accessible.Heading
                        Accessible.name: text
                    }

                    Text {
                        id: roster

                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        width: Math.min(implicitWidth, parent.width * 0.4)
                        elide: Text.ElideRight
                        color: Design.Theme.textSecondary
                        font.family: Design.Typography.family
                        font.pixelSize: Design.Typography.caption
                        text: formationPanel.unit_count > 1 ? qsTr("%1 · %2 units").arg(formationPanel.doctrine_name).arg(formationPanel.unit_count) : formationPanel.doctrine_name
                    }
                }

                // One status line with room for two lines of text, always
                // present: the warning or the ground-fit note change as the
                // cursor moves over terrain, and toggling them made the card
                // grow and shrink every few frames.
                Item {
                    id: statusLine

                    readonly property string message: formationPanel.fit_message()

                    objectName: "formationStatusLine"
                    height: Math.max(statusText.implicitHeight, statusSizer.implicitHeight)
                    width: parent.width

                    Accessible.role: Accessible.StaticText
                    Accessible.name: fitBadge.text + " · " + message

                    Design.IronBadge {
                        id: fitBadge

                        anchors.left: parent.left
                        anchors.verticalCenter: parent.verticalCenter
                        text: formationPanel.fit_label
                        tone: formationPanel.fit_tone
                    }

                    Text {
                        id: statusSizer

                        font.family: Design.Typography.family
                        font.pixelSize: Design.Typography.caption
                        text: "\n"
                        visible: false
                        width: parent.width
                    }

                    Text {
                        id: statusText

                        anchors.left: fitBadge.right
                        anchors.leftMargin: Design.Metrics.space8
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        color: Design.Theme.textPrimary
                        elide: Text.ElideRight
                        font.family: Design.Typography.family
                        font.pixelSize: Design.Typography.caption
                        maximumLineCount: 2
                        text: statusLine.message
                        wrapMode: Text.WordWrap
                    }
                }

                Grid {
                    id: choices

                    readonly property int cellWidth: Math.floor((formationPanel.content_width - columnSpacing * (columns - 1)) / columns)

                    columnSpacing: Design.Metrics.space4
                    columns: 5
                    rowSpacing: Design.Metrics.space4
                    visible: !formationPanel.single_unit
                    width: parent.width

                    Repeater {
                        model: formationPanel.intents

                        Rectangle {
                            id: choice

                            readonly property string blocked_reason: formationPanel.intent_blocked_reason(modelData)
                            readonly property bool available: blocked_reason.length === 0
                            readonly property bool selected: formationPanel.active_intent === modelData

                            function activate() {
                                if (!available) {
                                    Design.UiSound.warning();
                                    return;
                                }
                                Design.UiSound.activate();
                                if (formationPanel.game_ready())
                                    game.placement.set_formation_intent(modelData);
                            }

                            color: Design.Theme.backgroundRaised
                            height: Design.A11y.scaled(70)
                            width: choices.cellWidth

                            Design.IronRowFace {
                                anchors.fill: parent
                                selected: choice.selected
                                hovered: hover.containsMouse
                                pressed: hover.pressed && choice.available
                            }

                            Rectangle {
                                anchors.bottom: parent.bottom
                                color: Design.Theme.accent
                                height: Design.Metrics.borderFocus
                                visible: choice.selected
                                width: parent.width
                            }

                            Design.IronVectorIcon {
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: Design.Metrics.space4
                                iconId: "blocked"
                                width: Design.Metrics.iconSmall
                                height: width
                                visible: !choice.available
                                tint: Design.Theme.textDisabled
                                accent: Design.Theme.textDisabled
                            }

                            Accessible.name: formationPanel.intent_label(modelData)
                            Accessible.description: choice.available ? formationPanel.intent_purpose(modelData) : choice.blocked_reason
                            Accessible.role: Accessible.Button
                            Accessible.checkable: true
                            Accessible.checked: choice.selected
                            Accessible.onPressAction: choice.activate()

                            FormationShape {
                                id: glyph

                                accentTone: choice.available ? Design.Theme.accent : Design.Theme.textDisabled
                                anchors.horizontalCenter: parent.horizontalCenter
                                anchors.top: parent.top
                                anchors.topMargin: Design.Metrics.space8
                                dotSize: Design.A11y.scaled(5)
                                gap: Design.A11y.scaled(2)
                                pattern: formationPanel.intent_shape(modelData)
                                tone: !choice.available ? Design.Theme.textDisabled : choice.selected ? Design.Theme.textPrimary : Design.Theme.textSecondary
                            }

                            Text {
                                anchors.top: glyph.bottom
                                anchors.bottom: parent.bottom
                                anchors.bottomMargin: Design.Metrics.space4
                                anchors.left: parent.left
                                anchors.leftMargin: Design.Metrics.space2
                                anchors.right: parent.right
                                anchors.rightMargin: Design.Metrics.space2
                                color: !choice.available ? Design.Theme.textDisabled : choice.selected ? Design.Theme.textPrimary : Design.Theme.textSecondary
                                elide: Text.ElideRight
                                font.family: Design.Typography.family
                                font.pixelSize: Design.Typography.caption
                                fontSizeMode: Text.HorizontalFit
                                minimumPixelSize: Design.Typography.minimumSize
                                maximumLineCount: 2
                                wrapMode: Text.WordWrap
                                font.weight: choice.selected ? Design.Typography.bold : Design.Typography.regular
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                                text: formationPanel.intent_label(modelData)
                            }

                            Design.IronHotkeyLabel {
                                anchors.left: parent.left
                                anchors.leftMargin: Design.Metrics.space2
                                anchors.top: parent.top
                                anchors.topMargin: Design.Metrics.space2
                                enabled: choice.available
                                text: String((index + 1) % 10)
                                visible: index < 10
                            }

                            MouseArea {
                                id: hover

                                anchors.fill: parent
                                cursorShape: choice.available ? Qt.PointingHandCursor : Qt.ForbiddenCursor
                                hoverEnabled: true

                                onEntered: formationPanel.hovered_intent = modelData
                                onExited: {
                                    if (formationPanel.hovered_intent === modelData)
                                        formationPanel.hovered_intent = "";
                                }
                                onClicked: choice.activate()
                            }
                        }
                    }
                }

                // Every description is laid out at once and only the one
                // described is shown, so the box is as tall as the longest
                // description and hovering another formation never resizes
                // the card (it is anchored to the bottom of the screen, so a
                // resize made the whole panel jump).
                Item {
                    id: purposeBox

                    objectName: "formationPurposeBox"
                    height: Math.max(purposeSizer.height, Design.A11y.scaled(28))
                    visible: !formationPanel.single_unit
                    width: parent.width

                    Item {
                        id: purposeSizer

                        height: childrenRect.height
                        width: parent.width

                        Repeater {
                            model: formationPanel.intents

                            Text {
                                required property var modelData

                                objectName: "formationPurpose_" + modelData
                                readonly property string blocked_reason: formationPanel.intent_blocked_reason(modelData)

                                color: blocked_reason.length > 0 ? Design.Theme.warning : Design.Theme.textSecondary
                                font.family: Design.Typography.family
                                font.pixelSize: Design.Typography.caption
                                opacity: modelData === formationPanel.described_intent ? 1 : 0
                                text: blocked_reason || formationPanel.intent_purpose(modelData)
                                Accessible.ignored: opacity === 0
                                width: purposeSizer.width
                                wrapMode: Text.WordWrap
                            }
                        }
                    }
                }

                Design.IronWell {
                    height: readout.height + Design.Metrics.space8 * 2
                    objectName: "formationReadout"
                    opacity: formationPanel.slot_count > 0 ? 1 : 0.35
                    width: parent.width

                    Row {
                        id: readout

                        readonly property int visibleColumns: formationPanel.single_unit ? 2 : 5
                        readonly property int cellWidth: Math.floor((parent.width - Design.Metrics.space8 * 2 - spacing * (visibleColumns - 1)) / visibleColumns)

                        spacing: Design.Metrics.space4
                        x: Design.Metrics.space8
                        y: Design.Metrics.space8

                        FormationReadoutCell {
                            label: qsTr("Shape")
                            tone: Design.Theme.textPrimary
                            value: qsTr("%1 × %2").arg(formationPanel.ranks).arg(formationPanel.files)
                            visible: !formationPanel.single_unit
                            width: readout.cellWidth
                        }

                        FormationReadoutCell {
                            label: qsTr("Frontage")
                            tone: Design.Theme.textPrimary
                            value: formationPanel.measure(formationPanel.plan_frontage)
                            visible: !formationPanel.single_unit
                            width: readout.cellWidth
                        }

                        FormationReadoutCell {
                            label: qsTr("Depth")
                            tone: Design.Theme.textPrimary
                            value: formationPanel.measure(formationPanel.plan_depth)
                            visible: !formationPanel.single_unit
                            width: readout.cellWidth
                        }

                        FormationReadoutCell {
                            id: facingCell

                            label: formationPanel.facing_explicit ? qsTr("Facing") : qsTr("Facing (auto)")
                            tone: formationPanel.facing_explicit ? Design.Theme.textPrimary : Design.Theme.textSecondary
                            value: formationPanel.heading_text()
                            width: readout.cellWidth
                        }

                        FormationReadoutCell {
                            label: qsTr("Slots fit")
                            tone: formationPanel.fit_tone
                            value: formationPanel.slot_count > 0 ? formationPanel.placed_count + "/" + formationPanel.slot_count : "—"
                            width: readout.cellWidth
                        }
                    }
                }

                Design.IronDivider {
                    width: parent.width
                }

                Text {
                    color: Design.Theme.textSecondary
                    font.family: Design.Typography.family
                    font.pixelSize: Design.Typography.caption
                    lineHeight: 1.25
                    text: formationPanel.gesture_hint()
                    width: parent.width
                    wrapMode: Text.WordWrap
                }

                Design.IronButton {
                    text: formationPanel.advanced_expanded ? qsTr("Hide fine tuning") : qsTr("Fine tuning")
                    visible: !formationPanel.single_unit && !formationPanel.right_drag_gesture
                    width: parent.width

                    onClicked: formationPanel.advanced_expanded = !formationPanel.advanced_expanded
                }

                Column {
                    spacing: Design.Metrics.space4
                    visible: formationPanel.advanced_expanded && !formationPanel.single_unit && !formationPanel.right_drag_gesture
                    width: parent.width

                    FormationOptionRow {
                        hint: qsTr("How wide the deployment spreads before it starts adding ranks behind.")
                        label: qsTr("Frontage")
                        model: [qsTr("Narrow"), qsTr("Balanced"), qsTr("Wide")]
                        selectedIndex: formationPanel.options.frontage_index !== undefined ? formationPanel.options.frontage_index : 1
                        width: parent.width

                        onActivated: function (index) {
                            if (formationPanel.game_ready())
                                game.placement.set_formation_frontage_preset(["narrow", "balanced", "wide"][index]);
                        }
                    }

                    FormationOptionRow {
                        hint: qsTr("Change the depth of the formation where the chosen order allows it.")
                        label: qsTr("Depth")
                        model: [qsTr("Shallow"), qsTr("Balanced"), qsTr("Deep")]
                        selectedIndex: formationPanel.options.depth_index !== undefined ? formationPanel.options.depth_index : 1
                        width: parent.width

                        onActivated: function (index) {
                            if (formationPanel.game_ready())
                                game.placement.set_formation_depth_preset(["shallow", "balanced", "deep"][index]);
                        }
                    }

                    FormationOptionRow {
                        hint: qsTr("Loose spacing leaves wider gaps between units and needs more ground.")
                        label: qsTr("Spacing")
                        model: [qsTr("Tight"), qsTr("Normal"), qsTr("Loose")]
                        selectedIndex: formationPanel.options.spacing_index !== undefined ? formationPanel.options.spacing_index : 1
                        width: parent.width

                        onActivated: function (index) {
                            if (formationPanel.game_ready())
                                game.placement.set_formation_spacing_preset(["tight", "normal", "loose"][index]);
                        }
                    }

                    FormationOptionRow {
                        hint: qsTr("Which wing the cavalry weights. Split puts an equal body on each wing.")
                        label: qsTr("Cavalry wing")
                        model: [qsTr("Balanced"), qsTr("Left"), qsTr("Right"), qsTr("Split")]
                        selectedIndex: formationPanel.options.flank_index !== undefined ? formationPanel.options.flank_index : 0
                        width: parent.width

                        onActivated: function (index) {
                            if (formationPanel.game_ready())
                                game.placement.set_formation_flank_preference(["balanced", "left", "right", "split"][index]);
                        }
                    }

                    FormationOptionRow {
                        hint: qsTr("Place archers and slingers in front of or behind the fighting line.")
                        label: qsTr("Missile troops")
                        model: [qsTr("Doctrine decides"), qsTr("In front"), qsTr("Behind"), qsTr("Skirmish ahead")]
                        selectedIndex: formationPanel.options.ranged_index !== undefined ? formationPanel.options.ranged_index : 0
                        width: parent.width

                        onActivated: function (index) {
                            if (formationPanel.game_ready())
                                game.placement.set_formation_ranged_placement(["automatic", "front", "rear", "skirmish"][index]);
                        }
                    }

                    FormationOptionRow {
                        hint: qsTr("Rows held back from the fighting line to plug gaps.")
                        label: qsTr("Reserve rows")
                        model: [qsTr("Doctrine decides"), qsTr("None"), qsTr("One row"), qsTr("Two rows")]
                        selectedIndex: formationPanel.options.reserve_index !== undefined ? formationPanel.options.reserve_index : 0
                        width: parent.width

                        onActivated: function (index) {
                            if (formationPanel.game_ready())
                                game.placement.set_formation_reserve_rows(index - 1);
                        }
                    }

                    FormationOptionRow {
                        hint: qsTr("How a selection drawn from several factions is arranged.")
                        label: qsTr("Mixed armies")
                        model: [qsTr("By role"), qsTr("Separate contingents"), qsTr("Follow the commander"), qsTr("Follow the majority")]
                        selectedIndex: formationPanel.options.mixed_index !== undefined ? formationPanel.options.mixed_index : 3
                        width: parent.width

                        onActivated: function (index) {
                            if (formationPanel.game_ready())
                                game.placement.set_formation_mixed_policy(["composite_by_role", "separate_contingents", "commander_doctrine", "majority_doctrine"][index]);
                        }
                    }

                    FormationOptionRow {
                        hint: qsTr("Sorting groups the same troop types together. Keeping the order leaves each unit where it already stands in the line.")
                        label: qsTr("Slot order")
                        model: [qsTr("Sort by type"), qsTr("Keep current order")]
                        selectedIndex: formationPanel.options.preserve_index !== undefined ? formationPanel.options.preserve_index : 0
                        width: parent.width

                        onActivated: function (index) {
                            if (formationPanel.game_ready())
                                game.placement.set_formation_preserve_order(index === 1);
                        }
                    }

                    FormationOptionRow {
                        hint: qsTr("Which drill book shapes the deployment. Automatic follows the troops you selected.")
                        label: qsTr("Doctrine")
                        model: formationPanel.doctrine_names
                        selectedIndex: formationPanel.doctrine_index
                        width: parent.width

                        onActivated: function (index) {
                            if (formationPanel.game_ready())
                                game.placement.set_formation_doctrine_override(formationPanel.doctrine_id_at(index));
                        }
                    }

                    Design.IronButton {
                        text: qsTr("Reset to faction default")
                        width: parent.width

                        onClicked: {
                            if (formationPanel.game_ready())
                                game.placement.reset_formation_options();
                        }
                    }
                }
            }
        }
    }
}
