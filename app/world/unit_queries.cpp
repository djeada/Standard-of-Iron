#include "app/world/unit_queries.h"

#include "game/core/component_combat.h"
#include "game/core/component_gameplay.h"
#include "game/core/world.h"
#include "game/mods/mod_registry.h"
#include "game/systems/formation_combat_geometry.h"
#include "game/systems/nation_id.h"
#include "game/systems/troop_profile_service.h"
#include "game/units/spawn_type.h"
#include "game/units/troop_type.h"
#include "game/util/asset_text.h"

namespace App::World {
namespace {

auto find_unit(const Engine::Core::World* world,
               Engine::Core::EntityID id) -> Engine::Core::Entity* {
  if (world == nullptr) {
    return nullptr;
  }
  return const_cast<Engine::Core::World*>(world)->get_entity(id);
}

} // namespace

auto describe_unit(const Engine::Core::World* world,
                   Engine::Core::EntityID id,
                   UnitDescription& out) -> bool {
  auto* entity = find_unit(world, id);
  if (entity == nullptr) {
    return false;
  }

  out.is_building = entity->has_component<Engine::Core::BuildingComponent>();
  out.combat_rank = -1;
  out.combat_xp = 0;

  const auto* unit = entity->get_component<Engine::Core::UnitComponent>();
  if (unit == nullptr) {
    out.name = QStringLiteral("Entity");
    out.health = 0;
    out.max_health = 0;
    out.soldiers = 0;
    out.max_soldiers = 0;
    out.alive = true;
    out.nation.clear();
    return true;
  }

  if (const auto troop_type = Game::Units::spawn_typeToTroopType(unit->spawn_type);
      troop_type.has_value()) {
    const auto& profile =
        Game::Systems::TroopProfileService::instance().get_profile_ref(unit->nation_id,
                                                                       *troop_type);
    out.name = Game::Util::tr_asset(Game::Util::k_units_context, profile.display_name);
  } else {
    out.name =
        QString::fromStdString(Game::Units::spawn_typeToString(unit->spawn_type));
  }
  if (const auto* variant = world->try_get<Engine::Core::ModTroopComponent>(id)) {
    const auto definition =
        Game::Mods::registry().troop(QString::fromStdString(variant->id));
    if (!definition.isEmpty()) {
      out.name = Game::Util::tr_asset(Game::Util::k_units_context,
                                      definition.value("name").toString());
    }
  }
  out.health = unit->health;
  out.max_health = unit->max_health;
  if (!out.is_building && unit->can_earn_veterancy()) {
    out.combat_rank = unit->rank;
    out.combat_xp = unit->combat_xp;
  }
  out.alive = unit->health > 0;
  if (out.is_building) {
    out.max_soldiers = 0;
    out.soldiers = 0;
  } else {
    out.max_soldiers =
        Game::Systems::FormationCombat::resolve_definition(*unit).total_count;
    out.soldiers = out.alive ? Game::Systems::FormationCombat::living_slot_count(
                                   *entity, out.max_soldiers)
                             : 0;
  }
  out.nation = Game::Systems::nation_id_to_qstring(unit->nation_id);
  return true;
}

auto unit_type_key(const Engine::Core::World* world,
                   Engine::Core::EntityID id,
                   QString& out) -> bool {
  out.clear();
  auto* entity = find_unit(world, id);
  if (entity == nullptr) {
    return false;
  }
  const auto* unit = entity->get_component<Engine::Core::UnitComponent>();
  if (unit == nullptr) {
    return false;
  }
  out = Game::Units::spawn_typeToQString(unit->spawn_type);
  return true;
}

auto sheltered_in_forest(const Engine::Core::World* world,
                         Engine::Core::EntityID id,
                         int viewer_owner_id) -> bool {
  auto* entity = find_unit(world, id);
  const auto* cover = entity != nullptr
                          ? entity->get_component<Engine::Core::ForestCoverComponent>()
                          : nullptr;
  return cover != nullptr && cover->shelters_for(viewer_owner_id);
}

auto describe_unit_stamina(const Engine::Core::World* world,
                           Engine::Core::EntityID id,
                           UnitStamina& out) -> bool {
  out = UnitStamina{};

  auto* entity = find_unit(world, id);
  if (entity == nullptr) {
    return false;
  }
  const auto* unit = entity->get_component<Engine::Core::UnitComponent>();
  if (unit == nullptr) {
    return false;
  }

  out.can_run = Game::Units::can_use_run_mode(unit->spawn_type);
  if (const auto* stamina = entity->get_component<Engine::Core::StaminaComponent>()) {
    out.ratio = stamina->get_stamina_ratio();
    out.is_running = stamina->is_running;
    out.winded = stamina->winded;
  }
  return true;
}

auto unit_activity(const Engine::Core::World* world,
                   Engine::Core::EntityID id) -> Game::Systems::UnitActivity {
  if (world == nullptr) {
    return {};
  }
  return Game::Systems::classify_unit_activity(*const_cast<Engine::Core::World*>(world),
                                               id);
}

} // namespace App::World
