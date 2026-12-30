#include "render/entity/street_mood.h"

#include <algorithm>
#include <cmath>

#include "game/core/component_combat.h"
#include "game/core/component_commander.h"
#include "game/core/component_core.h"
#include "game/core/world.h"
#include "game/units/combat_role.h"

namespace Render::GL {
namespace {

constexpr float k_elbow_room = 1.7F;
constexpr float k_longest_step = 1.0F;
constexpr float k_blade_scare = 4.5F;
constexpr float k_duck_seconds = 0.18F;
constexpr float k_rise_seconds = 0.45F;
constexpr float k_notice_metres = 5.0F;
constexpr float k_raid_near = 24.0F;
constexpr float k_raid_far = 34.0F;

auto smooth(float t) -> float {
  t = std::clamp(t, 0.0F, 1.0F);
  return t * t * (3.0F - (2.0F * t));
}

auto flat_distance(const QVector3D& a, const QVector3D& b) -> float {
  return std::hypot(a.x() - b.x(), a.z() - b.z());
}

// Up fast as the blade starts, down as the swing dies.
auto swing_of(const Engine::Core::RpgCommanderActionComponent* action) -> float {
  if (action == nullptr || !action->action_running) {
    return 0.0F;
  }
  float const left = action->action_duration - action->action_elapsed_time;
  return smooth(action->action_elapsed_time / k_duck_seconds) *
         smooth(left / k_rise_seconds);
}

auto cheer_of(const Engine::Core::RpgCommanderActionComponent* action) -> float {
  if (action == nullptr || !action->action_running ||
      action->contact_normalized_time <= 0.0F) {
    return 0.0F;
  }
  float const since = action->action_elapsed_time -
                      action->contact_normalized_time * action->action_duration;
  float const left = action->action_duration - action->action_elapsed_time;
  return smooth(since / 0.14F) * smooth(left / 0.22F);
}

} // namespace

void StreetMood::begin_frame(const Engine::Core::World* snapshot,
                             const Game::Systems::OwnerRegistry* owners) {
  using namespace Engine::Core;
  m_general.reset();
  m_swing = 0.0F;
  m_cheer = 0.0F;
  m_soldiers.clear();
  WorldView::snapshot_enemies(owners, m_enemies);
  if (snapshot == nullptr) {
    return;
  }
  for (auto [id, unit, transform] :
       snapshot->view<const UnitComponent, const TransformComponent>()) {
    if (unit.health <= 0 || !Game::Units::is_combatant_spawn(unit.spawn_type)) {
      continue;
    }
    QVector3D const place(
        transform.position.x, transform.position.y, transform.position.z);
    m_soldiers.push_back({place, unit.owner_id});
    auto const* commander = snapshot->try_get<CommanderComponent>(id);
    if (commander != nullptr && commander->fpv_controlled) {
      m_general = place + QVector3D(0.0F, commander->jump_height_offset, 0.0F);
      auto const* action = snapshot->try_get<RpgCommanderActionComponent>(id);
      m_swing = swing_of(action);
      m_cheer = cheer_of(action);
    }
  }
}

auto StreetMood::step_aside(const QVector3D& place) const -> QVector3D {
  if (!m_general.has_value() || std::abs(m_general->y() - place.y()) > k_elbow_room) {
    return {};
  }
  QVector3D away = place - *m_general;
  away.setY(0.0F);
  float const distance = away.length();
  if (distance >= k_elbow_room || distance < 1.0e-3F) {
    return {};
  }
  return away / distance * k_longest_step * smooth(1.0F - (distance / k_elbow_room));
}

auto StreetMood::flinch(const QVector3D& place) const -> float {
  return m_general.has_value()
             ? m_swing * smooth(1.5F * (1.0F - (flat_distance(place, *m_general) /
                                                k_blade_scare)))
             : 0.0F;
}

auto StreetMood::notice(const QVector3D& place) const -> float {
  return m_general.has_value()
             ? smooth(2.0F *
                      (1.0F - (flat_distance(place, *m_general) / k_notice_metres)))
             : 0.0F;
}

auto StreetMood::arena_cheer(const QVector3D& arena) const -> float {
  // Each sector looks into the bowl. Fade towards the tunnels so fighting
  // in the streets beyond the Colosseum cannot rouse the whole crowd.
  return m_general.has_value()
             ? m_cheer * smooth((24.0F - flat_distance(arena, *m_general)) / 10.0F)
             : 0.0F;
}

auto StreetMood::out_of_doors(const QVector3D& house, int owner_id) const -> float {
  float nearest = k_raid_far;
  for (auto const& soldier : m_soldiers) {
    float const distance = flat_distance(house, soldier.position);
    auto const pair = std::pair{owner_id, soldier.owner_id};
    if (distance < nearest && std::ranges::find(m_enemies, pair) != m_enemies.end()) {
      nearest = distance;
    }
  }
  return smooth((nearest - k_raid_near) / (k_raid_far - k_raid_near));
}

} // namespace Render::GL
