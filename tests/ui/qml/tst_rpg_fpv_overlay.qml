import QtQuick 2.15
import QtQuick.Window 2.15
import QtTest 1.15
import StandardOfIron 1.0
import StandardOfIron.Core 1.0

TestCase {
    id: testCase

    name: "RpgFpvOverlay"
    when: windowShown
    width: 1280
    height: 720
    visible: true

    function loudStatus() {
        return {
            "health": 12,
            "max_health": 150,
            "health_ratio": 0.08,
            "stamina_ratio": 0.12,
            "posture_ratio": 0.92,
            "combo_step": 4,
            "finisher_ready": true,
            "punish_active": true,
            "guard_active": true,
            "guard_broken": true,
            "perfect_guard_active": true,
            "dodge_active": true,
            "is_attacking": true,
            "attack_direction": 2,
            "aim_candidate_in_range": true,
            "focus_marker_valid": true,
            "focus_marker_height": 1.0,
            "focus_marker_locked": true,
            "locked_target_name": "Hasdrubal Barca",
            "focus_target_name": "Hasdrubal Barca",
            "focus_target_hp": 40,
            "focus_target_max_hp": 220,
            "focus_target_hp_ratio": 0.18,
            "focus_target_staggered": true,
            "can_switch_weapon": true,
            "name": "Marcus Aurelius",
            "shield_bash_ready": false,
            "shield_bash_cooldown": 3.0,
            "shield_bash_cooldown_remaining": 2.4,
            "vanguard_rush_ready": false,
            "vanguard_rush_cooldown": 4.5,
            "vanguard_rush_cooldown_remaining": 3.9,
            "second_wind_ready": false,
            "second_wind_cooldown": 8.0,
            "second_wind_cooldown_remaining": 7.1,
            "fight_context": "skirmish",
            "threat_left": true,
            "threat_right": true
        };
    }

    function test_threat_pips_only_show_in_skirmish_context() {
        var host = makeOverlay(1280, 720, loudStatus());
        var overlay = host.overlay;
        var left = findChild(overlay, "rpgLeftThreatPip");
        var right = findChild(overlay, "rpgRightThreatPip");
        verify(left !== null, "left threat pip is missing");
        verify(right !== null, "right threat pip is missing");
        verify(left.visible, "left pip should show for a skirmish flanker");
        verify(right.visible, "right pip should show for a skirmish flanker");
        var duel = loudStatus();
        duel["fight_context"] = "duel";
        overlay.status = duel;
        tryVerify(function () {
                return !left.visible && !right.visible;
            }, 500, "pips must hide outside skirmish context");
        host.destroy();
    }

    property var overlayComponent: null

    function overlay_component() {
        if (overlayComponent === null) {
            overlayComponent = Qt.createComponent(Qt.resolvedUrl("../../../ui/qml/RpgFpvOverlay.qml"));
            compare(overlayComponent.status, Component.Ready, "RpgFpvOverlay did not compile: " + overlayComponent.errorString());
        }
        return overlayComponent;
    }

    function makeOverlay(w, h, status) {
        var host = hostComponent.createObject(testCase, {
                "width": w,
                "height": h
            });
        verify(host !== null, "overlay host was not created");
        var overlay = overlay_component().createObject(host, {
                "status": status
            });
        verify(overlay !== null, "overlay was not created");
        host.overlay = overlay;
        verify(waitForRendering(overlay), "the overlay did not finish its first frame");
        if (typeof waitForPolish === "function")
            verify(waitForPolish(overlay.Window.window), "the overlay layouts did not settle");
        return host;
    }

    function collectVisibleItems(item, out) {
        for (var i = 0; i < item.children.length; ++i) {
            var child = item.children[i];
            if (child === null || child.visible === false) {
                continue;
            }
            if (child.width !== undefined && child.height !== undefined) {
                out.push(child);
            }
            collectVisibleItems(child, out);
        }
    }

    function rectIn(root, item) {
        var topLeft = root.mapFromItem(item, 0, 0);
        return {
            "left": topLeft.x,
            "top": topLeft.y,
            "right": topLeft.x + item.width,
            "bottom": topLeft.y + item.height
        };
    }

    function overlaps(a, b) {
        return a.left < b.right && b.left < a.right && a.top < b.bottom && b.top < a.bottom;
    }

    function checkNoOverflow(w, h) {
        var host = makeOverlay(w, h, loudStatus());
        var overlay = host.overlay;
        var items = [];
        collectVisibleItems(overlay, items);
        verify(items.length > 0, "overlay produced no visible items");
        var tolerance = 1.0;
        for (var i = 0; i < items.length; ++i) {
            var item = items[i];
            if (item.width >= overlay.width || item.height >= overlay.height) {
                continue;
            }
            var r = rectIn(overlay, item);
            verify(r.left >= -tolerance, "item " + i + " overflows the left edge at " + w + "x" + h + " (" + r.left + ")");
            verify(r.top >= -tolerance, "item " + i + " overflows the top edge at " + w + "x" + h + " (" + r.top + ")");
            verify(r.right <= overlay.width + tolerance, "item " + i + " overflows the right edge at " + w + "x" + h + " (" + r.right + " > " + overlay.width + ")");
            verify(r.bottom <= overlay.height + tolerance, "item " + i + " overflows the bottom edge at " + w + "x" + h + " (" + r.bottom + " > " + overlay.height + ")");
        }
        host.destroy();
    }

    function test_overlay_never_overflows_the_viewport_data() {
        return [{
                "tag": "1920x1080",
                "w": 1920,
                "h": 1080
            }, {
                "tag": "1280x720",
                "w": 1280,
                "h": 720
            }, {
                "tag": "1024x768",
                "w": 1024,
                "h": 768
            }, {
                "tag": "800x600",
                "w": 800,
                "h": 600
            }, {
                "tag": "640x480",
                "w": 640,
                "h": 480
            }];
    }

    function test_overlay_never_overflows_the_viewport(data) {
        checkNoOverflow(data.w, data.h);
    }

    function test_bottom_bands_never_collide_data() {
        return test_overlay_never_overflows_the_viewport_data();
    }

    function test_bottom_bands_never_collide(data) {
        var host = makeOverlay(data.w, data.h, loudStatus());
        var overlay = host.overlay;
        var vitals = findChild(overlay, "rpgVitalsPlate");
        var abilities = findChild(overlay, "rpgAbilityCooldowns");
        var posture = findChild(overlay, "rpgPostureBar");
        var combo = findChild(overlay, "rpgComboIndicator");
        verify(vitals !== null, "vitals plate is missing");
        verify(abilities !== null, "ability cooldown row is missing");
        verify(posture !== null, "posture bar is missing");
        verify(combo !== null, "combo indicator is missing");
        var vitalsRect = rectIn(overlay, vitals);
        var abilitiesRect = rectIn(overlay, abilities);
        verify(!overlaps(vitalsRect, abilitiesRect), "the vitals plate collides with the ability row at " + data.tag);
        verify(!overlaps(rectIn(overlay, posture), abilitiesRect), "posture bar collides with the ability row at " + data.tag);
        verify(!overlaps(rectIn(overlay, combo), abilitiesRect), "combo indicator collides with the ability row at " + data.tag);
        host.destroy();
    }

    function test_hud_widgets_respect_insets_data() {
        return test_overlay_never_overflows_the_viewport_data();
    }

    function test_hud_widgets_respect_insets(data) {
        var host = makeOverlay(data.w, data.h, loudStatus());
        var overlay = host.overlay;
        overlay.topInset = 50;
        overlay.bottomInset = 96;
        wait(1);
        var names = ["rpgHudBand", "rpgVitalsPlate", "rpgAbilityCooldowns", "rpgPostureBar", "rpgComboIndicator", "rpgWeaponStanceChip", "rpgLeftThreatPip", "rpgRightThreatPip"];
        var tolerance = 1.0;
        var checked = 0;
        for (var i = 0; i < names.length; ++i) {
            var item = findChild(overlay, names[i]);
            if (item === null || item.visible !== true) {
                continue;
            }
            var r = rectIn(overlay, item);
            verify(r.top >= overlay.topInset - tolerance, names[i] + " enters the top inset at " + data.tag + " (" + r.top + ")");
            verify(r.bottom <= overlay.height - overlay.bottomInset + tolerance, names[i] + " enters the bottom inset at " + data.tag + " (" + r.bottom + ")");
            verify(r.left >= -tolerance, names[i] + " overflows the left edge at " + data.tag);
            verify(r.right <= overlay.width + tolerance, names[i] + " overflows the right edge at " + data.tag);
            checked += 1;
        }
        verify(checked > 0, "no HUD widgets were visible to check at " + data.tag);
        host.destroy();
    }

    function visibleDirectChildCount(overlay) {
        var count = 0;
        for (var i = 0; i < overlay.children.length; ++i) {
            var child = overlay.children[i];
            if (child === null || child.visible !== true) {
                continue;
            }
            if (child.opacity !== undefined && child.opacity <= 0.0) {
                continue;
            }
            count += 1;
        }
        return count;
    }

    function quietStatus() {
        return {
            "health": 150,
            "max_health": 150,
            "health_ratio": 1.0,
            "stamina_ratio": 1.0,
            "posture_ratio": 0.0,
            "combo_step": 0,
            "finisher_ready": false,
            "punish_active": false,
            "guard_active": false,
            "guard_broken": false,
            "perfect_guard_active": false,
            "dodge_active": false,
            "is_attacking": false,
            "aim_candidate_in_range": false,
            "focus_marker_valid": false,
            "focus_marker_locked": false,
            "locked_target_name": "",
            "focus_target_max_hp": 0,
            "focus_target_hp_ratio": 0.0,
            "focus_target_staggered": false,
            "focus_target_guard_broken": false,
            "shield_bash_ready": true,
            "vanguard_rush_ready": true,
            "second_wind_ready": true
        };
    }

    function test_each_state_flag_raises_at_most_one_new_element_data() {
        return [{
                "tag": "finisher_ready",
                "flag": "finisher_ready"
            }, {
                "tag": "punish_active",
                "flag": "punish_active"
            }, {
                "tag": "guard_active",
                "flag": "guard_active"
            }, {
                "tag": "guard_broken",
                "flag": "guard_broken"
            }, {
                "tag": "perfect_guard_active",
                "flag": "perfect_guard_active"
            }, {
                "tag": "is_attacking",
                "flag": "is_attacking"
            }, {
                "tag": "focus_marker_locked",
                "flag": "focus_marker_locked"
            }];
    }

    function settledExtraElements(overlay, baseline, allowed, settleMs) {
        wait(settleMs);
        tryVerify(function () {
                return visibleDirectChildCount(overlay) - baseline <= allowed;
            }, 5000, "overlay never settled to at most " + allowed + " new element(s); " + "it still shows " + (visibleDirectChildCount(overlay) - baseline));
        return visibleDirectChildCount(overlay) - baseline;
    }

    function withABow() {
        return Object.assign(quietStatus(), {
                "weapon_stance": "bow"
            });
    }

    function test_only_contact_lights_the_hit_marker() {
        var host = makeOverlay(1280, 720, quietStatus());
        var overlay = host.overlay;
        var marker = findChild(overlay, "rpgHitMarker");
        var swinging = quietStatus();
        swinging["is_attacking"] = true;
        overlay.status = swinging;
        verify(!marker.visible, "a swing can still miss");
        var contact = quietStatus();
        contact.hit_confirm_sequence = 1;
        overlay.status = contact;
        verify(!marker.visible, "a blade shows for itself what it met");
        contact = withABow();
        contact.hit_confirm_sequence = 2;
        contact.recent_hit_blocked = true;
        overlay.status = contact;
        verify(marker.visible && marker.blocked && !marker.killed);
        contact = withABow();
        contact.hit_confirm_sequence = 3;
        contact.recent_hit_killed = true;
        overlay.status = contact;
        verify(marker.visible && !marker.blocked && marker.killed);
        tryVerify(function () {
                return !marker.visible;
            }, 1000, "the hit marker fades");
        overlay.status = Object.assign({}, contact);
        verify(!marker.visible, "a poll of the same contact must stay quiet");
        host.destroy();
    }

    function test_contact_words_follow_resolved_hits() {
        var host = makeOverlay(1280, 720, quietStatus());
        var overlay = host.overlay;
        var word = findChild(overlay, "rpgContactWord");
        var marker = findChild(overlay, "rpgHitMarker");
        verify(!word.visible);
        overlay.status = struckStatus(1, 1, 0, 1);
        verify(word.visible);
        compare(word.text, "BLOCK");
        overlay.status = struckStatus(2, 2, 0, 1);
        compare(word.text, "PARRY");
        overlay.status = Object.assign(struckStatus(2, 2, 0, 1), {
                "hit_confirm_sequence": 1,
                "recent_hit_critical": true
            });
        verify(marker.critical);
        compare(word.text, "CRITICAL");
        tryVerify(function () {
                return !word.visible;
            }, 1200);
        host.destroy();
    }

    function test_feedback_starts_fresh_when_control_changes() {
        var initial = struckStatus(8, 2, 0, 1);
        initial.id = 42;
        initial.weapon_stance = "bow";
        initial.hit_confirm_sequence = 7;
        var host = makeOverlay(1280, 720, initial);
        var overlay = host.overlay;
        var marker = findChild(overlay, "rpgHitMarker");
        var parry = findChild(overlay, "rpgPerfectGuard");
        var damage = findChild(overlay, "rpgBlowVignette");
        verify(!marker.visible && !parry.visible && !damage.visible);
        overlay.status = Object.assign({}, initial, {
                "blow_sequence": 9,
                "hit_confirm_sequence": 8
            });
        verify(marker.visible && parry.visible);
        overlay.status = Object.assign({}, initial, {
                "id": 43,
                "health_ratio": 0.6
            });
        verify(!marker.visible && !parry.visible && !damage.visible);
        overlay.visible = false;
        overlay.visible = true;
        overlay.status = initial;
        verify(!marker.visible && !parry.visible && !damage.visible);
        host.destroy();
    }

    Component {
        id: testProjector

        QtObject {
            property bool ready: true
            property int beat: 0

            function project(x, y, z) {
                if (y > 100)
                    return null;
                return Qt.point(x, 400 - y);
            }
        }
    }

    function test_focus_marker_needs_both_projected_endpoints() {
        var status = Object.assign(quietStatus(), {
                "focus_marker_valid": true,
                "focus_marker_x": 320,
                "focus_marker_height": 50
            });
        var host = makeOverlay(1280, 720, status);
        var overlay = host.overlay;
        var marker = findChild(overlay, "rpgFocusMarker");
        var projector = testProjector.createObject(host);
        overlay.projector = projector;
        projector.beat++;
        tryVerify(function () {
                return marker.visible;
            }, 500);
        fuzzyCompare(marker.x + marker.width / 2, 320, 0.1);
        fuzzyCompare(marker.y + marker.height + overlay.scaled(9), 343, 0.1);
        overlay.status = Object.assign({}, status, {
                "focus_marker_height": 120
            });
        projector.beat++;
        tryCompare(marker, "visible", false, 500);
        host.destroy();
    }

    function test_hidden_polls_cannot_trigger_effects_after_reopening() {
        var host = makeOverlay(1280, 720, struckStatus(1, 0, 0, 1));
        var overlay = host.overlay;
        overlay.visible = false;
        overlay.status = struckStatus(2, 0, 0, 1);
        overlay.visible = true;
        overlay.status = struckStatus(3, 0, 0, 1);
        var damage = findChild(overlay, "rpgBlowVignette");
        verify(!damage.visible);
        overlay.status = struckStatus(4, 0, 0, 1);
        verify(damage.visible);
        host.destroy();
    }

    function test_guard_and_dodge_confirm_only_resolved_defences() {
        var host = makeOverlay(1280, 720, struckStatus(1, 0, 0, 1));
        var overlay = host.overlay;
        var parry = findChild(overlay, "rpgPerfectGuard");
        var evade = findChild(overlay, "rpgEvade");
        var broken = findChild(overlay, "rpgGuardBreak");
        overlay.status = Object.assign(struckStatus(1, 0, 0, 1), {
                "perfect_guard_active": true,
                "dodge_active": true
            });
        verify(!parry.visible && !evade.visible && !broken.visible);
        overlay.status = struckStatus(2, 3, 0, 1);
        verify(evade.visible && !parry.visible && !broken.visible);
        overlay.status = struckStatus(3, 4, 0, 1);
        verify(broken.visible && !parry.visible);
        host.destroy();
    }

    function test_the_incoming_strike_points_to_danger_and_preempts_a_riposte() {
        var status = quietStatus();
        status.punish_active = true;
        status.punish_window_remaining = 0.5;
        status.punish_window_duration = 1;
        var host = makeOverlay(1280, 720, status);
        var overlay = host.overlay;
        var tell = findChild(overlay, "rpgIncomingStrike");
        var label = findChild(overlay, "rpgCombatCalloutLabel");
        var window = findChild(overlay, "rpgRiposteWindow");
        verify(!tell.visible && window.visible);
        compare(window.width, window.parent.width * 0.5);
        verify(label.text.indexOf(overlay.combo_key("commander.primary_action")) >= 0);
        overlay.status = Object.assign({}, status, {
                "incoming_tell_intensity": 0.75,
                "incoming_tell_bearing": -65,
                "incoming_unblockable": true
            });
        verify(tell.visible && !window.visible);
        compare(tell.rotation, -65);
        verify(label.text.indexOf(overlay.key_for("commander.dodge")) >= 0);
        overlay.status = Object.assign({}, overlay.status, {
                "incoming_tell_bearing": 12
            });
        verify(tell.says === null, "he can see that man's weapon for himself");
        verify(label.text.indexOf(overlay.key_for("commander.dodge")) >= 0);
        overlay.status = Object.assign({}, overlay.status, {
                "incoming_tell_bearing": -65
            });
        overlay.status = Object.assign({}, overlay.status, {
                "mount": "horse"
            });
        verify(tell.visible);
        verify(label.text.indexOf(overlay.key_for("commander.dodge")) < 0, "there is no dodging in a saddle");
        overlay.status = Object.assign({}, status, {
                "punish_window_remaining": 0.25
            });
        verify(window.visible);
        compare(window.width, window.parent.width * 0.25);
        compare(tell.rotation, -65, "a warning on its way out does not turn");
        tryVerify(function () {
                return !tell.visible;
            }, 500);
        host.destroy();
    }

    function test_guarded_special_uses_the_shield_bash_cooldown_without_rebuilding_the_wall() {
        var status = quietStatus();
        status.shield_bash_ready = false;
        status.shield_bash_cooldown = 5;
        status.shield_bash_cooldown_remaining = 3;
        var host = makeOverlay(1280, 720, status);
        var overlay = host.overlay;
        var key = "rpgAbilityTile_commander.special_action";
        var stone = findChild(overlay, key);
        verify(stone.ready && !stone.bash);
        compare(stone.share, 1);
        overlay.status = Object.assign({}, status, {
                "guard_active": true
            });
        verify(findChild(overlay, key) === stone, "polling the guard must preserve the stone");
        verify(stone.bash && !stone.ready);
        compare(stone.share, 0.4, "he is painted as far as he has recovered");
        overlay.status = status;
        verify(stone.ready && !stone.bash);
        host.destroy();
    }

    function test_bow_draw_power_and_aim_are_independent() {
        var draw = Object.assign(quietStatus(), {
                "weapon_stance": "bow",
                "bow_drawing": true,
                "bow_draw_progress": 0.45,
                "bow_spread_degrees": 3.2,
                "focus_in_reach": true,
                "aim_candidate_in_range": false
            });
        var host = makeOverlay(1280, 720, draw);
        var overlay = host.overlay;
        var sight = findChild(overlay, "rpgCrosshair");
        var gauge = findChild(overlay, "rpgBowDrawRing");
        var prompt = findChild(overlay, "rpgBowPrompt");
        verify(gauge.visible);
        compare(gauge.said.progress, 0.45);
        compare(sight.tickGap, overlay.bowSpreadPixels);
        verify(!sight.onTarget, "a locked enemy behind cover cannot light the dot");
        verify(!prompt.visible);
        var full = Object.assign({}, draw, {
                "bow_draw_progress": 1,
                "bow_full_draw": true,
                "bow_spread_degrees": 0.28
            });
        var wide = sight.tickGap;
        overlay.status = full;
        verify(sight.tickGap < wide);
        verify(!sight.onTarget);
        verify(prompt.visible);
        var release = prompt.text;
        overlay.status = Object.assign({}, full, {
                "aim_candidate_in_range": true
            });
        verify(sight.onTarget);
        compare(prompt.text, release);
        overlay.status = Object.assign({}, full, {
                "bow_hold_strained": true,
                "bow_hold_remaining": 0.42
            });
        compare(gauge.said.progress, 0.42);
        verify(prompt.text !== release && prompt.visible);
        overlay.status = {
            "weapon_stance": "bow",
            "bow_relaxed": true
        };
        verify(gauge.said.relaxed && prompt.visible);
        overlay.status = {
            "weapon_stance": "bow"
        };
        tryVerify(function () {
                return !gauge.visible;
            }, 500);
        host.destroy();
    }

    function test_bow_release_only_marks_a_real_shot_and_never_a_hit() {
        var host = makeOverlay(1280, 720, {
                "id": 8,
                "weapon_stance": "bow",
                "bow_shot_sequence": 1,
                "bow_drawing": true
            });
        var overlay = host.overlay;
        var sight = findChild(overlay, "rpgCrosshair");
        var hit = findChild(overlay, "rpgHitMarker");
        var gauge = findChild(overlay, "rpgBowDrawRing");
        overlay.status = {
            "id": 8,
            "weapon_stance": "bow",
            "bow_shot_sequence": 1
        };
        compare(sight.kick, 0);
        verify(!gauge.says);
        overlay.status = {
            "id": 8,
            "weapon_stance": "bow",
            "bow_shot_sequence": 2
        };
        verify(sight.kick > 0);
        verify(!hit.visible);
        tryCompare(sight, "kick", 0, 500);
        overlay.status = {
            "id": 9,
            "weapon_stance": "bow",
            "bow_shot_sequence": 4
        };
        compare(sight.kick, 0);
        host.destroy();
    }

    function test_lock_on_clears_the_help_and_preserves_a_bow_sight() {
        var host = makeOverlay(1280, 720, quietStatus());
        var overlay = host.overlay;
        overlay.visible = false;
        overlay.visible = true;
        var strip = findChild(overlay, "rpgControlsStrip");
        var sight = findChild(overlay, "rpgCrosshair");
        tryVerify(function () {
                return strip.visible;
            });
        overlay.status = Object.assign(quietStatus(), {
                "focus_marker_locked": true
            });
        tryVerify(function () {
                return !strip.visible;
            }, 500, "the controls clear as combat begins");
        tryVerify(function () {
                return !sight.visible;
            }, 500);
        overlay.status = Object.assign(quietStatus(), {
                "focus_marker_locked": true,
                "weapon_stance": "bow",
                "bow_spread_degrees": 3.2
            });
        tryVerify(function () {
                return sight.visible;
            }, 500);
        compare(sight.tickGap, overlay.bowSpreadPixels);
        host.destroy();
    }

    function test_each_state_flag_raises_at_most_one_new_element(data) {
        var host = makeOverlay(1280, 720, quietStatus());
        var overlay = host.overlay;
        var baseline = visibleDirectChildCount(overlay);
        var raised = quietStatus();
        raised[data.flag] = true;
        overlay.status = raised;
        var lit = settledExtraElements(overlay, baseline, 1, 600);
        verify(lit <= 1, data.flag + " lights " + lit + " new overlay elements; " + "one state may only raise one signal");
        host.destroy();
    }

    function test_ability_keys_follow_the_bindings() {
        var status = quietStatus();
        status["aura_available"] = true;
        status["aura_ready"] = true;
        status["rally_ready"] = true;
        var host = makeOverlay(1280, 720, status);
        var overlay = host.overlay;
        var actions = ["commander.special_action", "commander.ability_vanguard_rush", "commander.ability_second_wind", "commander.ability_aura", "commander.rally"];
        for (var i = 0; i < actions.length; ++i) {
            var stone = findChild(overlay, "rpgAbilityTile_" + actions[i]);
            verify(stone !== null, actions[i] + " has no stone");
            compare(stone.small_words, InputBindings.display_shortcut_for(actions[i]), actions[i] + " advertises a key the player did not bind");
        }
        host.destroy();
    }

    function test_the_aura_stone_needs_an_aura() {
        var host = makeOverlay(1280, 720, quietStatus());
        verify(findChild(host.overlay, "rpgAbilityTile_commander.ability_aura") === null, "a commander without an aura has a stone for it");
        host.destroy();
    }

    function test_a_refused_attack_says_the_commander_is_winded() {
        var status = quietStatus();
        status["last_input_outcome"] = 2;
        status["last_input_outcome_age"] = 0.5;
        var host = makeOverlay(1280, 720, status);
        var overlay = host.overlay;
        var label = findChild(overlay, "rpgStaminaMeter");
        verify(label !== null, "the stamina stone is missing");
        compare(label.words, qsTr("Stamina"), "an old refusal must clear");
        var refused = quietStatus();
        refused["last_input_outcome"] = 2;
        refused["last_input_outcome_age"] = 0.0;
        overlay.status = refused;
        wait(30);
        compare(label.words, qsTr("Winded"), "a fresh stamina refusal gave no feedback");
        host.destroy();
    }

    function test_a_winded_commander_is_called_winded_until_his_breath_is_back() {
        var status = quietStatus();
        status["winded"] = true;
        status["stamina_ratio"] = 0.2;
        var host = makeOverlay(1280, 720, status);
        var label = findChild(host.overlay, "rpgStaminaMeter");
        verify(label !== null, "stamina label is missing");
        compare(label.words, qsTr("Winded"), "nothing tells the player why the commander will not run");
        var rested = quietStatus();
        rested["winded"] = false;
        host.overlay.status = rested;
        wait(30);
        compare(label.words, qsTr("Stamina"), "he has his breath back and is still called winded");
        host.destroy();
    }

    function test_too_little_stamina_for_movement_marks_the_meter() {
        var host = makeOverlay(1280, 720, Object.assign(quietStatus(), {
                    "refusal_sequence": 0
                }));
        var overlay = host.overlay;
        var label = findChild(overlay, "rpgStaminaMeter");
        overlay.status = Object.assign(quietStatus(), {
                "refusal_sequence": 1,
                "refusal_action": "commander.dodge"
            });
        tryCompare(label, "words", qsTr("Winded"));
        tryCompare(label, "words", qsTr("Stamina"), 1500);
        overlay.status = Object.assign(quietStatus(), {
                "refusal_sequence": 2,
                "refusal_action": "commander.jump"
            });
        tryCompare(label, "words", qsTr("Winded"));
        host.destroy();
    }

    function test_his_guard_breaks_piece_by_piece() {
        var host = makeOverlay(1280, 720, quietStatus());
        var overlay = host.overlay;
        var guard = findChild(overlay, "rpgPostureBar");
        var said = [];
        [0, 0.3, 0.6, 0.9].forEach(strain => {
                overlay.status = Object.assign(quietStatus(), {
                        "posture_ratio": strain
                    });
                said.push(guard.small_words);
            });
        compare(said, ["sound", "cracked", "cracked", "almost broken"]);
        verify(guard.pressing, "a guard about to break is written in red");
        overlay.status = Object.assign(quietStatus(), {
                "guard_broken": true
            });
        compare(guard.small_words, "broken");
        host.destroy();
    }

    function test_an_ability_pressed_on_cooldown_flashes_its_tile() {
        var status = quietStatus();
        status["second_wind_ready"] = false;
        status["second_wind_cooldown"] = 8.0;
        status["second_wind_cooldown_remaining"] = 5.0;
        status["refusal_sequence"] = 3;
        status["refusal_action"] = "commander.ability_second_wind";
        var host = makeOverlay(1280, 720, status);
        var overlay = host.overlay;
        var tile = findChild(overlay, "rpgAbilityTile_commander.ability_second_wind");
        var rush = findChild(overlay, "rpgAbilityTile_commander.ability_vanguard_rush");
        verify(tile !== null && rush !== null, "ability tiles are missing");
        compare(tile.denied, 0.0, "an old refusal must not flash on entry");
        var refused = quietStatus();
        refused["second_wind_ready"] = false;
        refused["second_wind_cooldown"] = 8.0;
        refused["second_wind_cooldown_remaining"] = 4.9;
        refused["refusal_sequence"] = 4;
        refused["refusal_action"] = "commander.ability_second_wind";
        overlay.status = refused;
        wait(30);
        verify(tile.denied > 0.0, "pressing an ability on cooldown gave no feedback");
        compare(rush.denied, 0.0, "the refusal flashed the wrong tile");
        host.destroy();
    }

    function test_a_skill_counts_only_while_it_rests() {
        var status = quietStatus();
        status["second_wind_ready"] = false;
        status["second_wind_cooldown"] = 8.0;
        status["second_wind_cooldown_remaining"] = 5.0;
        status["vanguard_rush_ready"] = false;
        status["vanguard_rush_cooldown_remaining"] = 0.0;
        var host = makeOverlay(1280, 720, status);
        var resting = findChild(host.overlay, "rpgAbilityTile_commander.ability_second_wind");
        var out_of_place = findChild(host.overlay, "rpgAbilityTile_commander.ability_vanguard_rush");
        verify(resting !== null && out_of_place !== null, "skills are missing");
        verify(resting.small_words.includes("5"), "a skill at rest shows no time");
        verify(!resting.possible && !out_of_place.possible);
        compare(out_of_place.small_words, out_of_place.shortcut, "a skill that has no use in the howdah counts down from nothing");
        compare(out_of_place.share, 0);
        host.destroy();
    }

    function test_an_aura_shows_how_long_it_lasts() {
        var host = makeOverlay(1280, 720, Object.assign(quietStatus(), {
                    "aura_available": true,
                    "aura_ready": false,
                    "aura_active": true,
                    "aura_remaining": 6.0,
                    "aura_duration": 12.0
                }));
        var aura = findChild(host.overlay, "rpgAbilityTile_commander.ability_aura");
        verify(aura.chosen && aura.possible);
        compare(aura.share, 0.5);
        verify(aura.small_words.includes("6"));
        host.destroy();
    }

    function test_a_lock_on_with_nothing_in_reach_says_so() {
        var status = quietStatus();
        status["refusal_sequence"] = 0;
        var host = makeOverlay(1280, 720, status);
        var overlay = host.overlay;
        var toast = findChild(overlay, "rpgModeToast");
        verify(toast !== null, "mode toast is missing");
        var refused = quietStatus();
        refused["refusal_sequence"] = 1;
        refused["refusal_action"] = "commander.cycle_lock_on";
        overlay.status = refused;
        tryVerify(function () {
                return toast.visible && toast.text.indexOf("TARGET") >= 0;
            }, 1000, "a lock-on with nothing in reach gave no feedback");
        host.destroy();
    }

    function test_a_camera_toggle_is_announced() {
        var status = quietStatus();
        status["has_commander"] = true;
        status["camera_mode"] = "Chase";
        var host = makeOverlay(1280, 720, status);
        var overlay = host.overlay;
        var toast = findChild(overlay, "rpgModeToast");
        verify(toast !== null, "mode toast is missing");
        verify(!toast.visible, "the toast must stay quiet until something changes");
        var close = quietStatus();
        close["has_commander"] = true;
        close["camera_mode"] = "Close";
        overlay.status = close;
        tryVerify(function () {
                return toast.visible && toast.text.indexOf("CLOSE") >= 0;
            }, 1000, "switching to the close camera gave no feedback");
        host.destroy();
    }

    function test_entering_direct_control_names_the_keys() {
        var host = makeOverlay(1280, 720, quietStatus());
        var overlay = host.overlay;
        var strip = findChild(overlay, "rpgControlsStrip");
        verify(strip !== null, "controls strip is missing");
        overlay.visible = false;
        overlay.visible = true;
        tryVerify(function () {
                return strip.visible && strip.opacity > 0.5;
            }, 1000, "entering direct control did not show the controls");
        var r = rectIn(overlay, strip);
        verify(r.left >= 0 && r.right <= overlay.width, "the controls strip overflows the viewport");
        verify(strip.width > 100, "the controls strip collapsed");
        verify(strip.entries.length <= 6, "the screen is not a manual");
        tryVerify(function () {
                return !strip.visible;
            }, 7000, "the basics should clear once he has had time to read them");
        host.destroy();
    }

    function test_traversal_hints_follow_live_bindings() {
        var host = makeOverlay(1280, 720, quietStatus());
        var strip = findChild(host.overlay, "rpgControlsStrip");
        function keyFor(label) {
            for (var i = 0; i < strip.entries.length; ++i) {
                if (strip.entries[i][1] === qsTranslate("RpgFpvOverlay", label))
                    return strip.entries[i][0];
            }
            return "";
        }
        var action = "commander.jump";
        var original = InputBindings.shortcut_for(action);
        try {
            compare(strip.entries.length, 0, "open ground offers nothing");
            verify(InputBindings.assign(action, "Mouse Forward", 0));
            var jump = InputBindings.display_shortcut_for(action);
            host.overlay.status = Object.assign(quietStatus(), {
                    "jump_offered": true
                });
            compare(strip.entries.length, 1, "one key, and one name for it");
            compare(keyFor("Jump"), jump);
            tryVerify(function () {
                    return strip.visible;
                }, 500);
            host.overlay.status = quietStatus();
            compare(strip.entries.length, 0);
            tryVerify(function () {
                    return !strip.visible;
                }, 500, "past the wall the hint goes");
        } finally {
            InputBindings.assign(action, original, 0);
            host.destroy();
        }
    }

    function labelsOf(strip) {
        return strip.entries.map(function (entry) {
                return entry[1];
            });
    }

    function ridingStatus(animal) {
        return Object.assign(quietStatus(), {
                "mount": animal,
                "mount_id": 7,
                "mount_health_ratio": 0.6
            });
    }

    function test_an_animal_in_reach_shows_the_key_to_ride_it() {
        var host = makeOverlay(1280, 720, quietStatus());
        var strip = findChild(host.overlay, "rpgControlsStrip");
        compare(strip.entries.length, 0);
        host.overlay.status = Object.assign(quietStatus(), {
                "ride_offered": "horse",
                "jump_offered": true
            });
        compare(strip.entries.length, 1, "one offer at a time");
        compare(strip.entries[0][0], InputBindings.display_shortcut_for("commander.ride"));
        compare(strip.entries[0][1], qsTranslate("RpgFpvOverlay", "Ride the horse"));
        host.overlay.status = Object.assign(quietStatus(), {
                "ride_offered": "elephant"
            });
        compare(strip.entries[0][1], qsTranslate("RpgFpvOverlay", "Ride the elephant"));
        host.overlay.status = Object.assign(quietStatus(), {
                "ride_offered": "boat"
            });
        compare(strip.entries[0][1], qsTranslate("RpgFpvOverlay", "Take the boat"));
        host.destroy();
    }

    function test_the_basics_do_not_come_back_once_something_else_was_said() {
        var host = makeOverlay(1280, 720, quietStatus());
        var overlay = host.overlay;
        var strip = findChild(overlay, "rpgControlsStrip");
        overlay.visible = false;
        overlay.visible = true;
        verify(strip.entries.length > 1, "entering direct control did not show the controls");
        overlay.status = Object.assign(quietStatus(), {
                "ride_offered": "horse"
            });
        compare(strip.entries.length, 1);
        overlay.status = quietStatus();
        compare(strip.entries.length, 0, "he is getting on: nothing to read now");
        host.destroy();
    }

    function test_taking_the_reins_names_the_keys_that_work_up_there() {
        var host = makeOverlay(1280, 720, quietStatus());
        var overlay = host.overlay;
        var strip = findChild(overlay, "rpgControlsStrip");
        overlay.status = ridingStatus("boat");
        compare(labelsOf(strip), ["Row hard", "Go ashore"].map(function (label) {
                    return qsTranslate("RpgFpvOverlay", label);
                }));
        overlay.status = ridingStatus("horse");
        compare(labelsOf(strip), ["Gallop", "Jump", "Spur", "Get off"].map(function (label) {
                    return qsTranslate("RpgFpvOverlay", label);
                }));
        overlay.status = ridingStatus("elephant");
        compare(labelsOf(strip), ["Stamp", "Run", "Get off"].map(function (label) {
                    return qsTranslate("RpgFpvOverlay", label);
                }), "an elephant does not jump");
        overlay.status = Object.assign(ridingStatus("elephant"), {
                "weapon_stance": "bow"
            });
        compare(labelsOf(strip)[0], qsTranslate("RpgFpvOverlay", "Draw, release to shoot"));
        tryVerify(function () {
                return strip.entries.length === 0;
            }, 7000, "the keys should clear once he has had time to read them");
        overlay.status = Object.assign(ridingStatus("horse"), {
                "refusal_sequence": 1,
                "refusal_action": "commander.dodge"
            });
        compare(overlay.staminaDenied, 0.0, "it is not his breath that is wanting");
        compare(strip.entries.length, 4, "a key that does nothing up there shows those that do");
        overlay.status = quietStatus();
        compare(strip.entries.length, 0, "back on his feet he needs none of it");
        host.destroy();
    }

    function test_the_animal_under_him_has_its_own_stone() {
        var host = makeOverlay(1280, 720, quietStatus());
        var overlay = host.overlay;
        var stone = findChild(overlay, "rpgMountBar");
        verify(stone !== null, "the stone of the animal is missing");
        verify(!stone.visible, "on foot there is nothing to show");
        overlay.status = ridingStatus("horse");
        verify(stone.visible);
        compare(stone.words, "Horse");
        compare(stone.small_words, "60%");
        overlay.status = ridingStatus("elephant");
        compare(stone.words, "Elephant");
        host.destroy();
    }

    function test_with_nothing_to_ride_the_key_says_so() {
        var host = makeOverlay(1280, 720, Object.assign(quietStatus(), {
                    "refusal_sequence": 0
                }));
        var toast = findChild(host.overlay, "rpgModeToast");
        host.overlay.status = Object.assign(quietStatus(), {
                "refusal_sequence": 1,
                "refusal_action": "commander.ride"
            });
        tryVerify(function () {
                return toast.visible && toast.text === qsTranslate("RpgFpvOverlay", "NOTHING TO RIDE IN REACH");
            }, 1000, "the key gave no answer");
        host.destroy();
    }

    function test_combat_hints_follow_the_equipped_weapon() {
        var status = quietStatus();
        status.weapon_stance = "bow";
        var host = makeOverlay(1280, 720, status);
        var strip = findChild(host.overlay, "rpgControlsStrip");
        host.overlay.visible = false;
        host.overlay.visible = true;
        compare(strip.entries[0][1], qsTranslate("RpgFpvOverlay", "Draw, release to shoot"));
        status.weapon_stance = "melee";
        host.overlay.status = status;
        compare(strip.entries[0][1], qsTranslate("RpgFpvOverlay", "Strike"));
        host.destroy();
    }

    function weaponIcon(kind, glow) {
        return {
            "valid": true,
            "kind": kind,
            "length": kind === "spear" ? 1.2 : (kind === "bow" ? 1.1 : 0.84),
            "width": kind === "spear" ? 0.04 : 0.072,
            "guard": 0.12,
            "curve": kind === "bow" ? 0.25 : 0.02,
            "mid": 1.12,
            "tip": 0.16,
            "taper": 0.62,
            "pommel": 0.045,
            "head": 0.2,
            "recurve": 1.2,
            "hooked": false,
            "spikes": false,
            "primary": "#b8bac4",
            "secondary": "#5c3a1f",
            "glow": glow || ""
        };
    }

    function weaponStats(damage, delta, trend) {
        return [{
                "key": "damage",
                "label": "Damage",
                "value": String(damage),
                "delta": delta,
                "bar": 0.6,
                "trend": trend
            }, {
                "key": "reach",
                "label": "Reach",
                "value": "2.1 m",
                "delta": "",
                "bar": 0.5,
                "trend": 0
            }, {
                "key": "speed",
                "label": "Swing time",
                "value": "1.10 s",
                "delta": "",
                "bar": 0.5,
                "trend": 0
            }];
    }

    function weapon(key, name, extra) {
        var item = {
            "key": key,
            "id": key,
            "name": name,
            "family": "sword",
            "family_label": "Sword",
            "slot": "melee",
            "tier": "ordinary",
            "tier_label": "Ordinary",
            "tier_rank": 0,
            "magic": "",
            "magic_label": "",
            "magic_text": "",
            "magic_color": "",
            "description": "A plain blade.",
            "equipped": false,
            "is_new": false,
            "serial": 1,
            "compared": true,
            "stats": weaponStats(30, "", 0),
            "icon": weaponIcon("sword", "")
        };
        for (var k in extra)
            item[k] = extra[k];
        return item;
    }

    function equipmentStatus(open) {
        var status = quietStatus();
        status["has_commander"] = true;
        status["equipment_bag_open"] = open;
        var inHand = weapon("issue/gladius", "Gladius Hispaniensis", {
                "equipped": true,
                "compared": false
            });
        status["equipment"] = {
            "available": true,
            "capacity": 12,
            "count": 3,
            "full": false,
            "unseen": 1,
            "newest_serial": 3,
            "nearby": {},
            "slots": [{
                    "slot": "melee",
                    "slot_label": "Sword",
                    "usable": true,
                    "filled": true,
                    "item": inHand
                }, {
                    "slot": "ranged",
                    "slot_label": "Bow",
                    "usable": false,
                    "filled": false,
                    "item": {}
                }],
            "bag": [weapon("m/commander/2/7/melee", "Ember-forged Iberian Falcata", {
                        "tier": "rare",
                        "tier_label": "Rare",
                        "magic": "fire",
                        "magic_label": "Fire",
                        "magic_color": "#ff6b14",
                        "magic_text": "Sets the struck alight for 3 s.",
                        "is_new": true,
                        "serial": 3,
                        "stats": weaponStats(36, "+6", 1),
                        "icon": weaponIcon("sword", "#ff6b14")
                    }), weapon("m/shrine/z1", "Sarissa of the Long Phalanx", {
                        "family": "spear",
                        "family_label": "Spear",
                        "compared": false,
                        "serial": 2,
                        "icon": weaponIcon("spear", "")
                    }), weapon("m/commander/2/9/melee", "Venomed Gallic Long Sword With A Name Far Too Long For Any Card To Hold", {
                        "tier": "improved",
                        "tier_label": "Improved",
                        "magic": "poison",
                        "magic_label": "Venom",
                        "magic_color": "#73f240",
                        "serial": 1,
                        "stats": weaponStats(27, "−3", -1)
                    })]
        };
        return status;
    }

    function openPanel(w, h) {
        var host = makeOverlay(w, h, equipmentStatus(false));
        var bag = findChild(host.overlay, "rpgEquipmentBag");
        verify(bag !== null, "the equipment panel is missing");
        verify(!bag.visible, "the panel is shut until the player opens it");
        host.overlay.status = equipmentStatus(true);
        tryVerify(function () {
                return bag.visible && bag.opacity > 0.9;
            }, 1000, "opening the panel showed nothing");
        return host;
    }

    function test_the_equipment_panel_fits_every_screen_data() {
        return [{
                "tag": "720p",
                "w": 1280,
                "h": 720
            }, {
                "tag": "1080p",
                "w": 1920,
                "h": 1080
            }, {
                "tag": "ultrawide",
                "w": 2560,
                "h": 1080
            }, {
                "tag": "4k",
                "w": 3840,
                "h": 2160
            }];
    }

    function test_the_equipment_panel_fits_every_screen(data) {
        var host = openPanel(data.w, data.h);
        var overlay = host.overlay;
        var bag = findChild(overlay, "rpgEquipmentBag");
        var r = rectIn(overlay, bag);
        verify(r.left >= 0 && r.right <= overlay.width && r.top >= 0 && r.bottom <= overlay.height, "the panel overflows the viewport");
        var details = findChild(overlay, "rpgEquipmentDetails");
        var pack = findChild(overlay, "rpgEquipmentPack");
        var hands = findChild(overlay, "rpgEquipmentHands");
        var rd = rectIn(overlay, details);
        var rp = rectIn(overlay, pack);
        var rh = rectIn(overlay, hands);
        verify(!overlaps(rd, rp) && !overlaps(rh, rp) && !overlaps(rh, rd), "the panel's columns overlap");
        verify(rp.right - rp.left >= 120, "the pack has no room for a card");
        host.destroy();
    }

    function test_the_panel_opens_on_the_new_weapon_and_shows_its_numbers() {
        var host = openPanel(1920, 1080);
        var bag = findChild(host.overlay, "rpgEquipmentBag");
        compare(bag.selectedKey, "m/commander/2/7/melee", "the new weapon is the one shown first");
        compare(findChild(host.overlay, "rpgEquipmentDetailName").text, "Ember-forged Iberian Falcata");
        var damage = findChild(host.overlay, "rpgEquipmentStat_damage");
        verify(damage !== null, "the damage line is missing");
        var texts = [];
        for (var i = 0; i < damage.children.length; ++i) {
            if (damage.children[i].text !== undefined)
                texts.push(damage.children[i].text);
        }
        verify(texts.indexOf("36") >= 0, "the damage the simulation reports is printed: " + texts);
        verify(texts.indexOf("▲ +6") >= 0, "the gain over the weapon in hand is marked: " + texts);
        var badge = findChild(host.overlay, "rpgEquipmentNewBadge");
        verify(badge !== null && badge.visible, "the new weapon is marked new");
        host.destroy();
    }

    function test_equipping_asks_the_commander() {
        var host = openPanel(1920, 1080);
        var bag = findChild(host.overlay, "rpgEquipmentBag");
        var equipped = [];
        bag.equipRequested.connect(function (key) {
                equipped.push(key);
            });
        var button = findChild(host.overlay, "rpgEquipmentEquip");
        mouseClick(button);
        compare(equipped, ["m/commander/2/7/melee"]);
        bag.select("m/shrine/z1");
        mouseClick(button);
        compare(equipped, ["m/commander/2/7/melee", "m/shrine/z1"], "any weapon of the pack fits his hand");
        bag.select("issue/gladius");
        bag.equip_selected();
        compare(equipped.length, 2, "the weapon in hand is not sent again");
        compare(findChild(host.overlay, "rpgEquipmentFeedback").text, "Already in hand.");
        bag.select("m/shrine/z1");
        var dropped = [];
        bag.dropRequested.connect(function (key) {
                dropped.push(key);
            });
        mouseClick(findChild(host.overlay, "rpgEquipmentDrop"));
        compare(dropped, ["m/shrine/z1"]);
        host.destroy();
    }

    function test_the_keyboard_walks_the_panel_and_equips() {
        var host = makeOverlay(1920, 1080, equipmentStatus(false));
        var overlay = host.overlay;
        verify(!overlay.equipment_key("navigate", 1, 0), "a shut panel takes no keys, so they move the commander");
        overlay.status = equipmentStatus(true);
        var bag = findChild(overlay, "rpgEquipmentBag");
        tryVerify(function () {
                return bag.visible;
            }, 1000);
        compare(bag.selectedKey, "m/commander/2/7/melee");
        verify(overlay.equipment_key("navigate", 1, 0));
        compare(bag.selectedKey, "m/shrine/z1", "right steps along the pack");
        overlay.equipment_key("navigate", -1, 0);
        overlay.equipment_key("navigate", -1, 0);
        compare(bag.selectedKey, "issue/gladius", "left from the first column reaches the weapon in hand");
        overlay.equipment_key("navigate", 0, 1);
        compare(bag.selectedKey, "issue/gladius", "nothing below an empty hand slot");
        overlay.equipment_key("navigate", 1, 0);
        compare(bag.selectedKey, "m/commander/2/7/melee", "right from the hand goes back into the pack");
        var equipped = [];
        bag.equipRequested.connect(function (key) {
                equipped.push(key);
            });
        var dropped = [];
        bag.dropRequested.connect(function (key) {
                dropped.push(key);
            });
        overlay.equipment_key("equip", 0, 0);
        compare(equipped, ["m/commander/2/7/melee"], "Enter equips the selection");
        overlay.equipment_key("navigate", 1, 0);
        overlay.equipment_key("drop", 0, 0);
        compare(dropped, ["m/shrine/z1"], "Delete drops the selection");
        host.destroy();
    }

    function test_the_pack_is_not_rebuilt_by_a_poll_that_changes_nothing() {
        var host = openPanel(1920, 1080);
        var bag = findChild(host.overlay, "rpgEquipmentBag");
        var before = bag.bag;
        var card = findChild(host.overlay, "rpgEquipmentCard_0");
        host.overlay.status = equipmentStatus(true);
        verify(bag.bag === before, "an identical poll replaced the pack model");
        verify(findChild(host.overlay, "rpgEquipmentCard_0") === card, "an identical poll rebuilt a card");
        host.destroy();
    }

    function test_a_full_pack_and_an_empty_one_say_so() {
        var status = equipmentStatus(true);
        status.equipment.full = true;
        status.equipment.count = 12;
        var host = makeOverlay(1920, 1080, status);
        var capacity = findChild(host.overlay, "rpgEquipmentCapacity");
        verify(capacity.text.indexOf("12 / 12") >= 0, "the pack count is shown");
        status = equipmentStatus(true);
        status.equipment.bag = [];
        status.equipment.count = 0;
        host.overlay.status = status;
        tryVerify(function () {
                return findChild(host.overlay, "rpgEquipmentEmptyPack").visible;
            }, 1000, "an empty pack says how to fill it");
        host.destroy();
    }

    function test_walking_past_loot_keeps_the_icon_and_last_name() {
        var status = equipmentStatus(false);
        status.equipment.nearby = {
            "name": "Hasta",
            "tier": "ordinary",
            "family_label": "Spear",
            "tier_label": "Ordinary",
            "distance": 5,
            "in_reach": false,
            "icon": weaponIcon("spear", "")
        };
        var host = makeOverlay(1280, 720, status);
        var prompt = findChild(host.overlay, "rpgTakePrompt");
        var originalIcon = prompt.nearbyIcon;
        var closer = JSON.parse(JSON.stringify(status));
        closer.equipment.nearby.distance = 2;
        host.overlay.status = closer;
        compare(prompt.nearby.distance, 2);
        verify(prompt.nearbyIcon === originalIcon);
        host.overlay.status = equipmentStatus(false);
        compare(prompt.nearby.name, "Hasta");
        tryCompare(prompt, "visible", false, 1000);
        host.destroy();
    }

    function test_a_weapon_nearby_is_named_and_the_take_key_shown_in_reach() {
        var status = equipmentStatus(false);
        status.equipment.nearby = {
            "name": "Frost-bitten Hasta",
            "tier": "improved",
            "tier_label": "Improved",
            "family_label": "Spear",
            "magic_label": "Frost",
            "magic_color": "#8cd9ff",
            "distance": 1.2,
            "in_reach": true,
            "reserved": false,
            "icon": weaponIcon("spear", "#8cd9ff")
        };
        var host = makeOverlay(1280, 720, status);
        var prompt = findChild(host.overlay, "rpgTakePrompt");
        tryVerify(function () {
                return prompt.visible && prompt.opacity > 0.9;
            }, 1000, "a weapon within reach is offered");
        verify(prompt.inReach, "the prompt knows the weapon is within reach");
        var badge = findChild(host.overlay, "rpgNewWeaponBadge");
        tryVerify(function () {
                return badge.visible;
            }, 1000, "an unseen weapon in the pack is announced");
        host.overlay.status = equipmentStatus(true);
        tryVerify(function () {
                return !badge.visible;
            }, 1000, "the badge goes once the pack is open");
        host.destroy();
    }

    function careerStatus(open) {
        var status = equipmentStatus(open);
        status.equipment.unseen = 0;
        var skills = [];
        for (var i = 0; i < 6; ++i)
            skills.push({
                    "id": "skill-" + i,
                    "name": "Skill " + i,
                    "description": "Stronger attacks.",
                    "learned": false,
                    "available": i < 3,
                    "requires": i < 3 ? "" : "Skill " + (i - 3)
                });
        status.equipment.progress = {
            "level": 2,
            "xp": 15,
            "next_xp": 60,
            "points": 1,
            "skills": open ? skills : []
        };
        status.equipment.market = {
            "name": "Emporium",
            "greeting": "A sword for the road?",
            "gold": 150,
            "x": 0,
            "z": 4,
            "dist": 4,
            "in_reach": true,
            "offers": open ? [{
                    "id": "sword",
                    "name": "Gladius",
                    "icon": weaponIcon("sword", ""),
                    "price": 100,
                    "owned": false,
                    "available": true
                }] : []
        };
        return status;
    }

    function test_xp_feedback_combines_hits_across_a_level_and_resets_on_handoff() {
        function at(id, level, xp, total) {
            var state = careerStatus(false);
            state.id = id;
            state.equipment.progress.level = level;
            state.equipment.progress.xp = xp;
            state.equipment.progress.total_xp = total;
            return state;
        }
        var host = makeOverlay(800, 600, at(7, 2, 54, 94));
        var overlay = host.overlay;
        var label = findChild(overlay, "rpgLevel");
        compare(label.text, "Level 2");
        overlay.status = at(7, 2, 58, 98);
        compare(label.text, "+4 XP");
        overlay.status = at(7, 3, 18, 118);
        compare(label.text, "+24 XP");
        overlay.status = at(7, 3, 18, 118);
        compare(label.text, "+24 XP");
        overlay.status = at(9, 4, 10, 190);
        compare(label.text, "Level 4");
        overlay.status = at(9, 4, 14, 194);
        compare(label.text, "+4 XP");
        overlay.status = at(9, 2, 0, 40);
        compare(label.text, "Level 2");
        host.destroy();
    }

    function test_level_and_market_feedback() {
        var host = makeOverlay(1280, 720, careerStatus(false));
        var overlay = host.overlay;
        var toast = findChild(overlay, "rpgModeToast");
        verify(!toast.visible);
        var prompt = findChild(overlay, "rpgMerchantPrompt");
        verify(prompt.visible);
        var status = careerStatus(false);
        status.equipment.progress.level++;
        status.equipment.market.in_reach = false;
        overlay.status = status;
        tryVerify(function () {
                return !prompt.visible;
            }, 500);
        tryVerify(function () {
                return toast.visible && toast.text.indexOf("LEVEL 3") >= 0;
            });
        verify(toast.won, "a level is said larger than a changed camera");
        host.destroy();
    }

    function test_market_bearing_gives_way_to_trade_and_district_on_arrival() {
        var status = careerStatus(false);
        status.self_valid = true;
        status.self_x = 0;
        status.self_z = 0;
        status.view_yaw = 0;
        status.equipment.market.in_reach = false;
        status.equipment.market.z = 15;
        status.equipment.market.dist = 15;
        var host = makeOverlay(1280, 720, status);
        var overlay = host.overlay;
        var strip = findChild(overlay, "rpgBearingStrip");
        var label = findChild(overlay, "rpgBearingCaptionLabel");
        compare(strip.bearings.length, 1);
        compare(strip.bearings[0].kind, "market");
        compare(strip.bearings[0].bearing, 0);
        compare(strip.bearings[0].distance, 15);
        verify(label.text.indexOf("Merchant") >= 0);
        var arrived = careerStatus(false);
        arrived.self_valid = true;
        arrived.district = "emporium_quay";
        overlay.status = arrived;
        compare(strip.bearings.length, 0);
        tryVerify(function () {
                return findChild(overlay, "rpgMerchantPrompt").visible;
            }, 500);
        tryVerify(function () {
                return label.visible && label.text === "Emporium quay";
            });
        host.destroy();
    }

    function test_skill_tree_requires_a_parent_and_waits_for_the_order() {
        var host = makeOverlay(1280, 720, careerStatus(true));
        var overlay = host.overlay;
        var learned = [];
        var dropped = [];
        overlay.commander = {
            "learn_skill": key => learned.push(key),
            "drop_item": key => dropped.push(key)
        };
        mouseClick(findChild(overlay, "rpgBagTab_1"));
        var child = findChild(overlay, "rpgOrder_4");
        verify(child.blocked);
        compare(child.text, "Requires Skill 1");
        overlay.equipment_key("navigate", 1, 0);
        overlay.equipment_key("navigate", 0, 1);
        overlay.equipment_key("equip", 0, 0);
        overlay.equipment_key("drop", 0, 0);
        compare(learned.length, 0);
        compare(dropped.length, 0);
        overlay.equipment_key("navigate", 0, -1);
        overlay.equipment_key("equip", 0, 0);
        compare(learned, ["skill-1"]);
        verify(child.blocked);
        var status = careerStatus(true);
        status.equipment.progress.skills[1].learned = true;
        status.equipment.progress.skills[1].available = false;
        status.equipment.progress.skills[4].available = true;
        overlay.status = status;
        verify(!child.blocked);
        compare(findChild(overlay, "rpgOrder_1").text, "Learned");
        host.destroy();
    }

    function test_the_bag_opens_on_what_there_is_to_do_data() {
        return [{
                "tag": "at a stall",
                "stall": true,
                "unseen": 1,
                "points": 1,
                "page": 2
            }, {
                "tag": "with a new weapon",
                "stall": false,
                "unseen": 1,
                "points": 1,
                "page": 0
            }, {
                "tag": "with a point to spend",
                "stall": false,
                "unseen": 0,
                "points": 1,
                "page": 1
            }, {
                "tag": "with nothing new",
                "stall": false,
                "unseen": 0,
                "points": 0,
                "page": 0
            }];
    }

    function test_the_bag_opens_on_what_there_is_to_do(data) {
        var host = makeOverlay(1280, 720, careerStatus(false));
        var bag = findChild(host.overlay, "rpgEquipmentBag");
        var status = careerStatus(true);
        status.equipment.market.in_reach = data.stall;
        status.equipment.unseen = data.unseen;
        status.equipment.progress.points = data.points;
        host.overlay.status = status;
        compare(bag.tab, data.page);
        host.destroy();
    }

    function test_the_purse_and_the_skills_confirm_an_order() {
        var host = makeOverlay(1280, 720, careerStatus(true));
        var overlay = host.overlay;
        var footer = findChild(overlay, "rpgEquipmentFeedback");
        overlay.commander = {
            "buy_weapon": key => {},
            "learn_skill": key => {}
        };
        function sell(change) {
            var status = careerStatus(true);
            status.equipment.market.offers[0].ware = "shield";
            status.equipment.market.offers[0].name = "Shield rim";
            change(status.equipment);
            overlay.status = status;
        }
        sell(equipment => {});
        mouseClick(findChild(overlay, "rpgOrder_0"));
        sell(equipment => {});
        verify(footer.text.indexOf("Bought") < 0, "nothing was paid yet");
        sell(equipment => equipment.market.gold = 50);
        compare(footer.text, "Bought · Shield rim");
        mouseClick(findChild(overlay, "rpgBagTab_1"));
        mouseClick(findChild(overlay, "rpgOrder_1"));
        sell(equipment => {});
        verify(footer.text.indexOf("Learned") < 0, "nothing was taught yet");
        sell(equipment => equipment.progress.skills[1].learned = true);
        compare(footer.text, "Learned · Skill 1");
        overlay.equipment_key("navigate", 0, 1);
        overlay.equipment_key("equip", 0, 0);
        compare(footer.text, "Requires Skill 1", "a card that cannot be taken says why");
        host.destroy();
    }

    function test_merchant_buys_only_an_available_offer_in_reach() {
        var host = makeOverlay(1280, 720, careerStatus(true));
        var overlay = host.overlay;
        var bought = [];
        overlay.commander = {
            "buy_weapon": key => bought.push(key)
        };
        mouseClick(findChild(overlay, "rpgBagTab_2"));
        verify(findChild(overlay, "rpgBalance").text.indexOf("150 gold") >= 0);
        var buy = findChild(overlay, "rpgOrder_0");
        compare(buy.text, "Buy · 100 gold");
        overlay.status = careerStatus(true);
        verify(findChild(overlay, "rpgOrder_0") === buy);
        mouseClick(buy);
        compare(bought, ["sword"]);
        var sold = careerStatus(true);
        sold.equipment.market.gold = 50;
        sold.equipment.market.offers[0].owned = true;
        sold.equipment.market.offers[0].available = false;
        sold.equipment.bag.push(weapon("market/1/sword", "Gladius", {
                    "id": "sword"
                }));
        overlay.status = sold;
        compare(buy.text, "Equip", "what he has bought here he can take in hand here");
        compare(findChild(overlay, "rpgEquipmentBag").selectedKey, "market/1/sword");
        var equipped = [];
        overlay.commander = {
            "buy_weapon": key => bought.push(key),
            "equip_item": key => equipped.push(key)
        };
        overlay.equipment_key("equip", 0, 0);
        compare(equipped, ["market/1/sword"]);
        var away = careerStatus(true);
        away.equipment.market.in_reach = false;
        overlay.status = away;
        verify(findChild(overlay, "rpgMerchantDistance").visible);
        overlay.equipment_key("equip", 0, 0);
        compare(bought.length, 1);
        host.destroy();
    }

    function test_city_bearings_follow_the_view_and_yield_to_threats() {
        var status = careerStatus(false);
        status.self_valid = true;
        status.self_x = 10;
        status.self_z = 4;
        status.view_yaw = 0;
        status.equipment.market.in_reach = false;
        var host = makeOverlay(800, 600, status);
        var overlay = host.overlay;
        var strip = findChild(overlay, "rpgBearingStrip");
        compare(strip.bearings[0].bearing, 90);
        overlay.status = Object.assign({}, status, {
                "view_yaw": 270
            });
        compare(strip.bearings[0].bearing, 0);
        overlay.missionTarget = {
            "name": "Gate",
            "world_x": 0,
            "world_z": 4
        };
        compare(strip.visibleMarks.length, 1);
        compare(strip.bearings[strip.captionIndex].kind, "objective");
        var enemy = {
            "kind": "enemy_commander",
            "bearing": 3,
            "distance": 8,
            "label": "Hannibal"
        };
        overlay.status = Object.assign({}, status, {
                "view_yaw": 270,
                "bearings": [enemy]
            });
        compare(strip.visibleMarks.length, 1);
        compare(strip.bearings[strip.captionIndex].kind, "enemy_commander");
        overlay.missionTarget = null;
        overlay.status = Object.assign({}, status, {
                "is_attacking": true,
                "bearings": [enemy]
            });
        compare(strip.bearings.length, 1);
        compare(strip.bearings[0].kind, "enemy_commander");
        host.destroy();
    }

    function test_district_names_ignore_brief_boundary_crossings() {
        var status = bearingStatus([]);
        status.district = "circus_drill";
        var host = makeOverlay(1280, 720, status);
        var label = findChild(host.overlay, "rpgBearingCaptionLabel");
        tryCompare(label, "text", "Circus drill ground", 1000);
        host.overlay.status = Object.assign({}, status, {
                "district": "palatine_garden"
            });
        compare(label.text, "Circus drill ground");
        host.overlay.status = status;
        compare(label.text, "Circus drill ground");
        host.overlay.status = Object.assign({}, status, {
                "district": "palatine_garden"
            });
        tryCompare(label, "text", "Palatine gardens", 1000);
        host.destroy();
    }

    function test_gear_feedback_waits_for_confirmed_orders() {
        var host = openPanel(1280, 720);
        var panel = findChild(host.overlay, "rpgEquipmentBag");
        var key = panel.selectedKey;
        panel.equip_selected();
        host.overlay.status = equipmentStatus(true);
        compare(panel.feedback, "");
        var equipped = equipmentStatus(true);
        var held = equipped.equipment.bag.shift();
        held.equipped = true;
        equipped.equipment.slots[0].item = held;
        host.overlay.status = equipped;
        compare(panel.selectedKey, key);
        verify(panel.feedback.indexOf(held.name) >= 0);
        panel.select(panel.bag[0].key);
        panel.drop_selected();
        compare(panel.selectedKey, panel.bag[0].key);
        compare(panel.feedback, "");
        var dropped = JSON.parse(JSON.stringify(equipped));
        dropped.equipment.bag.shift();
        host.overlay.status = dropped;
        verify(panel.feedback.indexOf("Sarissa") >= 0);
        compare(panel.selectedKey, panel.bag[0].key);
        host.destroy();
    }

    // A closed bag's status has no wares and no purse; none of that may show while it fades.
    function test_a_closing_shop_keeps_its_wares_until_it_is_gone() {
        var host = makeOverlay(1280, 720, careerStatus(true));
        var overlay = host.overlay;
        var panel = findChild(overlay, "rpgEquipmentBag");
        mouseClick(findChild(overlay, "rpgBagTab_2"));
        var balance = findChild(overlay, "rpgBalance").text;
        var closed = careerStatus(true);
        closed.equipment_bag_open = false;
        closed.equipment.market = {};
        closed.equipment.bag = [];
        overlay.status = closed;
        compare(panel.open, false);
        verify(panel.visible, "it fades rather than vanishes");
        compare(findChild(overlay, "rpgBalance").text, balance);
        verify(findChild(overlay, "rpgOrder_0") !== null);
        tryCompare(panel, "visible", false, 1000);
        compare(panel.bag.length, 0, "once it is gone it follows the status again");
        host.destroy();
    }

    function test_a_long_weapon_name_stays_clear_of_its_numbers() {
        var stock = careerStatus(true);
        stock.equipment.market.offers[0].name = "Numidian Javelin";
        stock.equipment.market.offers[0].stats = weaponStats(36, "+6", 1);
        var host = makeOverlay(540, 960, stock);
        var overlay = host.overlay;
        var panel = findChild(overlay, "rpgEquipmentBag");
        mouseClick(findChild(overlay, "rpgBagTab_2"));
        var name = findChild(overlay, "rpgOfferName_0");
        verify(name.lineCount > 1, "the name needs two lines here");
        verify(rectIn(panel, name).bottom <= rectIn(panel, findChild(overlay, "rpgOfferStat_0_damage")).top);
        host.destroy();
    }

    function test_merchant_selection_survives_switches_and_ignores_unrelated_loot() {
        var stock = careerStatus(true);
        stock.equipment.market.offers[0].stats = weaponStats(36, "+6", 1);
        stock.equipment.market.offers[0].stats.push({
                "key": "stamina",
                "label": "Stamina",
                "value": "+5%"
            });
        stock.equipment.market.offers.push({
                "id": "bow",
                "name": "Bow",
                "price": 80,
                "available": true
            });
        var host = makeOverlay(640, 480, stock);
        var overlay = host.overlay;
        var panel = findChild(overlay, "rpgEquipmentBag");
        var bought = [];
        panel.buyRequested.connect(key => bought.push(key));
        compare(panel.tab, 2);
        var damage = findChild(overlay, "rpgOfferStat_0_damage");
        verify(damage.visible);
        compare(damage.dataRow.delta, "+6");
        verify(!findChild(overlay, "rpgOfferStat_0_stamina"));
        var buy = findChild(overlay, "rpgOrder_0");
        var footer = findChild(overlay, "rpgEquipmentFeedback");
        verify(rectIn(panel, buy).bottom < rectIn(panel, footer).top);
        overlay.equipment_key("navigate", 1, 0);
        overlay.equipment_key("tab", -1, 0);
        overlay.equipment_key("tab", 1, 0);
        var updated = careerStatus(true);
        updated.equipment.market.offers = stock.equipment.market.offers.slice().reverse();
        overlay.status = updated;
        overlay.equipment_key("equip", 0, 0);
        compare(bought, ["bow"]);
        var before = panel.selectedKey;
        var otherLoot = careerStatus(true);
        otherLoot.equipment.bag.push(weapon("shrine/1", "Spear", {}));
        overlay.status = otherLoot;
        compare(panel.selectedKey, before);
        compare(panel.feedback, "");
        overlay.equipment_key("equip", 0, 0);
        compare(bought, ["bow"], "a different offer must not take the selection");
        host.destroy();
    }

    function test_short_pack_keeps_selection_in_view_across_reopening() {
        var stock = careerStatus(true);
        stock.equipment.market.in_reach = false;
        stock.equipment.progress.points = 0;
        for (var i = 3; i < 12; ++i)
            stock.equipment.bag.push(weapon("item" + i, "Sword", {}));
        stock.equipment.bag[0].is_new = false;
        var host = makeOverlay(640, 480, stock);
        var overlay = host.overlay;
        var panel = findChild(overlay, "rpgEquipmentBag");
        var hands = findChild(overlay, "rpgEquipmentHands");
        var pack = findChild(overlay, "rpgEquipmentPack");
        var footer = findChild(overlay, "rpgEquipmentFeedback");
        verify(!overlaps(rectIn(overlay, hands), rectIn(overlay, footer)));
        verify(pack.width >= 120);
        panel.select("item11");
        var shut = careerStatus(false);
        shut.equipment.slots = [];
        shut.equipment.bag = [];
        overlay.status = shut;
        overlay.status = stock;
        compare(panel.selectedKey, "item11");
        tryVerify(function () {
                var card = findChild(overlay, "rpgEquipmentCard_11");
                return card && rectIn(pack, card).bottom <= pack.height + 1;
            });
        host.destroy();
    }

    function bearingStatus(bearings) {
        var status = quietStatus();
        status["has_commander"] = true;
        status["bearings"] = bearings;
        return status;
    }

    function collectNamed(item, name, out) {
        for (var i = 0; i < item.children.length; ++i) {
            var child = item.children[i];
            if (child === null)
                continue;
            if (child.objectName === name)
                out.push(child);
            collectNamed(child, name, out);
        }
    }

    function test_the_bearing_strip_names_what_the_commander_faces() {
        var host = makeOverlay(1280, 720, bearingStatus([{
                        "kind": "enemy_commander",
                        "bearing": 3.0,
                        "distance": 41.6,
                        "label": "Hannibal Barca"
                    }, {
                        "kind": "enemy",
                        "bearing": 40.0,
                        "distance": 12.0,
                        "label": ""
                    }]));
        var overlay = host.overlay;
        var strip = findChild(overlay, "rpgBearingStrip");
        verify(strip !== null && strip.visible, "the bearing strip is missing");
        var r = rectIn(overlay, strip);
        verify(r.left >= 0 && r.right <= overlay.width && r.top >= 0, "the bearing strip overflows the viewport");
        var caption = findChild(overlay, "rpgBearingCaption");
        var label = findChild(overlay, "rpgBearingCaptionLabel");
        verify(caption !== null && label !== null, "the bearing caption is missing");
        tryVerify(function () {
                return caption.visible && label.text.indexOf("Hannibal Barca") >= 0 && label.text.indexOf("42") >= 0;
            }, 1000, "facing the enemy commander did not name him and his distance");
        overlay.status = bearingStatus([{
                    "kind": "enemy_commander",
                    "bearing": 70.0,
                    "distance": 41.6,
                    "label": "Hannibal Barca"
                }]);
        tryVerify(function () {
                return !caption.visible;
            }, 1000, "the caption stayed up for a commander the player is no longer facing");
        host.destroy();
    }

    function test_marks_behind_the_commander_wait_at_the_ends_of_the_strip() {
        var host = makeOverlay(1280, 720, bearingStatus([{
                        "kind": "army",
                        "bearing": -170.0,
                        "distance": 80.0,
                        "label": ""
                    }, {
                        "kind": "rally",
                        "bearing": 135.0,
                        "distance": 30.0,
                        "label": ""
                    }, {
                        "kind": "enemy",
                        "bearing": 0.0,
                        "distance": 9.0,
                        "label": ""
                    }]));
        var overlay = host.overlay;
        var strip = findChild(overlay, "rpgBearingStrip");
        verify(strip !== null, "the bearing strip is missing");
        var marks = [];
        collectNamed(strip, "rpgBearingMark", marks);
        compare(marks.length, 3, "every bearing gets one mark");
        tryVerify(function () {
                return marks.some(function (mark) {
                        return Math.abs(mark.x + mark.width * 0.5 - strip.width * 0.5) < 2;
                    });
            }, 1000, "the forward mark should settle under the centre");
        var centres = [];
        for (var i = 0; i < marks.length; ++i) {
            var centre = marks[i].x + marks[i].width * 0.5;
            verify(centre >= 0 && centre <= strip.width, "a mark left the strip");
            centres.push(centre);
        }
        centres.sort(function (a, b) {
                return a - b;
            });
        verify(centres[0] < strip.width * 0.1, "a mark behind on the left must sit at the left end");
        verify(Math.abs(centres[1] - strip.width * 0.5) < 2, "a mark dead ahead must sit under the centre");
        verify(centres[2] > strip.width * 0.9, "a mark behind on the right must sit at the right end");
        host.destroy();
    }

    function test_the_bearing_strip_is_hidden_without_a_commander() {
        var host = makeOverlay(1280, 720, quietStatus());
        var strip = findChild(host.overlay, "rpgBearingStrip");
        verify(strip !== null, "the bearing strip is missing");
        verify(!strip.visible, "the strip has nothing to say before the commander status arrives");
        host.destroy();
    }

    function test_empty_status_hides_zero_hp_readout_and_the_blow_vignette() {
        var host = makeOverlay(1280, 720, ({}));
        var hp = findChild(host.overlay, "rpgHealthValue");
        verify(hp !== null, "health readout is missing");
        compare(hp.text, "", "0 of 0 must not show before commander status arrives");
        var vignette = findChild(host.overlay, "rpgBlowVignette");
        verify(vignette !== null, "blow vignette is missing");
        verify(!vignette.visible, "nothing has struck the commander yet");
        host.destroy();
    }

    function struckStatus(sequence, outcome, bearing, region) {
        var status = quietStatus();
        status["has_commander"] = true;
        status["blow_sequence"] = sequence;
        status["blow_outcome"] = outcome;
        status["blow_screen_bearing"] = bearing;
        status["blow_region"] = region;
        status["blow_severity"] = 0.05;
        return status;
    }

    function test_a_blow_lights_the_side_of_the_screen_it_came_from() {
        var host = makeOverlay(1280, 720, struckStatus(4, 0, 0, 1));
        var vignette = findChild(host.overlay, "rpgBlowVignette");
        verify(!vignette.visible, "the blow record the overlay opens on is old news");
        host.overlay.status = struckStatus(5, 0, 90, 1);
        tryVerify(function () {
                return vignette.visible;
            }, 1000, "a new blow must show");
        var edge = findChild(vignette, "rpgBlowVignetteEdge");
        compare(edge.rotation, 90, "a blow from the right hand lights the right edge");
        verify(Math.abs(edge.edge * vignette.reach - 640) < 1, "the lit band must start at the right edge of a 1280 wide screen, not inside it");
        verify(Qt.colorEqual(vignette.tint, host.overlay.ember), "a blow that hurt is shown in the danger colour");
        host.overlay.status = struckStatus(6, 1, 180, 1);
        compare(edge.rotation, 180, "the next blow, from behind, lights the bottom edge");
        verify(Qt.colorEqual(vignette.tint, host.overlay.ochre), "a blocked blow is shown, but not as a wound");
        host.destroy();
    }

    function test_damage_nobody_struck_lights_every_edge() {
        var host = makeOverlay(1280, 720, struckStatus(2, 0, 0, 1));
        var burning = struckStatus(2, 0, 0, 1);
        burning["health_ratio"] = 0.8;
        host.overlay.status = burning;
        var vignette = findChild(host.overlay, "rpgBlowVignette");
        tryVerify(function () {
                return vignette.visible;
            }, 1000, "losing a fifth of his health must show");
        verify(!vignette.sided, "damage with no blow behind it has no side to point at");
        host.destroy();
    }

    function test_a_burn_tick_does_not_wipe_out_where_the_blow_came_from() {
        var host = makeOverlay(1280, 720, struckStatus(4, 0, 0, 1));
        var vignette = findChild(host.overlay, "rpgBlowVignette");
        host.overlay.status = struckStatus(5, 0, 90, 1);
        tryVerify(function () {
                return vignette.visible;
            }, 1000, "a new blow must show");
        var shown = vignette.opacity;
        var burning = struckStatus(5, 0, 90, 1);
        burning["health_ratio"] = 0.997;
        host.overlay.status = burning;
        verify(vignette.sided, "a small tick of fire must not take the screen from the blow still showing");
        verify(vignette.opacity <= shown, "and must not brighten it either");
        host.destroy();
    }

    function test_a_wound_says_what_it_costs_him() {
        var status = struckStatus(1, 0, 0, 1);
        status["wounds"] = [0.0, 0.2, 0.0, 1.3];
        var host = makeOverlay(1280, 720, status);
        var wounds = findChild(host.overlay, "rpgWounds");
        verify(wounds.visible);
        verify(wounds.text.startsWith("Leg wounded"), "legs past the wound threshold are named");
        verify(!wounds.text.includes("Body"), "a bruised torso is not yet a wound");
        host.overlay.status = quietStatus();
        verify(!wounds.visible);
        host.destroy();
    }

    function test_combo_offers_live_branches_with_current_bindings() {
        var status = quietStatus();
        status.combo_step = 1;
        status.combo_remaining = 0.6;
        status.combo_light = "cut";
        status.combo_heavy = "launch";
        status.combo_jump = "air";
        status.combo_special = "sweep";
        var host = makeOverlay(800, 600, status);
        var overlay = host.overlay;
        var bar = findChild(overlay, "rpgComboIndicator");
        var timer = findChild(overlay, "rpgComboWindow");
        verify(bar.visible && timer.visible);
        fuzzyCompare(timer.width / bar.width, 0.6, 0.01);
        var choices = ["cut", "launch", "air", "sweep"];
        for (var i = 0; i < choices.length; ++i) {
            var choice = findChild(overlay, "rpgComboChoice" + i);
            compare(choice.move, choices[i]);
            verify(choice.visible && choice.shortcut.length > 0);
            var bounds = rectIn(overlay, choice);
            verify(bounds.left >= 0 && bounds.right <= overlay.width);
        }
        var heavy = findChild(overlay, "rpgComboChoice1");
        var original = InputBindings.shortcut_for(heavy.action);
        try {
            verify(InputBindings.assign(heavy.action, "Mouse Forward", 0));
            tryCompare(heavy, "shortcut", InputBindings.display_shortcut_for(heavy.action, 0));
        } finally {
            InputBindings.assign(heavy.action, original, 0);
            host.destroy();
        }
    }

    function test_combo_hint_stays_put_while_the_next_blow_is_on_its_way() {
        var landed = quietStatus();
        landed.combo_step = 1;
        landed.combo_remaining = 1;
        landed.combo_light = "cut";
        landed.combo_heavy = "launch";
        var host = makeOverlay(1280, 720, landed);
        var overlay = host.overlay;
        var bar = findChild(overlay, "rpgComboIndicator");
        var light = findChild(overlay, "rpgComboChoice0");
        var heavy = findChild(overlay, "rpgComboChoice1");
        tryCompare(light, "opacity", 1);
        var width = bar.width;
        overlay.status = Object.assign({}, landed, {
                "combo_remaining": 0
            });
        verify(bar.visible && light.visible && heavy.visible, "the moves went away with every blow");
        compare(bar.width, width);
        verify(!findChild(overlay, "rpgComboWindow").visible);
        tryVerify(function () {
                return light.opacity < 0.6;
            }, 1000, "a blow not landed yet must not look like one that has");
        host.destroy();
    }

    function test_combo_only_shows_live_moves_and_yields_to_an_unblockable() {
        var status = quietStatus();
        status.combo_step = 3;
        status.combo_remaining = 1;
        status.combo_light = "finish";
        status.combo_heavy = "finish";
        var host = makeOverlay(1280, 720, status);
        var overlay = host.overlay;
        var light = findChild(overlay, "rpgComboChoice0");
        var heavy = findChild(overlay, "rpgComboChoice1");
        verify(light.visible && light.both && !heavy.visible);
        overlay.status = Object.assign({}, status, {
                "combo_light": "",
                "combo_heavy": "dive"
            });
        verify(!light.visible && heavy.visible && heavy.move === "dive");
        overlay.status = Object.assign({}, status, {
                "incoming_tell_intensity": 0.9,
                "incoming_unblockable": true
            });
        verify(!light.visible && !heavy.visible);
        verify(!findChild(overlay, "rpgComboWindow").visible);
        overlay.status = quietStatus();
        tryVerify(function () {
                return !findChild(overlay, "rpgComboIndicator").visible;
            }, 500);
        host.destroy();
    }

    function test_what_goes_keeps_its_words_until_it_has_gone() {
        var broken = Object.assign(quietStatus(), {
                "guard_broken": true
            });
        var host = makeOverlay(1280, 720, broken);
        var overlay = host.overlay;
        var callout = findChild(overlay, "rpgCombatCallout");
        var label = findChild(overlay, "rpgCombatCalloutLabel");
        verify(callout.visible);
        var words = label.text;
        overlay.status = quietStatus();
        verify(callout.visible, "it left within a frame");
        compare(label.text, words);
        tryVerify(function () {
                return !callout.visible;
            }, 500);
        host.destroy();
    }

    function test_the_word_to_dodge_grows_with_the_blow_and_is_white_at_the_last() {
        var far = Object.assign(quietStatus(), {
                "incoming_tell": 1,
                "incoming_tell_intensity": 0.2,
                "incoming_unblockable": true
            });
        var host = makeOverlay(1280, 720, far);
        var overlay = host.overlay;
        var label = findChild(overlay, "rpgCombatCalloutLabel");
        var early = label.scale;
        verify(Qt.colorEqual(label.color, overlay.ember));
        overlay.status = Object.assign({}, far, {
                "incoming_tell": 2,
                "incoming_tell_intensity": 1
            });
        verify(label.scale > early * 1.3);
        verify(Qt.colorEqual(label.color, overlay.lime));
        host.destroy();
    }

    function test_a_poll_that_changes_nothing_leaves_the_hints_standing() {
        var climbing = Object.assign(quietStatus(), {
                "jump_offered": true
            });
        var host = makeOverlay(1280, 720, climbing);
        var strip = findChild(host.overlay, "rpgControlsStrip");
        var before = strip.said;
        compare(before.length, 1);
        host.overlay.status = Object.assign({}, climbing, {
                "stamina_ratio": 0.7
            });
        verify(strip.said === before, "the hints were built anew");
        host.destroy();
    }

    Component {
        id: hostComponent

        Item {
            property var overlay: null
        }
    }

    function test_the_compass_makes_way_for_a_great_foe() {
        var host = makeOverlay(1920, 1080, Object.assign(quietStatus(), {
                    "has_commander": true
                }));
        var overlay = host.overlay;
        var strip = findChild(overlay, "rpgBearingStrip");
        tryVerify(() => strip.visible, 500);
        var open_top = overlay.reservedTop;
        overlay.foeReach = 90;
        compare(overlay.reservedTop, 90);
        tryVerify(() => !strip.visible, 500, "two things at the top of the screen");
        overlay.foeReach = 0;
        compare(overlay.reservedTop, open_top);
        tryVerify(() => strip.visible, 500);
        host.destroy();
    }
}
