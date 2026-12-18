#include "game/mission/skirmish_setup.h"

#include <QVariantMap>

#include "game/core/world.h"
#include "game/game_config.h"
#include "game/map/map_context.h"
#include "game/map/match_loader.h"
#include "game/map/skirmish_camp_start.h"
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
#include "game/systems/default_content.h"
#include "game/systems/global_stats_registry.h"
#include "game/systems/match_snapshot.h"
#include "game/systems/nation_registry.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/navigation/wall_network_service.h"
#include "game/systems/owner_registry.h"
#include "game/systems/player_resource_registry.h"
#include "game/systems/troop_count_registry.h"
#include "game/systems/victory_service.h"

namespace Game::Mission {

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

  const Game::Map::SkirmishRoster roster =
      Game::Map::resolve_skirmish_roster(request.map_path,
                                         request.player_configs,
                                         request.local_owner,
                                         session.owners(),
                                         session.nations());
  if (roster.one_team_only) {
    result.error = QStringLiteral("at least two teams are needed");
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
  (void)Game::Map::apply_skirmish_camp_start(world);
  session.set_idle_builders_gather(true);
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

  if (auto* ai_system = world.get_system<Game::Systems::AISystem>()) {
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
  if (request.starting_gold.has_value() && *request.starting_gold >= 0) {
    stock.set(Game::Systems::ResourceType::Gold, *request.starting_gold);
  }
  endow_players(
      session.owners(), session.economy(), stock, &difficulty, request.anchor_owner);

  if (victory != nullptr) {
    victory->configure(definition.victory, roster.local_owner);
    victory->set_spectator_mode(roster.spectator);
  }

  result.ok = true;
  return result;
}

} // namespace Game::Mission
