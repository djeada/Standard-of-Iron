#include <algorithm>
#include <array>
#include <utility>

#include "../core/component.h"
#include "../util/checkpoint_values.h"
#include "component_fields.h"
#include "entity_codec.h"

namespace Engine::Core::EntityCodec {
namespace {

using Affinity = HealerComponent::TargetAffinity;
using Projectile = Game::Systems::ProjectileKind;

// The first entry in each table is the fallback for unknown names and ordinals.
constexpr std::array k_affinities = {
    std::pair{Affinity::LivingAllies, "living_allies"},
    std::pair{Affinity::UndeadAllies, "undead_allies"},
};
constexpr std::array k_projectiles = {
    std::pair{Projectile::Arrow, "arrow"},
    std::pair{Projectile::Fireball, "fireball"},
    std::pair{Projectile::Thunderbolt, "thunderbolt"},
    std::pair{Projectile::CursedArrow, "cursed_arrow"},
    std::pair{Projectile::Stone, "stone"},
};

void write_healing_recovery(const Entity* entity, QJsonObject& entity_obj) {
  const auto* registry = entity->registry();
  const auto* recovery =
      registry != nullptr
          ? registry->try_get<HealingRecoveryComponent>(entity->get_id())
          : nullptr;
  if (recovery != nullptr) {
    entity_obj["healing_recovery"] =
        QJsonObject{{"remaining", static_cast<double>(recovery->remaining)},
                    {"healer_pulses", recovery->healer_pulses}};
  }
}

void read_healing_recovery(Entity* entity, const QJsonObject& json) {
  const auto saved = json["healing_recovery"].toObject();
  const float remaining = static_cast<float>(saved["remaining"].toDouble());
  if (remaining > 0.0F) {
    auto* recovery =
        entity->registry()->emplace<HealingRecoveryComponent>(entity->get_id());
    recovery->remaining = remaining;
    recovery->healer_pulses = std::clamp(saved["healer_pulses"].toInt(), 0, 2);
  }
}

void breath_fields(auto field, auto& attack) {
  if constexpr (decltype(field)::reading) {
    float x{}, y{}, z{};
    if (Game::CheckpointValues::read(field.json.value("breath_target"), x, y, z)) {
      attack.breath_target.emplace(x, y, z);
    }
  } else if (const auto& mark = attack.breath_target) {
    field.json["breath_target"] =
        Game::CheckpointValues::write(mark->x(), mark->y(), mark->z());
  }
  if (attack.breath_target) {
    field("banking", attack.banking, false);
  }
}

template <typename Archive>
void ability_fields(Archive archive) {
  component<HealerComponent>(archive, "healer", [](auto field, auto& healer) {
    field("healing_range", healer.healing_range, 8.0F);
    field("healing_amount", healer.healing_amount, 5);
    field("healing_cooldown", healer.healing_cooldown, 2.0F);
    field("time_since_last_heal", healer.time_since_last_heal, 0.0F);
    field("is_healing_active", healer.is_healing_active, false);
    field("healing_target_x", healer.healing_target_x, 0.0F);
    field("healing_target_z", healer.healing_target_z, 0.0F);
    field.named("target_affinity", healer.target_affinity, k_affinities);
    field("suppress_attack_while_healing", healer.suppress_attack_while_healing);
  });

  if constexpr (std::is_same_v<Archive, ComponentReader>) {
    read_healing_recovery(&archive.entity, archive.json);
  } else {
    write_healing_recovery(&archive.entity, archive.json);
  }

  component<SpecialAttackComponent>(
      archive, "special_attack", [](auto field, auto& special_attack) {
        field.named("projectile_kind", special_attack.projectile_kind, k_projectiles);
        field("use_projectile_system", special_attack.use_projectile_system, false);
        field("friendly_fire", special_attack.friendly_fire, false);
        field("splash_radius", special_attack.splash_radius);
        field("splash_damage_multiplier", special_attack.splash_damage_multiplier);
        field("bonus_damage_multiplier_vs_fire_vulnerable",
              special_attack.bonus_damage_multiplier_vs_fire_vulnerable);
        field("cursed_duration", special_attack.cursed_duration);
        field("cursed_morale_penalty_per_hit",
              special_attack.cursed_morale_penalty_per_hit);
        field("cursed_stacks_per_hit", special_attack.cursed_stacks_per_hit);
        field("fire_patch_duration", special_attack.fire_patch_duration);
        field("fire_patch_radius", special_attack.fire_patch_radius);
        field("burn_duration", special_attack.burn_duration);
        field("burn_tick_interval", special_attack.burn_tick_interval);
        field("burn_damage_per_tick", special_attack.burn_damage_per_tick);
        breath_fields(field, special_attack);
      });

  component<DarkPortalComponent>(archive, "dark_portal", [](auto field, auto& portal) {
    field("half_width", portal.half_width);
    field("age", portal.age);
    field("closes_at", portal.closes_at);
  });

  component<PortalArrivalComponent>(
      archive, "portal_arrival", [](auto field, auto& arrival) {
        field("sill_x", arrival.sill_x);
        field("sill_z", arrival.sill_z);
        field("facing", arrival.facing);
        field("wait", arrival.wait);
        field("half_depth", arrival.half_depth);
        field("past", arrival.past);
        field("files_outside", arrival.files_outside);
      });

  component<FirePatchComponent>(
      archive, "fire_patch", [](auto field, auto& fire_patch) {
        field("radius", fire_patch.radius);
        field("duration", fire_patch.duration);
        field("remaining_duration", fire_patch.remaining_duration);
        field("burn_duration", fire_patch.burn_duration);
        field("burn_tick_interval", fire_patch.burn_tick_interval);
        field("burn_damage_per_tick", fire_patch.burn_damage_per_tick);
        field("attacker_owner_id", fire_patch.attacker_owner_id);
        field.legacy_id("attacker_id", fire_patch.attacker_id);
        field("friendly_fire", fire_patch.friendly_fire);
        if (decltype(field)::reading || fire_patch.centre_only) {
          field("centre_only", fire_patch.centre_only, false);
        }
        field("fire_bonus_multiplier", fire_patch.fire_bonus_multiplier);
      });

  component<CatapultLoadingComponent>(
      archive, "catapult_loading", [](auto field, auto& catapult) {
        field("state", catapult.state, CatapultLoadingComponent::LoadingState::Idle);
        field("loading_time", catapult.loading_time, 0.0F);
        field("loading_duration", catapult.loading_duration, 2.0F);
        field("firing_time", catapult.firing_time, 0.0F);
        field("firing_duration", catapult.firing_duration, 0.5F);
        field.legacy_id("target_id", catapult.target_id);
        field("target_locked_x", catapult.target_locked_x, 0.0F);
        field("target_locked_y", catapult.target_locked_y, 0.0F);
        field("target_locked_z", catapult.target_locked_z, 0.0F);
        field("target_position_locked", catapult.target_position_locked, false);
        field("loaded_projectile_kind",
              catapult.loaded_projectile_kind,
              Game::Systems::ProjectileKind::Stone);
      });
}

} // namespace

void write_ability(const Entity* entity, QJsonObject& entity_obj) {
  ability_fields(ComponentWriter{*entity, entity_obj});
}

void read_ability(Entity* entity, const QJsonObject& json) {
  ability_fields(ComponentReader{*entity, json});
}

} // namespace Engine::Core::EntityCodec
