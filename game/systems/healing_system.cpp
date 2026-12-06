#include "healing_system.h"

#include <QDebug>
#include <qvectornd.h>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

#include "../core/ambient_session.h"
#include "../core/component.h"
#include "../core/event_manager.h"
#include "../core/system_context.h"
#include "../core/world.h"
#include "../core/world_spatial_index.h"
#include "combat_rules.h"
#include "healing_beam_system.h"
#include "healing_colors.h"
#include "healing_rules.h"
#include "nation_id.h"
#include "owner_registry.h"

namespace Game::Systems {

void HealingSystem::run(Engine::Core::SystemContext& context) {
  process_healing(context);
}

void HealingSystem::process_healing(Engine::Core::SystemContext& context) {
  const float delta_time = context.delta_time();
  auto* healing_beam_system = context.world().get_system<HealingBeamSystem>();
  const auto& owners = *Game::Session::services_for(context.world()).owners;

  std::vector<Engine::Core::EntityID> candidates;
  for (auto [id, recovery] : context.view<Engine::Core::HealingRecoveryComponent>()) {
    recovery.remaining -= delta_time;
    if (recovery.remaining <= 0.0F) {
      candidates.push_back(id);
    }
  }
  for (const auto id : candidates) {
    context.remove<Engine::Core::HealingRecoveryComponent>(id);
  }

  const auto healer_ids = context.entities_with<Engine::Core::HealerComponent>();
  if (healer_ids.empty()) {
    return;
  }
  // Recipient cooldowns make the order of simultaneous pulses observable.
  std::vector<Engine::Core::EntityID> healers(healer_ids.begin(), healer_ids.end());
  std::sort(healers.begin(), healers.end());
  auto& index = context.spatial_index();
  index.refresh(context.world());

  for (const auto healer_id : healers) {
    auto* healer = context.world().get_entity(healer_id);
    auto* healer_comp = context.try_get<Engine::Core::HealerComponent>(healer_id);
    const auto* healer_unit = context.try_get<Engine::Core::UnitComponent>(healer_id);
    auto* healer_transform =
        context.try_get<Engine::Core::TransformComponent>(healer_id);
    if (healer == nullptr || healer_comp == nullptr || healer_unit == nullptr ||
        healer_transform == nullptr || healer_unit->health <= 0 ||
        context.has<Engine::Core::PendingRemovalComponent>(healer_id)) {
      continue;
    }

    auto const* healer_attack =
        context.try_get<Engine::Core::AttackComponent>(healer_id);
    if (healer_attack != nullptr && healer_attack->in_melee_lock &&
        Game::Systems::CombatRules::participates_in_rts_melee_lock(healer)) {
      healer_comp->is_healing_active = false;
      continue;
    }

    healer_comp->time_since_last_heal += delta_time;

    if (healer_comp->time_since_last_heal < healer_comp->healing_cooldown) {
      continue;
    }

    bool healed_any = false;
    candidates.clear();
    index.for_each_in_radius(
        healer_transform->position.x,
        healer_transform->position.z,
        healer_comp->healing_range,
        [&](const Engine::Core::WorldSpatialIndex::Entry& entry) {
          if (entry.id == healer_id ||
              !owners.are_allies(healer_unit->owner_id, entry.owner_id) ||
              entry.is(Engine::Core::WorldSpatialIndex::k_pending_removal)) {
            return;
          }
          candidates.push_back(entry.id);
        });

    std::sort(candidates.begin(), candidates.end());

    for (const Engine::Core::EntityID candidate_id : candidates) {
      auto* target = context.world().get_entity(candidate_id);
      auto* target_transform =
          context.try_get<Engine::Core::TransformComponent>(candidate_id);

      if (target == nullptr || target_transform == nullptr) {
        continue;
      }

      float const dx = target_transform->position.x - healer_transform->position.x;
      float const dz = target_transform->position.z - healer_transform->position.z;
      float const dist = std::sqrt(dx * dx + dz * dz);

      if (dist <= healer_comp->healing_range &&
          HealingRules::heal(*healer, *target, owners)) {
        healer_comp->healing_target_x = target_transform->position.x;
        healer_comp->healing_target_z = target_transform->position.z;

        if (dist > 0.1F) {
          float const target_yaw =
              std::atan2(dx, dz) * 180.0F / std::numbers::pi_v<float>;
          healer_transform->desired_yaw = target_yaw;
          healer_transform->has_desired_yaw = true;
        }

        if (healing_beam_system != nullptr) {
          QVector3D const healer_pos(healer_transform->position.x,
                                     healer_transform->position.y + 1.2F,
                                     healer_transform->position.z);
          QVector3D const target_pos(target_transform->position.x,
                                     target_transform->position.y + 0.8F,
                                     target_transform->position.z);

          QVector3D const heal_color = get_healing_color(healer_unit->nation_id);

          healing_beam_system->spawn_beam(healer_pos, target_pos, heal_color, 0.7F);
        }

        healed_any = true;
      }
    }

    if (healed_any) {

      Engine::Core::AudioCueEvent cue(healer_unit->nation_id == NationID::RomanRepublic
                                          ? "combat.heal_bind"
                                          : "combat.heal");
      cue.at(healer_transform->position.x,
             healer_transform->position.y,
             healer_transform->position.z);
      Engine::Core::EventManager::instance().publish(cue);
      healer_comp->time_since_last_heal = 0.0F;

      healer_comp->is_healing_active = true;
    } else {
      healer_comp->is_healing_active = false;
    }
  }
}

auto HealingSystem::access() const -> Engine::Core::SystemAccess {
  using namespace Engine::Core;
  return SystemAccess::declare(Reads<AttackComponent,
                                     AttackTargetComponent,
                                     CommanderComponent,
                                     UndeadComponent,
                                     RpgHealthComponent,
                                     FormationRosterPresentationComponent,
                                     DeathAnimationComponent,
                                     PendingRemovalComponent>{},
                               Writes<UnitComponent,
                                      TransformComponent,
                                      HealerComponent,
                                      HealingRecoveryComponent>{});
}

} // namespace Game::Systems
