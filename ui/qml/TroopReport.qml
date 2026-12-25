import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

// What there is to read about the selected troops, or about the one thing that is looked
// at: the words of the slip that opens over their stone. It draws nothing.
Item {
    id: report

    property var groups: []
    property int unit_count: 0
    property bool researching: false
    property var formation: ({})
    property var profile_lookup: null

    function fact(term, text) {
        return {
            "term": term,
            "text": String(text)
        };
    }

    function profile_of(entry) {
        const found = report.profile_lookup && entry && entry.typeKey ? report.profile_lookup(entry.typeKey, entry.nation || "") : null;
        return found && found.valid === true ? found : null;
    }

    function percent(share) {
        return qsTr("%1%").arg(Math.round((share || 0) * 100));
    }

    function profile_facts(entry) {
        const profile = report.profile_of(entry);
        if (!profile)
            return [];
        const facts = [report.fact(qsTr("Attack"), profile.attack_damage), report.fact(qsTr("Range"), Number(profile.attack_range).toFixed(1)), report.fact(qsTr("Speed"), Number(profile.speed).toFixed(1))];
        if (profile.strengths)
            facts.push(report.fact(qsTr("Strong"), profile.strengths));
        if (profile.weaknesses)
            facts.push(report.fact(qsTr("Weak"), profile.weaknesses));
        return facts;
    }

    function group_facts(group) {
        const facts = [];
        if (group.maxSoldiers > 1)
            facts.push(report.fact(qsTr("Soldiers"), qsTr("%1 of %2").arg(group.soldiers).arg(group.maxSoldiers)));
        if (group.count > 1)
            facts.push(report.fact(qsTr("Units"), group.count));
        facts.push(report.fact(qsTr("Health"), report.percent(group.health)));
        if (group.canRun !== false && group.stamina !== undefined)
            facts.push(report.fact(qsTr("Stamina"), report.percent(group.stamina)));
        if (group.veteranXp > 0) {
            const bonus = qsTr("+%1% health · +%2% damage").arg(group.healthBonusPercent).arg(group.damageBonusPercent);
            facts.push(group.veteranCount > 0 ? report.fact(qsTr("Veteran"), bonus) : report.fact(qsTr("Experience"), qsTr("%1 of %2").arg(group.combatXp).arg(group.veteranXp) + ", " + bonus));
        } else if (group.veteranCount > 0) {
            facts.push(report.fact(qsTr("Veterans"), qsTr("%1 of %2").arg(group.veteranCount).arg(group.count)));
        }
        if (group.hiddenCount > 0)
            facts.push(report.fact(qsTr("Hidden"), group.hiddenCount >= group.count ? qsTr("Hidden in the woods") : qsTr("%1 hidden in the woods").arg(group.hiddenCount)));
        return facts.concat(report.profile_facts(group));
    }

    function group_summary(group) {
        const doing = Design.ActivityIcons.summary(report.groupActivity(group), report.groupActivityState(group)) + (group.mixedActivity ? qsTr(" (mixed)") : "");
        const lines = [report.orderLabel !== "" && report.groups.length === 1 ? report.orderLabel : doing];
        if (report.groups.length === 1 && report.layoutLabel !== "")
            lines.push(qsTr("Layout  %1  ·  Stance  %2").arg(report.layoutLabel).arg(report.stanceLabel));
        if (report.groups.length === 1 && report.layoutHint !== "")
            lines.push(report.layoutHint);
        return lines.join("\n");
    }

    // Whose it is, in a word.
    function side_of(info) {
        return info.isEnemy ? qsTr("Enemy") : info.isOwn ? qsTr("Yours") : info.isAlly ? qsTr("Ally") : qsTr("Neutral");
    }

    function inspected_summary(info) {
        return [report.side_of(info) + " · " + Design.ActivityIcons.summary(info.activity || Design.ActivityIcons.defaultActivity, info.activityState || Design.ActivityIcons.defaultState), report.buildingTier(info), report.attackSummary(info), report.guardSummary(info), report.captureHint(info)].filter(line => line !== "").join("\n");
    }

    function inspected_facts(info) {
        const facts = [report.fact(qsTr("Health"), qsTr("%1 of %2").arg(info.health).arg(info.maxHealth))];
        const strength = info.maxSoldiers !== undefined ? info.maxSoldiers : info.max_soldiers || 0;
        if (strength > 1)
            facts.push(report.fact(qsTr("Soldiers"), qsTr("%1 of %2").arg(info.soldiers).arg(strength)));
        return facts.concat(info.isBuilding ? [] : report.profile_facts(info));
    }

    readonly property string layoutLabel: {
        switch (formation.unit_layout) {
        case "testudo":
            return qsTr("Testudo");
        case "shield_wall":
            return qsTr("Shield Wall");
        case "wedge":
            return qsTr("Wedge");
        case "loose_order":
            return qsTr("Loose order");
        case "column":
            return qsTr("Column");
        case "arc":
            return qsTr("Arc");
        case "shell":
            return qsTr("Shell");
        case "circle":
            return qsTr("Circle");
        case "cluster":
            return qsTr("Cluster");
        case "ranks":
            return qsTr("Ranks");
        case "mixed":
            return qsTr("Mixed");
        }
        return "";
    }

    readonly property string stanceLabel: {
        switch (formation.stance) {
        case "guard":
            return qsTr("Guard");
        case "hold":
            return qsTr("Hold");
        case "mixed":
            return qsTr("Mixed");
        }
        return qsTr("Free");
    }

    readonly property string orderLabel: {
        if (formation.active) {
            if (formation.mixed_groups)
                return qsTr("Mixed army orders");
            return qsTr("Army order  %1  ·  %2% cohesion").arg(formation.intent_display_name).arg(Math.round(formation.cohesion * 100));
        }
        if (!groups.length)
            return "";
        var activity = groupActivity(groups[0]);
        for (var i = 0; i < groups.length; ++i) {
            if (groups[i].mixedActivity || groupActivity(groups[i]) !== activity)
                return qsTr("Mixed orders");
        }
        if (activity === "guard" && formation.guarded_march)
            return qsTr("Order  Moving on guard");
        return qsTr("Order  %1").arg(Design.ActivityIcons.summary(activity, groupActivityState(groups[0])));
    }

    readonly property string layoutHint: {
        var f = formation;
        if (f.layout_phase === "breaking")
            return qsTr("Opening ranks %1%").arg(f.layout_progress);
        if (f.layout_phase === "disrupted")
            return qsTr("Disrupted · Regrouping %1%").arg(f.layout_progress);
        if (f.layout_phase === "mixed")
            return qsTr("Troops are changing layouts");
        if (f.layout_phase === "forming")
            return f.unit_layout === "testudo" || f.unit_layout === "shield_wall" ? qsTr("Raising shields %1% · Cover pending").arg(f.layout_progress) : qsTr("Forming up %1%").arg(f.layout_progress);
        if (f.in_passage)
            return qsTr("Narrowing ranks to pass an obstacle");
        switch (f.unit_layout) {
        case "testudo":
            return qsTr("Shields locked · All-round missile cover, slower march and weaker attacks");
        case "shield_wall":
            return qsTr("Shields locked · Strong front, exposed flanks and rear");
        case "wedge":
            return qsTr("Narrow leading point, wider ranks behind");
        case "loose_order":
            return qsTr("Wider gaps between soldiers take more ground");
        }
        if (f.stance === "free" && f.guard_layout === "testudo")
            return qsTr("Guard forms a Testudo against volleys");
        if (f.stance === "free" && f.guard_layout === "shield_wall")
            return qsTr("Guard forms a Shield Wall · Face incoming fire");
        return "";
    }

    function buildingTier(info) {
        if (!info || !info.isBuilding || info.buildingUpgraded === undefined)
            return "";
        var home = info.typeKey === "home";
        if (info.buildingUpgraded)
            return home ? qsTr("Upgraded · Up to %1 civilians").arg(info.upgradedHomeCivilians) : qsTr("Upgraded · +%1% health").arg(info.masonryHealthPercent);
        if (!info.isOwn)
            return qsTr("Basic");
        return home ? qsTr("Basic · Research Housing with a philosopher") : qsTr("Basic · Research Masonry with a philosopher");
    }

    function guardSummary(info) {
        if (!info || !info.valid)
            return "";
        if (info.isBuilding) {
            var defenders = Number(info.defenders || 0);
            return defenders > 0 ? qsTr("Defended by %n soldiers nearby", "", defenders) : qsTr("No troops defending it");
        }
        var melee = Number(info.meleeGuardPercent || 0);
        var missile = Number(info.missileGuardPercent || 0);
        if (melee <= 0 && missile <= 0)
            return qsTr("Front guard: none - open to a frontal charge");
        var protection = qsTr("Front guard reduces melee by %1% and arrows by %2%").arg(melee).arg(missile);
        if (info.guardSpeedPercent < 100 || info.guardAttackPercent < 100)
            return protection + "\n" + qsTr("Speed %1%  ·  Melee damage %2%").arg(info.guardSpeedPercent).arg(info.guardAttackPercent);
        return protection;
    }

    function countersSummary(profile) {
        if (!profile)
            return "";
        var parts = [];
        if (profile.strengths)
            parts.push(qsTr("Strong: %1").arg(profile.strengths));
        if (profile.weaknesses)
            parts.push(qsTr("Weak: %1").arg(profile.weaknesses));
        return parts.join("\n");
    }

    function captureHint(info) {
        if (!info || !(info.captureSeconds > 0))
            return "";
        var seconds = Math.round(info.captureSeconds);
        if (info.isEnemy)
            return qsTr("Can be captured: keep your troops beside it, three times its defenders, for %1 s.").arg(seconds);
        return qsTr("Can be captured: keep your troops beside it for %1 s.").arg(seconds);
    }

    function groupActivity(group) {
        if (report.unit_count === 1 && report.researching && group && group.typeKey === "philosopher" && (!group.activity || group.activity === "idle"))
            return "research";
        return group && group.activity ? group.activity : Design.ActivityIcons.defaultActivity;
    }

    function groupActivityState(group) {
        return group && group.activityState ? group.activityState : Design.ActivityIcons.defaultState;
    }

    function attackSummary(info) {
        if (!info)
            return "";
        if (info.isEnemy) {
            if (info.attackedByLocal > 0)
                return qsTr("Under attack by %n of your units", "", info.attackedByLocal);
            return qsTr("Not engaged by your army");
        }
        if (info.attackersIncoming > 0)
            return qsTr("Under attack by %n enemies", "", info.attackersIncoming);
        return qsTr("Not under attack");
    }
}
