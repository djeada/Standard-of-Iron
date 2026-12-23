import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

// Keep each page's selection by id. A refreshed stock list must never put a
// different weapon under the player's Enter key.
Item {
    id: page

    required property var bagPanel
    readonly property var progress: bagPanel.progress
    readonly property var market: bagPanel.market
    readonly property bool trading: bagPanel.tab === 2
    // Keep comparisons and prices in view together on short screens.
    readonly property bool compact: trading && height < bagPanel.s(400)
    readonly property var entries: bagPanel.tab === 0 ? [] : trading ? (market.in_reach && market.offers ? market.offers : []) : (progress.skills || [])
    property string skillId: ""
    property string offerId: ""
    readonly property string selectedId: trading ? offerId : skillId
    readonly property int selection: entries.findIndex(entry => entry.id === selectedId)

    onEntriesChanged: {
        // Asked of the page itself: selectedId still names the page before a switch.
        if (entries.length && !(trading ? offerId : skillId))
            select(0);
    }

    function select(index) {
        if (trading)
            offerId = entries[index].id;
        else
            skillId = entries[index].id;
    }

    function navigate(dx, dy) {
        if (!entries.length)
            return false;
        var index = selection < 0 ? 0 : selection + dx + dy * 3;
        if (index < 0 || index >= entries.length || (dx && selection >= 0 && Math.floor(selection / 3) !== Math.floor(index / 3)))
            return false;
        select(index);
        return true;
    }

    // The weapon on offer that he has already, in hand or in the pack.
    function own_weapon(entry) {
        return trading ? bagPanel.carried.find(item => item.id === entry.id) || null : null;
    }

    // Whether the card's button does something now: buys, teaches, or puts the
    // weapon bought here in his hand.
    function offers_action(entry) {
        var weapon = own_weapon(entry);
        return weapon ? !weapon.equipped : entry.available === true;
    }

    function activate() {
        var entry = entries[selection];
        if (!entry || !bagPanel.open)
            return;
        if (!offers_action(entry))
            bagPanel.refuse(action_text(entry));
        else if (!trading)
            learn(entry);
        else if (own_weapon(entry))
            bagPanel.try_equip(own_weapon(entry));
        else
            buy(entry);
    }

    function learn(entry) {
        bagPanel.expect(status => {
                if (!status.progress.skills.some(skill => skill.id === entry.id && skill.learned))
                    return "";
                Design.UiSound.confirm();
                return qsTr("Learned · %1").arg(entry.name);
            });
        bagPanel.learnRequested(entry.id);
    }

    // The purse is the proof of a sale: wares are used at the counter and
    // leave nothing in the pack.
    function buy(entry) {
        var purse = market.gold;
        bagPanel.expect(status => {
                if (!(status.market.gold < purse))
                    return "";
                var weapon = own_weapon(entry);
                if (weapon)
                    bagPanel.selectedKey = weapon.key;
                return qsTr("Bought · %1").arg(entry.name);
            });
        bagPanel.buyRequested(entry.id);
    }

    function action_text(entry) {
        if (!trading) {
            if (entry.learned)
                return qsTr("Learned");
            if (entry.available)
                return qsTr("Learn · 1 point");
            if (entry.requires)
                return qsTr("Requires %1").arg(entry.requires);
            return qsTr("Need 1 point");
        }
        var weapon = own_weapon(entry);
        if (weapon)
            return weapon.equipped ? qsTr("In hand") : qsTr("Equip");
        if (entry.owned)
            return qsTr("Claimed");
        if (entry.needed === false)
            return qsTr("You are not hurt");
        if (bagPanel.full && !entry.ware)
            return qsTr("Pack full · %1 gold").arg(entry.price);
        return entry.available ? qsTr("Buy · %1 gold").arg(entry.price) : qsTr("Need %1 gold").arg(entry.price || 0);
    }

    Text {
        id: heading
        anchors.left: parent.left
        anchors.right: balance.left
        anchors.leftMargin: bagPanel.s(10)
        anchors.rightMargin: bagPanel.s(12)
        text: page.trading ? page.market.name || qsTr("Merchant") : page.progress.next_xp > 0 ? qsTr("Level %1  ·  %2 / %3 XP").arg(page.progress.level).arg(page.progress.xp).arg(page.progress.next_xp) : qsTr("Level %1  ·  Mastery").arg(page.progress.level || 1)
        color: bagPanel.bronzeBright
        font.family: Design.Typography.displayFamily
        font.pixelSize: bagPanel.fs(Design.Typography.subheading)
        font.weight: Design.Typography.bold
        elide: Text.ElideRight
    }

    Design.IronBadge {
        id: balance
        objectName: "rpgBalance"
        anchors.right: parent.right
        anchors.rightMargin: bagPanel.s(10)
        anchors.verticalCenter: heading.verticalCenter
        visible: !page.trading || page.market.gold !== undefined
        text: page.trading ? qsTr("Treasury  ·  %1 gold").arg(page.market.gold || 0) : qsTr("Skill points  ·  %1").arg(page.progress.points || 0)
        pixelSize: bagPanel.fs(Design.Typography.label)
    }

    Text {
        id: guidance
        visible: !page.compact
        anchors.top: heading.bottom
        anchors.topMargin: bagPanel.s(6)
        anchors.left: heading.left
        anchors.right: parent.right
        text: page.trading ? (page.market.in_reach ? page.market.greeting || "" : "") : qsTr("Earn XP in combat. Each level gives one point. Learn the first skill in a branch to unlock the second.")
        font.family: page.trading ? Design.Typography.displayFamily : Design.Typography.family
        font.italic: page.trading
        font.pixelSize: bagPanel.fs(Design.Typography.body)
        color: Design.Theme.textSecondary
        wrapMode: Text.WordWrap
    }

    Text {
        objectName: "rpgMerchantDistance"
        anchors.centerIn: parent
        width: parent.width * 0.75
        horizontalAlignment: Text.AlignHCenter
        visible: page.trading && !page.market.in_reach
        text: page.market.name ? qsTr("Walk closer to trade  ·  %1 m away").arg(Math.ceil(page.market.dist)) : qsTr("You need a marketplace on your side to trade.")
        font.family: Design.Typography.displayFamily
        font.pixelSize: bagPanel.fs(Design.Typography.subheading)
        color: bagPanel.bone
        wrapMode: Text.WordWrap
    }

    GridView {
        id: grid
        anchors.top: page.compact ? heading.bottom : guidance.bottom
        anchors.topMargin: bagPanel.s(8)
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        // Every poll yields fresh objects. Model the count so a click stays
        // on its card when the clock ticks or the treasury changes.
        model: page.entries.length
        currentIndex: page.selection
        cellWidth: Math.floor(width / 3)
        cellHeight: Math.max(bagPanel.s(page.trading ? 212 : 184), Math.floor(height / Math.max(1, Math.ceil(count / 3))))

        delegate: Item {
            id: card

            required property int index
            readonly property var entry: page.entries[index] || ({})
            readonly property bool complete: entry.learned === true || entry.owned === true
            width: grid.cellWidth
            height: grid.cellHeight
            objectName: "rpgChoice_" + index

            Rectangle {
                visible: !page.trading && card.index >= 3
                anchors.horizontalCenter: parent.horizontalCenter
                y: -height / 2
                width: Math.max(2, bagPanel.s(3))
                height: 2 * bagPanel.s(12)
                color: page.entries[card.index - 3] && page.entries[card.index - 3].learned ? bagPanel.bronzeBright : Design.Theme.borderStrong
            }

            Design.IronPlate {
                id: face
                anchors.fill: parent
                anchors.margins: bagPanel.s(10)
                fill: card.complete ? Qt.tint(Design.Theme.panelIron, bagPanel.alpha(Design.Theme.success, 0.1)) : selectArea.containsMouse ? Qt.lighter(Design.Theme.panelIron, 1.18) : Design.Theme.backgroundRaised
                edge: bagPanel.bronze
                edgeWidth: card.GridView.isCurrentItem ? Math.max(2, bagPanel.s(2)) : 0
                chamfer: bagPanel.s(8)
                recessed: card.complete
            }

            MouseArea {
                id: selectArea
                anchors.fill: face
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: page.select(card.index)
            }

            WeaponIcon {
                id: weapon
                readonly property string iconSignature: JSON.stringify(card.entry.icon || {})
                onIconSignatureChanged: icon = card.entry.icon || ({})
                visible: page.trading && !page.compact && !card.entry.ware
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.top: face.top
                anchors.topMargin: bagPanel.s(12)
                // The picture gives way before a long name runs into the numbers.
                readonly property real spare: face.height - nameLabel.implicitHeight - stats.height - order.height - bagPanel.s(52)
                width: page.trading && !page.compact ? Math.max(0, Math.min(face.width * 0.65, face.height * 0.27, spare)) : 0
                height: width
                dimmed: card.complete
            }

            Text {
                objectName: "rpgWareGlyph_" + card.index
                visible: page.trading && !page.compact && !!card.entry.ware
                anchors.centerIn: weapon
                text: ({
                        "dressing": Design.Icons.heal,
                        "shield": Design.Icons.defense,
                        "cloak": Design.Icons.autoGather
                    })[card.entry.ware] || ""
                color: card.complete ? Design.Theme.success : bagPanel.bronzeBright
                font.family: Design.Typography.family
                font.pixelSize: Math.round(weapon.height * 0.7)
            }

            Text {
                id: nameLabel
                objectName: "rpgOfferName_" + card.index
                anchors.left: face.left
                anchors.right: face.right
                anchors.margins: bagPanel.s(12)
                anchors.top: weapon.bottom
                anchors.topMargin: weapon.width ? bagPanel.s(8) : 0
                text: card.entry.name || ""
                horizontalAlignment: Text.AlignHCenter
                color: card.complete ? Design.Theme.success : bagPanel.bronzeBright
                font.family: Design.Typography.displayFamily
                font.pixelSize: bagPanel.fs(Design.Typography.subheading)
                font.weight: Design.Typography.bold
                wrapMode: Text.WordWrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }

            Text {
                anchors.left: nameLabel.left
                anchors.right: nameLabel.right
                anchors.top: nameLabel.bottom
                anchors.topMargin: bagPanel.s(4)
                anchors.bottom: stats.top
                anchors.bottomMargin: bagPanel.s(6)
                visible: height >= font.pixelSize * 1.2
                text: card.entry.description || ""
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                wrapMode: Text.WordWrap
                elide: Text.ElideRight
                color: bagPanel.bone
                font.family: Design.Typography.family
                font.pixelSize: bagPanel.fs(Design.Typography.body)
                // Rather a size smaller than a sentence cut short.
                fontSizeMode: Text.Fit
                minimumPixelSize: bagPanel.fs(Design.Typography.eyebrow)
            }

            Column {
                id: stats
                anchors.left: nameLabel.left
                anchors.right: nameLabel.right
                anchors.bottom: order.top
                anchors.bottomMargin: bagPanel.s(10)
                spacing: bagPanel.s(4)

                Repeater {
                    model: page.trading && card.entry.stats ? Math.min(3, card.entry.stats.length) : 0

                    delegate: Item {
                        id: stat
                        required property int index
                        readonly property var dataRow: (card.entry.stats || [])[index] || ({})
                        objectName: "rpgOfferStat_" + card.index + "_" + dataRow.key
                        width: stats.width
                        height: value.implicitHeight

                        Text {
                            anchors.left: parent.left
                            anchors.right: value.left
                            anchors.rightMargin: bagPanel.s(4)
                            text: stat.dataRow.label || ""
                            color: Design.Theme.textSecondary
                            elide: Text.ElideRight
                            font.family: Design.Typography.family
                            font.pixelSize: bagPanel.fs(Design.Typography.caption)
                        }

                        Text {
                            id: value
                            anchors.right: delta.left
                            anchors.rightMargin: delta.width > 0 ? bagPanel.s(8) : 0
                            text: stat.dataRow.value || ""
                            color: bagPanel.bone
                            font.family: Design.Typography.family
                            font.pixelSize: bagPanel.fs(Design.Typography.caption)
                            font.weight: Design.Typography.bold
                        }

                        Text {
                            id: delta
                            anchors.right: parent.right
                            text: stat.dataRow.delta ? (stat.dataRow.trend > 0 ? "▲ " : "▼ ") + stat.dataRow.delta : ""
                            color: stat.dataRow.trend > 0 ? Design.Theme.success : Design.Theme.danger
                            font.family: Design.Typography.family
                            font.pixelSize: bagPanel.fs(Design.Typography.caption)
                            font.weight: Design.Typography.bold
                        }
                    }
                }
            }

            Design.IronButton {
                id: order
                property string pressedId: ""
                objectName: "rpgOrder_" + card.index
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: face.bottom
                anchors.bottomMargin: bagPanel.s(12)
                width: Math.min(face.width - bagPanel.s(24), Math.max(implicitWidth, bagPanel.s(180)))
                height: bagPanel.s(40)
                focusPolicy: Qt.NoFocus
                uiSound: "none"
                text: page.action_text(card.entry)
                blocked: !page.offers_action(card.entry)
                tone: blocked ? "secondary" : "primary"
                onPressed: pressedId = card.entry.id
                onClicked: {
                    if (pressedId !== card.entry.id)
                        return;
                    page.select(card.index);
                    page.activate();
                }
            }
        }
    }
}
