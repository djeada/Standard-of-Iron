import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

// The commander's equipment, opened with the bag key: the two hands on the
// left, the pack in the middle, and on the right everything about the weapon
// picked, with its numbers against the one in hand. Every number comes from
// the simulation through the status map, so what is printed is what fights.
Item {
    id: panel

    // The overlay that hosts the panel: its scaling, colours and key names.
    property var host: null
    property var equipment: ({})
    property bool open: false
    property string selectedKey: ""
    property string feedback: ""
    property color feedbackColor: Design.Theme.parchment

    signal equipRequested(string key)
    signal dropRequested(string key)
    signal closeRequested

    // The HUD polls the status every 100 ms and every poll is a new object.
    // The models below change only when what they show changes, so cards are
    // not rebuilt under the pointer and icons are not repainted for nothing.
    property var hands: []
    property var bag: []
    property string handsSignature: ""
    property string bagSignature: ""
    readonly property int capacity: equipment && equipment.capacity !== undefined ? Number(equipment.capacity) : 0
    readonly property int count: equipment && equipment.count !== undefined ? Number(equipment.count) : 0
    readonly property bool full: equipment && equipment.full === true
    readonly property var selectedItem: find_item(selectedKey)
    readonly property bool narrow: width < s(940)

    readonly property color ordinaryColor: Qt.rgba(0.86, 0.82, 0.72, 1.0)
    readonly property color improvedColor: Qt.rgba(0.38, 0.66, 1.0, 1.0)
    readonly property color rareColor: Qt.rgba(1.0, 0.74, 0.24, 1.0)
    readonly property color plate: Design.Theme.backgroundDeep
    readonly property color bronze: Design.Theme.accent
    readonly property color bronzeBright: Design.Theme.focus
    readonly property color bone: Design.Theme.parchment

    function s(value) {
        return host ? host.scaled(value) : value;
    }

    function fs(rung) {
        return host ? host.fontSize(rung) : rung;
    }

    function alpha(base, a) {
        return Qt.rgba(base.r, base.g, base.b, a);
    }

    function key_for(actionId) {
        return host ? host.key_for(actionId) : "?";
    }

    function tier_color(tier) {
        if (tier === "rare")
            return panel.rareColor;
        if (tier === "improved")
            return panel.improvedColor;
        return panel.ordinaryColor;
    }

    function find_item(key) {
        if (!key || key.length === 0)
            return null;
        for (var i = 0; i < hands.length; ++i) {
            if (hands[i].filled && hands[i].item.key === key)
                return hands[i].item;
        }
        for (var j = 0; j < bag.length; ++j) {
            if (bag[j].key === key)
                return bag[j];
        }
        return null;
    }

    function first_selection() {
        for (var j = 0; j < bag.length; ++j) {
            if (bag[j].is_new === true)
                return bag[j].key;
        }
        for (var i = 0; i < hands.length; ++i) {
            if (hands[i].filled)
                return hands[i].item.key;
        }
        return bag.length > 0 ? bag[0].key : "";
    }

    function select(key) {
        if (panel.selectedKey !== key)
            Design.UiSound.hover();
        panel.selectedKey = key;
        panel.feedback = "";
    }

    function try_equip(item) {
        if (!item)
            return;
        if (item.equipped === true) {
            panel.show_feedback(qsTr("Already in hand."), Design.Theme.textSecondary);
            return;
        }
        if (item.can_wield !== true) {
            Design.UiSound.warning();
            panel.show_feedback(String(item.refusal), Design.Theme.warning);
            return;
        }
        Design.UiSound.activate();
        panel.equipRequested(item.key);
        panel.show_feedback(qsTr("Now in hand: %1").arg(item.name), Design.Theme.success);
    }

    function try_drop(item) {
        if (!item || item.equipped === true)
            return;
        Design.UiSound.activate();
        panel.dropRequested(item.key);
        panel.show_feedback(qsTr("Left on the ground: %1").arg(item.name), Design.Theme.textSecondary);
        panel.selectedKey = "";
    }

    // Keyboard: the arrows (or the movement keys) walk the selection over
    // the hand slots and the pack grid, as the eye reads them.
    function navigate(dx, dy) {
        var filledHands = [];
        for (var i = 0; i < hands.length; ++i) {
            if (hands[i].filled)
                filledHands.push(hands[i].item.key);
        }
        var columns = packGrid.columns;
        var handIndex = filledHands.indexOf(selectedKey);
        var bagIndex = -1;
        for (var j = 0; j < bag.length; ++j) {
            if (bag[j].key === selectedKey)
                bagIndex = j;
        }
        var next = "";
        if (handIndex < 0 && bagIndex < 0) {
            next = first_selection();
        } else if (handIndex >= 0) {
            if (dy !== 0 && handIndex + dy >= 0 && handIndex + dy < filledHands.length)
                next = filledHands[handIndex + dy];
            else if (dx > 0 && bag.length > 0)
                next = bag[Math.min(bag.length - 1, handIndex * columns)].key;
        } else {
            var column = bagIndex % columns;
            if (dx < 0 && column === 0 && filledHands.length > 0)
                next = filledHands[Math.min(filledHands.length - 1, Math.floor(bagIndex / columns))];
            else if (dx < 0 && column > 0)
                next = bag[bagIndex - 1].key;
            else if (dx > 0 && column < columns - 1 && bagIndex + 1 < bag.length)
                next = bag[bagIndex + 1].key;
            else if (dy !== 0 && bagIndex + dy * columns >= 0 && bagIndex + dy * columns < bag.length)
                next = bag[bagIndex + dy * columns].key;
        }
        if (next.length === 0)
            return false;
        select(next);
        for (var k = 0; k < bag.length; ++k) {
            if (bag[k].key === next)
                packGrid.positionViewAtIndex(k, GridView.Contain);
        }
        return true;
    }

    function equip_selected() {
        try_equip(selectedItem);
    }

    function drop_selected() {
        try_drop(selectedItem);
    }

    function show_feedback(text, color) {
        panel.feedback = text;
        panel.feedbackColor = color;
        feedbackTimer.restart();
    }

    onOpenChanged: {
        if (open && find_item(selectedKey) === null)
            selectedKey = first_selection();
        if (!open)
            feedback = "";
    }
    function refresh_models() {
        var nextHands = equipment && equipment.slots ? equipment.slots : [];
        var nextBag = equipment && equipment.bag ? equipment.bag : [];
        var handsKey = JSON.stringify(nextHands);
        if (handsKey !== panel.handsSignature) {
            panel.handsSignature = handsKey;
            panel.hands = nextHands;
        }
        var bagKey = JSON.stringify(nextBag);
        if (bagKey !== panel.bagSignature) {
            panel.bagSignature = bagKey;
            panel.bag = nextBag;
        }
    }

    onEquipmentChanged: {
        refresh_models();
        if (open && find_item(selectedKey) === null)
            selectedKey = first_selection();
    }
    Component.onCompleted: refresh_models()

    opacity: open ? 1.0 : 0.0
    visible: opacity > 0.0
    scale: open ? 1.0 : 0.97

    Behavior on opacity  {
        NumberAnimation {
            duration: Design.Motion.fast
        }
    }
    Behavior on scale  {
        NumberAnimation {
            duration: Design.Motion.fast
            easing.type: Easing.OutCubic
        }
    }

    Timer {
        id: feedbackTimer
        interval: 2600
        onTriggered: panel.feedback = ""
    }

    // Swallows clicks so nothing behind the panel is ordered about.
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        hoverEnabled: true
        cursorShape: Qt.ArrowCursor
        onWheel: function (wheel) {
            wheel.accepted = true;
        }
    }

    Rectangle {
        id: frame
        anchors.fill: parent
        radius: s(6)
        color: alpha(panel.plate, 0.94)
        border.width: Math.max(1, s(2))
        border.color: alpha(panel.bronze, 0.75)

        gradient: Gradient {
            GradientStop {
                position: 0.0
                color: Qt.rgba(0.11, 0.09, 0.07, 0.96)
            }
            GradientStop {
                position: 1.0
                color: Qt.rgba(0.05, 0.045, 0.04, 0.96)
            }
        }
    }

    Rectangle {
        anchors.fill: frame
        anchors.margins: s(5)
        radius: s(4)
        color: "transparent"
        border.width: 1
        border.color: alpha(panel.bronze, 0.22)
    }

    // Header: title, pack count, close hint.
    Item {
        id: header
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: s(18)
        height: s(40)

        Text {
            id: title
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            text: qsTr("EQUIPMENT")
            color: panel.bronzeBright
            font.family: Design.Typography.titleFamily
            font.pixelSize: panel.fs(Design.Typography.heading)
            font.weight: Design.Typography.bold
            font.letterSpacing: Design.Typography.trackingTitle
            font.capitalization: Font.AllUppercase
            font.hintingPreference: Design.Typography.titleHinting
            font.kerning: true
        }

        Rectangle {
            objectName: "rpgEquipmentCapacity"
            anchors.left: title.right
            anchors.leftMargin: s(18)
            anchors.verticalCenter: parent.verticalCenter
            height: s(26)
            width: capacityLabel.implicitWidth + s(20)
            radius: height / 2
            color: panel.full ? alpha(Design.Theme.warning, 0.18) : alpha(panel.bronze, 0.12)
            border.width: 1
            border.color: panel.full ? Design.Theme.warning : alpha(panel.bronze, 0.5)

            Text {
                id: capacityLabel
                anchors.centerIn: parent
                text: panel.full ? qsTr("Pack full %1 / %2").arg(panel.count).arg(panel.capacity) : qsTr("Pack %1 / %2").arg(panel.count).arg(panel.capacity)
                color: panel.full ? Design.Theme.warning : panel.bone
                font.family: Design.Typography.family
                font.pixelSize: panel.fs(Design.Typography.caption)
                font.weight: Design.Typography.bold
            }
        }

        Text {
            anchors.right: closeButton.left
            anchors.rightMargin: s(12)
            anchors.verticalCenter: parent.verticalCenter
            text: qsTr("[%1] close").arg(panel.key_for("commander.equipment_bag"))
            color: alpha(panel.bone, 0.6)
            font.family: Design.Typography.family
            font.pixelSize: panel.fs(Design.Typography.caption)
        }

        Rectangle {
            id: closeButton
            objectName: "rpgEquipmentClose"
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            width: s(30)
            height: s(30)
            radius: s(4)
            color: closeArea.containsMouse ? alpha(panel.bronze, 0.3) : "transparent"
            border.width: 1
            border.color: alpha(panel.bronze, 0.6)

            Text {
                anchors.centerIn: parent
                text: "✕"
                color: panel.bone
                font.pixelSize: panel.fs(Design.Typography.label)
            }

            MouseArea {
                id: closeArea
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: panel.closeRequested()
            }
        }
    }

    Rectangle {
        id: headerRule
        anchors.top: header.bottom
        anchors.topMargin: s(10)
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: s(18)
        anchors.rightMargin: s(18)
        height: 1
        color: alpha(panel.bronze, 0.4)
    }

    // ── Hands ────────────────────────────────────────────────────────────
    Column {
        id: handsColumn
        objectName: "rpgEquipmentHands"
        anchors.left: parent.left
        anchors.leftMargin: s(18)
        anchors.top: headerRule.bottom
        anchors.topMargin: s(14)
        width: panel.narrow ? s(210) : s(250)
        spacing: s(12)

        Text {
            text: qsTr("IN HAND")
            color: alpha(panel.bone, 0.7)
            font.family: Design.Typography.family
            font.pixelSize: panel.fs(Design.Typography.eyebrow)
            font.weight: Design.Typography.bold
            font.letterSpacing: Design.Typography.trackingEyebrow
        }

        Repeater {
            model: panel.hands

            Rectangle {
                id: handCard
                objectName: "rpgEquipmentHand_" + modelData.slot
                readonly property var item: modelData.filled ? modelData.item : null
                readonly property bool selected: item !== null && item.key === panel.selectedKey
                readonly property color tierColor: item !== null ? panel.tier_color(item.tier) : alpha(panel.bone, 0.3)

                width: handsColumn.width
                height: s(150)
                radius: s(5)
                color: selected ? alpha(tierColor, 0.16) : (handArea.containsMouse ? alpha(panel.bone, 0.06) : alpha(panel.bone, 0.03))
                border.width: selected ? Math.max(2, s(2)) : 1
                border.color: item !== null ? alpha(tierColor, selected ? 1.0 : 0.65) : alpha(panel.bone, 0.18)

                // A glow behind enchanted steel.
                Rectangle {
                    visible: handCard.item !== null && String(handCard.item.magic_color).length > 0
                    anchors.centerIn: handIcon
                    width: handIcon.width * 0.8
                    height: width
                    radius: width / 2
                    color: visible ? alpha(Qt.color(handCard.item.magic_color), 0.12 + 0.06 * (host ? host.slowPulse : 0)) : "transparent"
                }

                WeaponIcon {
                    id: handIcon
                    anchors.left: parent.left
                    anchors.leftMargin: s(8)
                    anchors.verticalCenter: parent.verticalCenter
                    width: s(118)
                    height: s(118)
                    icon: handCard.item !== null ? handCard.item.icon : ({
                            "kind": modelData.slot === "ranged" ? "bow" : "sword"
                        })
                    dimmed: handCard.item === null
                }

                Column {
                    anchors.left: handIcon.right
                    anchors.leftMargin: s(6)
                    anchors.right: parent.right
                    anchors.rightMargin: s(10)
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: s(4)

                    Text {
                        text: String(modelData.slot_label).toUpperCase()
                        color: alpha(panel.bone, 0.55)
                        font.family: Design.Typography.family
                        font.pixelSize: panel.fs(Design.Typography.eyebrow)
                        font.weight: Design.Typography.bold
                        font.letterSpacing: Design.Typography.trackingEyebrow
                    }

                    Text {
                        width: parent.width
                        text: handCard.item !== null ? handCard.item.name : (modelData.usable ? qsTr("Empty") : qsTr("Not carried"))
                        color: handCard.item !== null ? panel.bone : alpha(panel.bone, 0.45)
                        wrapMode: Text.WordWrap
                        maximumLineCount: 3
                        elide: Text.ElideRight
                        font.family: Design.Typography.family
                        font.pixelSize: panel.fs(Design.Typography.label)
                        font.weight: Design.Typography.bold
                    }

                    Text {
                        visible: handCard.item !== null
                        text: handCard.item !== null ? handCard.item.tier_label + (String(handCard.item.magic_label).length > 0 ? " · " + handCard.item.magic_label : "") : ""
                        color: handCard.tierColor
                        font.family: Design.Typography.family
                        font.pixelSize: panel.fs(Design.Typography.caption)
                        font.weight: Design.Typography.bold
                    }

                    Text {
                        visible: handCard.item === null && !modelData.usable
                        width: parent.width
                        wrapMode: Text.WordWrap
                        text: qsTr("This commander fights without a bow.")
                        color: alpha(panel.bone, 0.45)
                        font.family: Design.Typography.family
                        font.pixelSize: panel.fs(Design.Typography.caption)
                    }
                }

                MouseArea {
                    id: handArea
                    anchors.fill: parent
                    hoverEnabled: true
                    enabled: handCard.item !== null
                    cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                    onClicked: panel.select(handCard.item.key)
                }
            }
        }

        Text {
            width: handsColumn.width
            wrapMode: Text.WordWrap
            text: qsTr("A commander always holds a weapon: taking one from the pack puts the one in hand in its place.")
            color: alpha(panel.bone, 0.45)
            font.family: Design.Typography.family
            font.pixelSize: panel.fs(Design.Typography.caption)
        }
    }

    // ── Details ──────────────────────────────────────────────────────────
    Rectangle {
        id: details
        objectName: "rpgEquipmentDetails"
        readonly property var item: panel.selectedItem
        readonly property color tierColor: item !== null ? panel.tier_color(item.tier) : panel.bronze

        anchors.right: parent.right
        anchors.rightMargin: s(18)
        anchors.top: headerRule.bottom
        anchors.topMargin: s(14)
        anchors.bottom: footer.top
        anchors.bottomMargin: s(10)
        width: panel.narrow ? s(300) : s(370)
        radius: s(5)
        color: alpha(panel.bone, 0.035)
        border.width: 1
        border.color: alpha(tierColor, 0.55)

        Text {
            visible: details.item === null
            anchors.centerIn: parent
            width: parent.width - s(40)
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: qsTr("Pick a weapon to see what it does.")
            color: alpha(panel.bone, 0.5)
            font.family: Design.Typography.family
            font.pixelSize: panel.fs(Design.Typography.body)
        }

        Flickable {
            id: detailScroll
            visible: details.item !== null
            anchors.fill: parent
            anchors.margins: s(14)
            anchors.bottomMargin: actions.height + s(22)
            contentHeight: detailColumn.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds

            Column {
                id: detailColumn
                width: detailScroll.width
                spacing: s(8)

                Item {
                    width: parent.width
                    height: s(92)

                    Rectangle {
                        anchors.centerIn: bigIcon
                        width: bigIcon.width * 0.9
                        height: width
                        radius: width / 2
                        color: "transparent"
                        border.width: s(2)
                        border.color: alpha(details.tierColor, 0.25)
                    }

                    Rectangle {
                        visible: details.item !== null && String(details.item.magic_color).length > 0
                        anchors.centerIn: bigIcon
                        width: bigIcon.width * 0.75
                        height: width
                        radius: width / 2
                        color: visible ? alpha(Qt.color(details.item.magic_color), 0.10 + 0.08 * (host ? host.slowPulse : 0)) : "transparent"
                    }

                    WeaponIcon {
                        id: bigIcon
                        objectName: "rpgEquipmentDetailIcon"
                        anchors.centerIn: parent
                        width: s(92)
                        height: s(92)
                        icon: details.item !== null ? details.item.icon : ({})
                        dimmed: details.item !== null && details.item.can_wield !== true
                    }
                }

                Text {
                    objectName: "rpgEquipmentDetailName"
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    maximumLineCount: 3
                    elide: Text.ElideRight
                    text: details.item !== null ? details.item.name : ""
                    color: panel.bone
                    font.family: Design.Typography.titleFamily
                    font.pixelSize: panel.fs(Design.Typography.subheading)
                    font.weight: Design.Typography.bold
                    font.capitalization: Font.AllUppercase
                    font.hintingPreference: Design.Typography.titleHinting
                    font.kerning: true
                }

                Flow {
                    width: parent.width
                    spacing: s(6)
                    layoutDirection: Qt.LeftToRight

                    Repeater {
                        model: details.item === null ? [] : [{
                                "text": details.item.tier_label,
                                "color": details.tierColor
                            }, {
                                "text": details.item.family_label,
                                "color": panel.bone
                            }].concat(String(details.item.magic_label).length > 0 ? [{
                                    "text": details.item.magic_label,
                                    "color": Qt.color(details.item.magic_color)
                                }] : []).concat([{
                                    "text": details.item.equipped ? qsTr("In hand") : qsTr("In pack"),
                                    "color": details.item.equipped ? panel.bronzeBright : alpha(panel.bone, 0.7)
                                }])

                        Rectangle {
                            height: s(22)
                            width: chipLabel.implicitWidth + s(16)
                            radius: s(3)
                            color: alpha(modelData.color, 0.14)
                            border.width: 1
                            border.color: alpha(modelData.color, 0.7)

                            Text {
                                id: chipLabel
                                anchors.centerIn: parent
                                text: String(modelData.text).toUpperCase()
                                color: modelData.color
                                font.family: Design.Typography.family
                                font.pixelSize: panel.fs(Design.Typography.eyebrow)
                                font.weight: Design.Typography.bold
                                font.letterSpacing: Design.Typography.trackingWide
                            }
                        }
                    }
                }

                Text {
                    objectName: "rpgEquipmentMastery"
                    visible: text.length > 0
                    width: parent.width
                    wrapMode: Text.WordWrap
                    text: details.item !== null && details.item.mastery ? details.item.mastery : ""
                    color: details.item !== null && details.item.favoured === true ? Design.Theme.success : alpha(panel.bone, 0.68)
                    font.family: Design.Typography.family
                    font.pixelSize: panel.fs(Design.Typography.caption)
                    font.weight: Design.Typography.bold
                }

                Text {
                    visible: details.item !== null && details.item.compared === true
                    width: parent.width
                    text: qsTr("Compared with the weapon in hand")
                    color: alpha(panel.bone, 0.5)
                    font.family: Design.Typography.family
                    font.pixelSize: panel.fs(Design.Typography.caption)
                    font.italic: true
                }

                Repeater {
                    objectName: "rpgEquipmentStats"
                    model: details.item !== null ? details.item.stats : []

                    Item {
                        objectName: "rpgEquipmentStat_" + modelData.key
                        width: detailColumn.width
                        height: s(31)

                        Text {
                            id: statLabel
                            anchors.left: parent.left
                            anchors.top: parent.top
                            text: modelData.label
                            color: alpha(panel.bone, 0.78)
                            font.family: Design.Typography.family
                            font.pixelSize: panel.fs(Design.Typography.caption)
                        }

                        Text {
                            id: statDelta
                            anchors.right: parent.right
                            anchors.top: parent.top
                            visible: String(modelData.delta).length > 0
                            text: (modelData.trend > 0 ? "▲ " : (modelData.trend < 0 ? "▼ " : "")) + modelData.delta
                            color: modelData.trend > 0 ? Design.Theme.success : (modelData.trend < 0 ? Design.Theme.danger : alpha(panel.bone, 0.6))
                            font.family: Design.Typography.family
                            font.pixelSize: panel.fs(Design.Typography.caption)
                            font.weight: Design.Typography.bold
                        }

                        Text {
                            anchors.right: statDelta.visible ? statDelta.left : parent.right
                            anchors.rightMargin: statDelta.visible ? s(8) : 0
                            anchors.top: parent.top
                            text: modelData.value
                            color: panel.bone
                            font.family: Design.Typography.family
                            font.pixelSize: panel.fs(Design.Typography.label)
                            font.weight: Design.Typography.bold
                        }

                        Rectangle {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.bottom: parent.bottom
                            anchors.bottomMargin: s(3)
                            height: s(5)
                            radius: height / 2
                            color: alpha(panel.bone, 0.1)

                            Rectangle {
                                width: parent.width * Math.max(0.04, Math.min(1.0, Number(modelData.bar)))
                                height: parent.height
                                radius: parent.radius
                                color: modelData.trend > 0 ? Design.Theme.success : (modelData.trend < 0 ? Design.Theme.danger : details.tierColor)
                                opacity: 0.85

                                Behavior on width  {
                                    NumberAnimation {
                                        duration: Design.Motion.fast
                                    }
                                }
                            }
                        }
                    }
                }

                Rectangle {
                    visible: details.item !== null && String(details.item.magic_text).length > 0
                    width: parent.width
                    height: magicText.implicitHeight + s(16)
                    radius: s(4)
                    color: visible ? alpha(Qt.color(details.item.magic_color), 0.10) : "transparent"
                    border.width: 1
                    border.color: visible ? alpha(Qt.color(details.item.magic_color), 0.6) : "transparent"

                    Text {
                        id: magicText
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.margins: s(8)
                        wrapMode: Text.WordWrap
                        text: details.item !== null ? details.item.magic_text : ""
                        color: details.item !== null && String(details.item.magic_color).length > 0 ? Qt.lighter(Qt.color(details.item.magic_color), 1.25) : panel.bone
                        font.family: Design.Typography.family
                        font.pixelSize: panel.fs(Design.Typography.caption)
                        font.weight: Design.Typography.bold
                    }
                }

                Text {
                    width: parent.width
                    wrapMode: Text.WordWrap
                    text: details.item !== null ? details.item.description : ""
                    visible: text.length > 0
                    color: alpha(panel.bone, 0.68)
                    font.family: Design.Typography.displayFamily
                    font.pixelSize: panel.fs(Design.Typography.caption)
                    font.italic: true
                }

                Text {
                    objectName: "rpgEquipmentRefusal"
                    visible: details.item !== null && details.item.can_wield !== true
                    width: parent.width
                    wrapMode: Text.WordWrap
                    text: details.item !== null ? details.item.refusal : ""
                    color: Design.Theme.warning
                    font.family: Design.Typography.family
                    font.pixelSize: panel.fs(Design.Typography.caption)
                    font.weight: Design.Typography.bold
                }
            }
        }

        // More below: the last lines fade out and a thin bar shows where the
        // view sits, so a long weapon's text is not mistaken for cut off.
        Rectangle {
            visible: detailScroll.visible && detailScroll.contentY + detailScroll.height < detailScroll.contentHeight - 2
            anchors.left: detailScroll.left
            anchors.right: detailScroll.right
            anchors.bottom: detailScroll.bottom
            height: s(28)
            gradient: Gradient {
                GradientStop {
                    position: 0.0
                    color: "transparent"
                }
                GradientStop {
                    position: 1.0
                    color: Qt.rgba(panel.plate.r, panel.plate.g, panel.plate.b, 0.92)
                }
            }
        }

        Rectangle {
            objectName: "rpgEquipmentDetailScrollbar"
            visible: detailScroll.visible && detailScroll.contentHeight > detailScroll.height + 2
            x: detailScroll.x + detailScroll.width + s(5)
            y: detailScroll.y + detailScroll.visibleArea.yPosition * detailScroll.height
            width: s(3)
            height: Math.max(s(18), detailScroll.visibleArea.heightRatio * detailScroll.height)
            radius: width / 2
            color: alpha(details.tierColor, 0.6)
        }

        Row {
            id: actions
            visible: details.item !== null
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: s(14)
            height: s(40)
            spacing: s(10)

            Rectangle {
                id: equipButton
                objectName: "rpgEquipmentEquip"
                readonly property bool blocked: details.item === null || details.item.equipped === true || details.item.can_wield !== true
                width: details.item !== null && details.item.equipped !== true ? (actions.width - s(10)) * 0.62 : actions.width
                height: parent.height
                radius: s(4)
                color: blocked ? alpha(panel.bone, 0.06) : (equipArea.pressed ? Qt.darker(panel.bronze, 1.2) : (equipArea.containsMouse ? Qt.lighter(panel.bronze, 1.15) : panel.bronze))
                border.width: 1
                border.color: blocked ? alpha(panel.bone, 0.2) : panel.bronzeBright

                Text {
                    anchors.centerIn: parent
                    text: details.item !== null && details.item.equipped === true ? qsTr("IN HAND") : qsTr("EQUIP")
                    color: equipButton.blocked ? alpha(panel.bone, 0.45) : Design.Theme.backgroundDeep
                    font.family: Design.Typography.family
                    font.pixelSize: panel.fs(Design.Typography.label)
                    font.weight: Design.Typography.bold
                    font.letterSpacing: Design.Typography.trackingWide
                }

                MouseArea {
                    id: equipArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: equipButton.blocked ? Qt.ForbiddenCursor : Qt.PointingHandCursor
                    onClicked: panel.try_equip(details.item)
                }
            }

            Rectangle {
                id: dropButton
                objectName: "rpgEquipmentDrop"
                visible: details.item !== null && details.item.equipped !== true
                width: (actions.width - s(10)) * 0.38
                height: parent.height
                radius: s(4)
                color: dropArea.containsMouse ? alpha(Design.Theme.danger, 0.22) : "transparent"
                border.width: 1
                border.color: alpha(Design.Theme.danger, 0.7)

                Text {
                    anchors.centerIn: parent
                    text: qsTr("DROP")
                    color: Qt.lighter(Design.Theme.danger, 1.3)
                    font.family: Design.Typography.family
                    font.pixelSize: panel.fs(Design.Typography.label)
                    font.weight: Design.Typography.bold
                    font.letterSpacing: Design.Typography.trackingWide
                }

                MouseArea {
                    id: dropArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: panel.try_drop(details.item)
                }
            }
        }
    }

    // ── Pack ─────────────────────────────────────────────────────────────
    Item {
        id: packArea
        anchors.left: handsColumn.right
        anchors.leftMargin: s(16)
        anchors.right: details.left
        anchors.rightMargin: s(16)
        anchors.top: headerRule.bottom
        anchors.topMargin: s(14)
        anchors.bottom: footer.top
        anchors.bottomMargin: s(10)

        Text {
            id: packTitle
            text: qsTr("PACK")
            color: alpha(panel.bone, 0.7)
            font.family: Design.Typography.family
            font.pixelSize: panel.fs(Design.Typography.eyebrow)
            font.weight: Design.Typography.bold
            font.letterSpacing: Design.Typography.trackingEyebrow
        }

        GridView {
            id: packGrid
            objectName: "rpgEquipmentPack"
            anchors.top: packTitle.bottom
            anchors.topMargin: s(8)
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            readonly property int columns: Math.max(1, Math.floor(width / s(128)))
            cellWidth: Math.floor(width / columns)
            cellHeight: s(156)
            model: Math.max(panel.capacity, panel.bag.length)

            delegate: Item {
                width: packGrid.cellWidth
                height: packGrid.cellHeight
                readonly property var item: index < panel.bag.length ? panel.bag[index] : null

                Rectangle {
                    id: card
                    objectName: item !== null ? "rpgEquipmentCard_" + index : "rpgEquipmentEmpty_" + index
                    readonly property bool selected: parent.item !== null && parent.item.key === panel.selectedKey
                    readonly property color tierColor: parent.item !== null ? panel.tier_color(parent.item.tier) : alpha(panel.bone, 0.2)

                    anchors.fill: parent
                    anchors.margins: s(4)
                    radius: s(5)
                    color: parent.item === null ? alpha(panel.bone, 0.02) : (selected ? alpha(tierColor, 0.18) : (cardArea.containsMouse ? alpha(panel.bone, 0.08) : alpha(panel.bone, 0.04)))
                    border.width: selected ? Math.max(2, s(2)) : 1
                    border.color: parent.item === null ? alpha(panel.bone, 0.1) : alpha(tierColor, selected ? 1.0 : (cardArea.containsMouse ? 0.85 : 0.55))

                    // Tier band across the top.
                    Rectangle {
                        visible: parent.parent.item !== null
                        anchors.top: parent.top
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.margins: 1
                        height: s(4)
                        radius: s(2)
                        color: card.tierColor
                        opacity: 0.85
                    }

                    Rectangle {
                        visible: card.parent.item !== null && String(card.parent.item.magic_color).length > 0
                        anchors.centerIn: cardIcon
                        width: cardIcon.width * 0.78
                        height: width
                        radius: width / 2
                        color: visible ? alpha(Qt.color(card.parent.item.magic_color), 0.12 + 0.06 * (host ? host.slowPulse : 0)) : "transparent"
                    }

                    WeaponIcon {
                        id: cardIcon
                        visible: card.parent.item !== null
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.top: parent.top
                        anchors.topMargin: s(8)
                        width: Math.min(parent.width - s(16), s(86))
                        height: width
                        icon: card.parent.item !== null ? card.parent.item.icon : ({})
                        dimmed: card.parent.item !== null && card.parent.item.can_wield !== true
                    }

                    Text {
                        visible: card.parent.item !== null
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        anchors.margins: s(6)
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                        maximumLineCount: 2
                        elide: Text.ElideRight
                        text: card.parent.item !== null ? card.parent.item.name : ""
                        color: card.parent.item !== null && card.parent.item.can_wield === true ? panel.bone : alpha(panel.bone, 0.55)
                        font.family: Design.Typography.family
                        font.pixelSize: panel.fs(Design.Typography.eyebrow)
                        font.weight: Design.Typography.bold
                    }

                    // New since the pack was last opened.
                    Rectangle {
                        objectName: "rpgEquipmentNewBadge"
                        visible: card.parent.item !== null && card.parent.item.is_new === true
                        anchors.top: parent.top
                        anchors.right: parent.right
                        anchors.margins: s(6)
                        height: s(18)
                        width: newLabel.implicitWidth + s(10)
                        radius: height / 2
                        color: panel.bronzeBright
                        opacity: 0.75 + 0.25 * (host ? host.slowPulse : 1)

                        Text {
                            id: newLabel
                            anchors.centerIn: parent
                            text: qsTr("NEW")
                            color: Design.Theme.backgroundDeep
                            font.family: Design.Typography.family
                            font.pixelSize: Math.max(Design.Typography.minimumSize, panel.fs(Design.Typography.eyebrow) - 1)
                            font.weight: Design.Typography.bold
                        }
                    }

                    // The magic's colour as a gem in the corner.
                    Rectangle {
                        visible: card.parent.item !== null && String(card.parent.item.magic_color).length > 0
                        anchors.top: parent.top
                        anchors.left: parent.left
                        anchors.margins: s(8)
                        width: s(12)
                        height: s(12)
                        rotation: 45
                        color: visible ? Qt.color(card.parent.item.magic_color) : "transparent"
                        border.width: 1
                        border.color: Qt.rgba(1, 1, 1, 0.6)
                    }

                    Text {
                        visible: card.parent.item !== null && card.parent.item.can_wield !== true
                        anchors.top: parent.top
                        anchors.left: parent.left
                        anchors.margins: s(6)
                        anchors.topMargin: s(24)
                        text: "⊘"
                        color: Design.Theme.warning
                        font.pixelSize: panel.fs(Design.Typography.label)
                    }

                    MouseArea {
                        id: cardArea
                        anchors.fill: parent
                        hoverEnabled: true
                        enabled: card.parent.item !== null
                        cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        onClicked: function (mouse) {
                            if (mouse.button === Qt.RightButton)
                                panel.try_drop(card.parent.item);
                            else
                                panel.select(card.parent.item.key);
                        }
                        onDoubleClicked: function (mouse) {
                            if (mouse.button !== Qt.LeftButton)
                                return;
                            panel.select(card.parent.item.key);
                            panel.try_equip(card.parent.item);
                        }
                    }

                    Rectangle {
                        objectName: "rpgEquipmentCardDrop"
                        visible: card.parent.item !== null && (card.selected || cardArea.containsMouse || cardDropArea.containsMouse)
                        anchors.top: parent.top
                        anchors.right: parent.right
                        anchors.margins: s(6)
                        anchors.topMargin: s(28)
                        width: s(22)
                        height: s(22)
                        radius: s(4)
                        color: cardDropArea.containsMouse ? alpha(Design.Theme.danger, 0.55) : alpha(Design.Theme.backgroundDeep, 0.8)
                        border.width: 1
                        border.color: alpha(Design.Theme.danger, 0.8)

                        Text {
                            anchors.centerIn: parent
                            text: "✕"
                            color: panel.bone
                            font.pixelSize: panel.fs(Design.Typography.caption)
                            font.weight: Design.Typography.bold
                        }

                        MouseArea {
                            id: cardDropArea
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: panel.try_drop(card.parent.item)
                        }
                    }
                }
            }
        }

        Text {
            objectName: "rpgEquipmentEmptyPack"
            visible: panel.bag.length === 0
            anchors.centerIn: packGrid
            width: packGrid.width * 0.8
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: qsTr("The pack is empty. Fallen commanders leave their weapons where they fall, and broken shrines give up what they guarded.")
            color: alpha(panel.bone, 0.6)
            font.family: Design.Typography.family
            font.pixelSize: panel.fs(Design.Typography.body)
            style: Text.Outline
            styleColor: alpha(panel.plate, 0.8)
        }
    }

    // ── Footer ───────────────────────────────────────────────────────────
    Item {
        id: footer
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: s(18)
        anchors.topMargin: 0
        height: s(24)

        Text {
            objectName: "rpgEquipmentFeedback"
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width * 0.38
            elide: Text.ElideRight
            text: panel.feedback
            color: panel.feedbackColor
            font.family: Design.Typography.family
            font.pixelSize: panel.fs(Design.Typography.caption)
            font.weight: Design.Typography.bold
        }

        Text {
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width * 0.6
            horizontalAlignment: Text.AlignRight
            wrapMode: Text.WordWrap
            maximumLineCount: 2
            elide: Text.ElideRight
            text: qsTr("Enter equips · Del, right-click or ✕ drops · [%1] picks up from the ground").arg(panel.key_for("commander.take_weapon"))
            color: alpha(panel.bone, 0.5)
            font.family: Design.Typography.family
            font.pixelSize: panel.fs(Design.Typography.caption)
        }
    }
}
