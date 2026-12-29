#include "game/mission/skirmish_setup.h"

#include <QVariantMap>

#include <vector>

#include "game/core/component_core.h"
#include "game/core/component_gameplay.h"
#include "game/core/component_structures.h"
#include "game/core/entity.h"
#include "game/core/ownership_constants.h"
#include "game/core/world.h"
#include "game/game_config.h"
#include "game/map/map_context.h"
#include "game/map/match_loader.h"
#include "game/map/skirmish_camp_start.h"
#include "game/map/skirmish_options.h"
#include "game/map/skirmish_roster.h"
#include "game/map/terrain_service.h"
#include "game/mission/difficulty_forces.h"
#include "game/mission/mission_setup_coordinator.h"
#include "game/session/deterministic_rng.h"
#include "game/session/map_session.h"
#include "game/session/session_context.h"
#include "game/session/simulation_clock.h"
#include "game/systems/ai_system.h"
#include "game/systems/commander_loot_system.h"
#include "game/systems/cursed_gold_vein_system.h"
#include "game/systems/default_content.h"
#include "game/systems/economy/nation_economy_system.h"
#include "game/systems/global_stats_registry.h"
#include "game/systems/match_snapshot.h"
#include "game/systems/nation_registry.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/navigation/wall_network_service.h"
#include "game/systems/owner_registry.h"
#include "game/systems/player_resource_registry.h"
#include "game/systems/troop_count_registry.h"
#include "game/systems/undead_shrine.h"
#include "game/systems/victory_service.h"

