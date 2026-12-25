import QtQuick 2.15
import QtTest 1.15
import "../../../ui/qml"

// What the slip over a stone tells of the troops on it, or of the one thing looked at.
TestCase {
    id: testCase

    name: "TroopReport"

    property var report: null

    Component {
        id: reportComponent

        TroopReport {
        }
    }

    function init() {
        report = createTemporaryObject(reportComponent, testCase);
        verify(report !== null);
    }

    function troop(more) {
        return Object.assign({
                "typeKey": "swordsman",
                "name": "Swordsman",
                "nation": "roman_republic",
                "count": 1,
                "soldiers": 12,
                "maxSoldiers": 18,
                "health": 0.6,
                "stamina": 0.4,
                "canRun": true
            }, more || {});
    }

    function text_of(facts, term) {
        const found = facts.find(fact => fact.term === term);
        return found ? found.text : "";
    }

    function test_health_stamina_and_men_are_told_apart() {
        const facts = report.group_facts(troop());
        compare(text_of(facts, "Soldiers"), "12 of 18");
        compare(text_of(facts, "Health"), "60%");
        compare(text_of(facts, "Stamina"), "40%");
        compare(text_of(facts, "Units"), "");
    }

    function test_who_cannot_run_has_no_stamina() {
        compare(text_of(report.group_facts(troop({
                            "canRun": false
                        })), "Stamina"), "");
    }

    function test_experience_turns_into_a_veterans_bonus() {
        const seasoned = {
            "veteranXp": 100,
            "combatXp": 40,
            "healthBonusPercent": 20,
            "damageBonusPercent": 15
        };
        verify(text_of(report.group_facts(troop(seasoned)), "Experience").includes("40 of 100"));
        const veteran = report.group_facts(troop(Object.assign({
                        "veteranCount": 1
                    }, seasoned)));
        compare(text_of(veteran, "Experience"), "");
        verify(text_of(veteran, "Veteran").includes("+20%"));
        verify(text_of(veteran, "Veteran").includes("+15%"));
        compare(text_of(report.group_facts(troop({
                            "count": 5,
                            "veteranCount": 2
                        })), "Veterans"), "2 of 5");
    }

    function test_the_numbers_come_from_the_profile() {
        report.profile_lookup = (type, nation) => ({
                    "valid": type === "swordsman" && nation === "roman_republic",
                    "attack_damage": 24,
                    "attack_range": 1.5,
                    "speed": 3,
                    "strengths": "Spearmen",
                    "weaknesses": "Archers"
                });
        const facts = report.group_facts(troop());
        compare(text_of(facts, "Attack"), "24");
        compare(text_of(facts, "Range"), "1.5");
        compare(text_of(facts, "Strong"), "Spearmen");
        compare(text_of(facts, "Weak"), "Archers");
        compare(text_of(report.group_facts(troop({
                            "typeKey": "unheard_of"
                        })), "Attack"), "");
    }

    function test_a_layout_is_told_apart_from_stance_and_army_order() {
        report.groups = [troop()];
        report.formation = {
            "unit_layout": "testudo",
            "stance": "hold",
            "active": true,
            "intent_display_name": "Shield line",
            "cohesion": 0.82
        };
        const told = report.group_summary(report.groups[0]);
        for (const word of ["Testudo", "Hold", "Shield line", "82%"])
            verify(told.includes(word), word + " is missing from: " + told);
        report.formation = {
            "unit_layout": "ranks",
            "layout_phase": "disrupted",
            "layout_progress": 40
        };
        verify(report.group_summary(report.groups[0]).includes("Regrouping 40%"));
    }

    function test_a_philosopher_at_his_studies_is_not_idle() {
        const sage = troop({
                "typeKey": "philosopher",
                "activity": "idle"
            });
        report.unit_count = 1;
        compare(report.groupActivity(sage), "idle");
        report.researching = true;
        compare(report.groupActivity(sage), "research");
    }

    function test_an_enemy_shows_his_guard_and_who_fights_him() {
        const enemy = {
            "valid": true,
            "isEnemy": true,
            "attackedByLocal": 0,
            "meleeGuardPercent": 40,
            "missileGuardPercent": 60,
            "health": 90,
            "maxHealth": 120,
            "soldiers": 9,
            "maxSoldiers": 18
        };
        const told = report.inspected_summary(enemy);
        verify(told.startsWith("Enemy"));
        verify(told.includes("40%") && told.includes("60%"));
        verify(told.includes("Not engaged"));
        const facts = report.inspected_facts(enemy);
        compare(text_of(facts, "Health"), "90 of 120");
        compare(text_of(facts, "Soldiers"), "9 of 18");
        verify(report.guardSummary({
                    "valid": true
                }).includes("none"));
    }

    function test_a_house_tells_its_defenders_and_its_rank() {
        const house = {
            "valid": true,
            "isBuilding": true,
            "isOwn": true,
            "typeKey": "home",
            "buildingUpgraded": false,
            "health": 500,
            "maxHealth": 500
        };
        verify(report.buildingTier(house).includes("Housing"));
        verify(report.buildingTier(Object.assign({}, house, {
                        "typeKey": "barracks"
                    })).includes("Masonry"));
        verify(report.buildingTier(Object.assign({}, house, {
                        "buildingUpgraded": true,
                        "upgradedHomeCivilians": 12
                    })).includes("12"));
        compare(report.guardSummary(house), "No troops defending it");
    }

    function test_who_can_take_a_barracks_and_how() {
        const barracks = {
            "valid": true,
            "isBuilding": true,
            "captureSeconds": 10
        };
        verify(report.captureHint(barracks).includes("10 s"));
        verify(!report.captureHint(barracks).includes("three times"));
        verify(report.captureHint(Object.assign({
                        "isEnemy": true
                    }, barracks)).includes("three times"));
        compare(report.captureHint({
                    "valid": true,
                    "isBuilding": true
                }), "");
    }
}
