#pragma once

#include <QString>
#include <QVariantMap>

#include <cstdint>
#include <vector>

#include "game/core/entity.h"
#include "game/units/spawn_type.h"

namespace Engine::Core {
class UnitComponent;
class World;
} // namespace Engine::Core

namespace App::Core {

struct FocusTargetInfo {
  bool valid = false;
  Engine::Core::EntityID id = Engine::Core::NULL_ENTITY;
  QString name;
  QString nation;
  QString type_key;
  int owner_id = 0;
  bool is_building = false;
  bool building_upgraded = false;
  bool is_enemy = false;
  bool is_own = false;
  bool is_ally = false;
  QString ally_call;
  int health = 0;
  int max_health = 0;
  int soldiers = 0;
  int max_soldiers = 0;
  double health_ratio = 0.0;
  QString activity = QStringLiteral("idle");
  QString activity_state = QStringLiteral("active");

  int attacked_by_selection = 0;
  int attacked_by_local = 0;
  int attackers_incoming = 0;

  double capture_seconds = 0.0;

  // Percent of a frontal melee / missile blow the troop shrugs off right now
  // (defensive layout and army formation); 0 when it stands unguarded.
  int melee_guard_percent = 0;
  int missile_guard_percent = 0;
  int guard_speed_percent = 100;
  int guard_attack_percent = 100;
  // Buildings: the owner's troops standing guard within reach of it.
  int defenders = 0;
};

[[nodiscard]] auto
resolve_focus_entity(Engine::Core::World* world,
                     const std::vector<Engine::Core::EntityID>& selection,
                     Engine::Core::EntityID inspected,
                     int local_owner_id) -> Engine::Core::EntityID;

[[nodiscard]] auto primary_attack_target(
    Engine::Core::World* world,
    const std::vector<Engine::Core::EntityID>& selection) -> Engine::Core::EntityID;

[[nodiscard]] auto count_units_attacking(Engine::Core::World* world,
                                         Engine::Core::EntityID target,
                                         int owner_id) -> int;

[[nodiscard]] auto
count_selection_attacking(Engine::Core::World* world,
                          const std::vector<Engine::Core::EntityID>& selection,
                          Engine::Core::EntityID target) -> int;

[[nodiscard]] auto count_enemies_attacking(Engine::Core::World* world,
                                           Engine::Core::EntityID target,
                                           int local_owner_id) -> int;

[[nodiscard]] auto building_display_name(Game::Units::SpawnType type) -> QString;

[[nodiscard]] auto
building_display_name(const Engine::Core::UnitComponent& unit) -> QString;

[[nodiscard]] auto is_sepulcher_shrine(const Engine::Core::UnitComponent& unit) -> bool;

[[nodiscard]] auto focus_target_to_variant(const FocusTargetInfo& info) -> QVariantMap;

} // namespace App::Core
