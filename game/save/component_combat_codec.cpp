#include <array>
#include <utility>

#include "../core/component.h"
#include "component_fields.h"
#include "entity_codec.h"

namespace Engine::Core::EntityCodec {
namespace {

using Mode = AttackComponent::CombatMode;
constexpr std::array k_combat_modes = {
    std::pair{Mode::Auto, "auto"},
    std::pair{Mode::Melee, "melee"},
    std::pair{Mode::Ranged, "ranged"},
};

template <typename Archive>
void combat_fields(Archive archive) {
  component<AttackComponent>(archive, "attack", [](auto field, auto& attack) {
    field("range", attack.range, 0.0F);
    field("damage", attack.damage, 0);
    field("cooldown", attack.cooldown, 0.0F);
    field("time_since_last", attack.time_since_last, 0.0F);
    field("melee_range", attack.melee_range, Defaults::k_attack_melee_range);
    field("melee_damage", attack.melee_damage, 0);
    field("melee_cooldown", attack.melee_cooldown, 0.0F);
    field.named("preferred_mode", attack.preferred_mode, k_combat_modes);
    field.named("current_mode", attack.current_mode, k_combat_modes);
    field("can_melee", attack.can_melee, true);
    field("can_ranged", attack.can_ranged, false);
    field("max_height_difference",
          attack.max_height_difference,
          Defaults::k_attack_height_tolerance);
    field("in_melee_lock", attack.in_melee_lock, false);
    field.legacy_id("melee_lock_target_id", attack.melee_lock_target_id);
  });

  component<AttackTargetComponent>(
      archive, "attack_target", [](auto field, auto& attack_target) {
        field.legacy_id("target_id", attack_target.target_id);
        field("should_chase", attack_target.should_chase, false);
        field("is_player_command", attack_target.is_player_command, false);
      });

  component<HoldModeComponent>(archive, "hold_mode", [](auto field, auto& hold_mode) {
    field("active", hold_mode.active, true);
    field("exit_cooldown", hold_mode.exit_cooldown, 0.0F);
    field("stand_up_duration",
          hold_mode.stand_up_duration,
          Defaults::k_hold_stand_up_duration);
    field("kneel_entry_progress", hold_mode.kneel_entry_progress, 0.0F);
    field("kneel_duration", hold_mode.kneel_duration, Defaults::k_hold_kneel_duration);
  });

  component<GuardModeComponent>(
      archive, "guard_mode", [](auto field, auto& guard_mode) {
        field("active", guard_mode.active, true);
        field.legacy_id("guarded_entity_id", guard_mode.guarded_entity_id);
        field("guard_position_x", guard_mode.guard_position_x, 0.0F);
        field("guard_position_z", guard_mode.guard_position_z, 0.0F);
        field("guard_radius",
              guard_mode.guard_radius,
              Defaults::k_guard_default_radius);
        field("returning_to_guard_position",
              guard_mode.returning_to_guard_position,
              false);
        field("has_guard_target", guard_mode.has_guard_target, false);
        if constexpr (decltype(field)::reading) {
          guard_mode.has_reach_center = field.json.contains("reach_center_x");
        }
        if (field.reading || guard_mode.has_reach_center) {
          field("reach_center_x", guard_mode.reach_center_x, 0.0F);
          field("reach_center_z", guard_mode.reach_center_z, 0.0F);
        }
      });

  component<CombatStateComponent>(
      archive, "combat_state", [](auto field, auto& combat_state) {
        field("animation_state",
              combat_state.animation_state,
              CombatAnimationState::Idle);
        field("attack_family", combat_state.attack_family, CombatAttackFamily::None);
        field("state_time", combat_state.state_time, 0.0F);
        field("state_duration", combat_state.state_duration, 0.0F);
        field("attack_offset", combat_state.attack_offset, 0.0F);
        field("attack_variant", combat_state.attack_variant, 0);
        field("swing_strike_x", combat_state.intent.strike_dir_x);
        field("swing_strike_y", combat_state.intent.strike_dir_y);
        field("swing_thrust", combat_state.intent.thrust_amount, 0.0F);
        field("swing_elevation", combat_state.intent.elevation, 0.0F);
        field("swing_charge", combat_state.intent.charge, 0.0F);
        field("swing_speed", combat_state.intent.swing_speed, 1.0F);
        field("swing_follow_through", combat_state.intent.follow_through, 0.5F);
        field("finisher_attack", combat_state.finisher_attack, false);
        field("hit_pause_remaining", combat_state.hit_pause_remaining, 0.0F);
        if constexpr (decltype(field)::reading) {
          auto& swing = combat_state.intent;
          swing.windup_dir_x = -swing.strike_dir_x;
          swing.windup_dir_y = -swing.strike_dir_y;
          complete_melee_intent(swing);
        }
      });

  component<HitFeedbackComponent>(
      archive, "hit_feedback", [](auto field, auto& hit_feedback) {
        field.integer_id("source_attacker_id", hit_feedback.source_attacker_id);
        field("is_reacting", hit_feedback.is_reacting, false);
        field("reaction_time", hit_feedback.reaction_time, 0.0F);
        field("reaction_intensity", hit_feedback.reaction_intensity, 0.0F);
        field("knockback_x", hit_feedback.knockback_x, 0.0F);
        field("knockback_z", hit_feedback.knockback_z, 0.0F);
        field("reaction_duration", hit_feedback.reaction_duration);
        field.bounded("reaction_kind", hit_feedback.reaction_kind, 4);
      });
}

} // namespace

void write_combat(const Entity* entity, QJsonObject& entity_obj) {
  combat_fields(ComponentWriter{*entity, entity_obj});
}

void read_combat(Entity* entity, const QJsonObject& json) {
  combat_fields(ComponentReader{*entity, json});
}

} // namespace Engine::Core::EntityCodec
