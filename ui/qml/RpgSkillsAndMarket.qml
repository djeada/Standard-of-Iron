import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

// Keep each page's selection by id. A refreshed stock list must never put a
// different weapon under the player's Enter key.
Item {
    id: choices

    readonly property int columns: 3

    required property var bagPanel
    readonly property var progress: bagPanel.progress
    readonly property var market: bagPanel.market
    readonly property bool trading: bagPanel.tab === 2
    // Keep comparisons and prices in view together on short screens.
    readonly property bool compact: trading && height < bagPanel.s(400)
    readonly property var entries: {
        if (bagPanel.tab === 0)
            return [];
        if (trading)
            return market.in_reach && market.offers ? market.offers : [];
        return progress.skills || [];
    }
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
        var index = selection < 0 ? 0 : selection + dx + dy * columns;
        if (index < 0 || index >= entries.length || (dx && selection >= 0 && Math.floor(selection / choices.columns) !== Math.floor(index / choices.columns)))
            return false;
        select(index);
        return true;
    }

    // The weapon on offer that he has already, in hand or in the pack.
    function own_weapon(entry) {
        return trading ? bagPanel.carried.find(item => item.id === entry.id) || null : null;
    }

    // Keyboard and mouse use the same decision as the card's caption.
    function action_for(entry) {
        const weapon = own_weapon(entry);
        return {
            "weapon": weapon,
            "allowed": weapon ? !weapon.equipped : entry.available === true,
            "label": trading ? trade_label(entry, weapon) : skill_label(entry)
        };
    }

    function activate() {
        const entry = entries[selection];
        if (!entry || !bagPanel.open)
            return;
        const action = action_for(entry);
        if (!action.allowed)
            return bagPanel.refuse(action.label);
        if (action.weapon)
            return bagPanel.try_equip(action.weapon);
        if (trading)
            buy(entry);
        else
            learn(entry);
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

    function skill_label(entry) {
        if (entry.learned)
            return qsTr("Learned");
        if (entry.available)
            return qsTr("Learn · 1 point");
        return entry.requires ? qsTr("Requires %1").arg(entry.requires) : qsTr("Need 1 point");
    }

    function trade_label(entry, weapon) {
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
        text: choices.trading ? choices.market.name || qsTr("Merchant") : choices.progress.next_xp > 0 ? qsTr("Level %1  ·  %2 / %3 XP").arg(choices.progress.level).arg(choices.progress.xp).arg(choices.progress.next_xp) : qsTr("Level %1  ·  Mastery").arg(choices.progress.level || 1)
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
        visible: !choices.trading || choices.market.gold !== undefined
        text: choices.trading ? qsTr("Treasury  ·  %1 gold").arg(choices.market.gold || 0) : qsTr("Skill points  ·  %1").arg(choices.progress.points || 0)
        pixelSize: bagPanel.fs(Design.Typography.label)
    }

    Text {
        id: guidance
        visible: !choices.compact
        anchors.top: heading.bottom
        anchors.topMargin: bagPanel.s(6)
        anchors.left: heading.left
        anchors.right: parent.right
        text: choices.trading ? (choices.market.in_reach ? choices.market.greeting || "" : "") : qsTr("Earn XP in combat. Each level gives one point. Learn the first skill in a branch to unlock the second.")
        font.family: choices.trading ? Design.Typography.displayFamily : Design.Typography.family
        font.italic: choices.trading
        font.pixelSize: bagPanel.fs(Design.Typography.body)
        color: Design.Theme.textSecondary
        wrapMode: Text.WordWrap
    }

    Text {
        objectName: "rpgMerchantDistance"
        anchors.centerIn: parent
        width: parent.width * 0.75
        horizontalAlignment: Text.AlignHCenter
        visible: choices.trading && !choices.market.in_reach
        text: choices.market.name ? qsTr("Walk closer to trade  ·  %1 m away").arg(Math.ceil(choices.market.dist)) : qsTr("You need a marketplace on your side to trade.")
        font.family: Design.Typography.displayFamily
        font.pixelSize: bagPanel.fs(Design.Typography.subheading)
        color: bagPanel.bone
        wrapMode: Text.WordWrap
    }

    GridView {
        id: grid
        anchors.top: choices.compact ? heading.bottom : guidance.bottom
        anchors.topMargin: bagPanel.s(8)
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        // Every poll yields fresh objects. Model the count so a click stays
        // on its card when the clock ticks or the treasury changes.
        model: choices.entries.length
        currentIndex: choices.selection
        cellWidth: Math.floor(width / choices.columns)
        cellHeight: Math.max(bagPanel.s(choices.trading ? 212 : 184), Math.floor(height / Math.max(1, Math.ceil(count / choices.columns))))

        delegate: RpgOfferCard {
            entry: choices.entries[index] || ({})
            action: choices.action_for(entry)
            trading: choices.trading
            compact: choices.compact
            parentSkill: trading ? null : choices.entries[index - choices.columns] || null
            scaled: choices.bagPanel.s
            fontSize: choices.bagPanel.fs
            onSelected: choices.select(index)
            onOrdered: {
                choices.select(index);
                choices.activate();
            }
            width: grid.cellWidth
            height: grid.cellHeight
        }
    }
}