namespace Game::Mission {

void activate_skirmish_rules(Engine::Core::World& world,
                             const Game::Map::SkirmishOptions& options,
                             Game::Systems::VictoryService* victory) {
  using namespace Game::Systems;
  if (victory != nullptr && options.mode == "assassination") {
    victory->use_commander_assassination();
  }
  auto* economy = world.get_system<NationEconomySystem>();
  if (economy == nullptr) {
    return;
  }
  const bool domination = options.mode == "domination";
  const bool income = options.checkpoint_income;
  // Even without optional payouts, remember initially vacant camps so
  // opponents can try to retake them without mistaking a home base for one.
  std::vector<Engine::Core::EntityID> camps;
  const auto* veins = world.get_system<CursedGoldVeinSystem>();
  for (auto [id, unit] : world.view<Engine::Core::UnitComponent>()) {
    if (unit.spawn_type != Game::Units::SpawnType::Barracks || unit.health <= 0 ||
        !Game::Core::is_neutral_owner(unit.owner_id) || is_sepulcher_shrine(unit) ||
        (veins != nullptr && veins->is_anchor(id)) ||
        !world.has<Engine::Core::BuildingComponent>(id)) {
      continue;
    }
    const auto* capture = world.try_get<Engine::Core::CaptureComponent>(id);
    if (capture == nullptr || !capture->capture_blocked) {
      camps.push_back(id);
    }
  }
  if (domination) {
    // Reuse the mission safeguard against razing a required capture target.
    for (const auto id : camps) {
      if (auto* entity = world.get_entity(id)) {
        Engine::Core::get_or_add_component<Engine::Core::CaptureComponent>(*entity)
            ->capture_objective = true;
      }
    }
  }
  economy->configure_checkpoints(camps, income, domination);
}

auto skirmish_difficulty(const QVariantList& player_configs) -> MatchDifficulty {
  MatchDifficulty difficulty;
  for (const QVariant& value : player_configs) {
    const QVariantMap config = value.toMap();
    if (config.value(QStringLiteral("isHuman"), false).toBool()) {
      continue;
    }
    const QString id = config.value(QStringLiteral("difficulty")).toString();
    if (!id.isEmpty()) {
      difficulty.set_owner(config.value(QStringLiteral("player_id"), -1).toInt(), id);
    }
  }
  return difficulty;
}

auto set_up_skirmish(Game::Session::SessionContext& session,
                     const SkirmishSetupRequest& request,
                     Game::Systems::VictoryService* victory) -> SkirmishSetupResult {
  SkirmishSetupResult result;
  Engine::Core::World& world = session.world();

  Game::Systems::initialize_default_content(session.nations());
  session.nations().clear_player_assignments();
  session.clock().reset();
  session.rng().reseed(request.seed);

  session.set_match_mode(Game::Session::skirmish_mode(request.economy_only));
  const Game::Map::SkirmishRoster roster = Game::Map::resolve_skirmish_roster(
      request.map_path, request.player_configs, request.local_owner, session);
  if (!roster.error.isEmpty()) {
    result.error = roster.error;
    return result;
  }
  result.local_owner = roster.local_owner;

  const Game::Map::MatchLoadResult loaded =
      Game::Map::load_match(request.map_path, world, true, roster.transform);
  if (!loaded.ok) {
    result.error = loaded.error_message;
    return result;
  }
  result.map_name = loaded.map_name;
  result.grid_width = loaded.grid_width;
  result.grid_height = loaded.grid_height;
  result.tile_size = loaded.tile_size;

  Game::Systems::NavGrid::initialize(loaded.grid_width, loaded.grid_height);
  Game::Systems::WallNetworkService::refresh_world(world);
  const auto options = Game::Map::SkirmishOptions::read(request.player_configs);
  (void)Game::Map::apply_skirmish_camp_start(world, options.camp);
  Game::GameConfig::instance().set_max_troops_per_player(loaded.max_troops_per_player);

  const Game::Map::MapContext map_context =
      Game::Map::MapContextStore::acquire(request.map_path);
  if (!map_context.valid()) {
    result.error = QStringLiteral("the map could not be read");
    return result;
  }
  const auto& definition = *map_context.definition();
  Game::Session::configure_map_systems(world, definition, victory);
  session.terrain().seal();

  if (auto* ai_system = world.get_system<Game::Systems::AISystem>();
      ai_system != nullptr && !session.rules().economy_only()) {
    ai_system->reinitialize();
  }
  session.troop_counts().rebuild_from_world(world);
  session.stats().rebuild_from_world(world);
  for (const auto& owner : session.owners().get_all_owners()) {
    if (owner.type == Game::Systems::OwnerType::Player ||
        owner.type == Game::Systems::OwnerType::AI) {
      session.stats().mark_game_start(owner.owner_id);
    }
  }
  Game::Systems::NavGrid::prewarm();

  const MatchDifficulty difficulty = skirmish_difficulty(
      roster.configs.isEmpty() ? request.player_configs : roster.configs);
  (void)apply_starting_force_difficulty(world, difficulty, request.anchor_owner);
  (void)apply_undead_wave_difficulty(world, difficulty);

  Game::Systems::LevelSnapshot level;
  level.map_path = request.map_path;
  (void)MissionSetupCoordinator{}.apply_skirmish_commander_setup(
      {world, nullptr, level, roster.local_owner}, request.player_configs);

  // The graphical client sets this in CampaignArmoury::bring. The origin
  // is part of the lockstep digest and of every weapon's persistent key.
  if (auto* loot = world.get_system<Game::Systems::CommanderLootSystem>()) {
    loot->set_origin("skirmish");
  }

  Game::Systems::ResourceAmounts stock = definition.starting_resources;
  options.supplies.apply_to(stock);
  if (request.starting_gold.has_value() && *request.starting_gold >= 0) {
    stock.set(Game::Systems::ResourceType::Gold, *request.starting_gold);
  }
  endow_players(
      session.owners(), session.economy(), stock, &difficulty, request.anchor_owner);

  if (victory != nullptr) {
    Game::Session::configure_map_victory(
        session, *victory, definition.victory, roster.local_owner, roster.spectator);
  }

  if (!request.economy_only && !roster.spectator) {
    activate_skirmish_rules(world, options, victory);
  }

  result.ok = true;
  return result;
}

} // namespace Game::Mission
