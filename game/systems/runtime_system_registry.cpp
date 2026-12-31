#include "runtime_system_registry.h"

#include <memory>

#include "../command/command_system.h"
#include "../core/system_schedule.h"
#include "../core/world.h"
#include "../formation/army_formation_registry.h"
#include "../formation/unit_layout_state_system.h"
#include "../session/deterministic_rng.h"
#include "../session/session_context.h"
#include "../wildlife/wildlife_system.h"
#include "ai_system.h"
#include "arrow_system.h"
#include "cleanup_system.h"
#include "combat_status_effect_system.h"
#include "combat_system.h"
#include "commander_loot_system.h"
#include "commander_system.h"
#include "cursed_gold_vein_system.h"
#include "dismantle_system.h"
#include "duel/duellist_system.h"
#include "engagement_slot_system.h"
#include "ford_system.h"
#include "forest_cover_system.h"
#include "game/commander/rampage_system.h"
#include "game/commander/scramble_system.h"
#include "game/session/session_snapshot.h"
#include "gate_system.h"
#include "guard_system.h"
#include "healing_beam_system.h"
#include "healing_system.h"
#include "home_system.h"
#include "movement/dark_portal_system.h"
#include "order_resume_system.h"
#include "patrol_system.h"
#include "projectile_system.h"
#include "raft_system.h"
#include "rockfall_system.h"
#include "rpg_combat_system/rpg_engagement_system.h"
#include "saddle_horse_system.h"
#include "settlement_life_system.h"
#include "showcase_routine_system.h"
#include "siege_tower_system.h"
#include "skirmish_screen_system.h"
#include "stamina_system.h"
#include "systems/economy/capture_system.h"
#include "systems/economy/civilian_delivery_system.h"
#include "systems/economy/civilian_reporting_system.h"
#include "systems/economy/farm_system.h"
#include "systems/economy/gather_loop_system.h"
#include "systems/economy/nation_economy_system.h"
#include "systems/economy/production_system.h"
#include "systems/economy/resource_delivery_system.h"
#include "systems/movement/body_contact_system.h"
#include "systems/movement/company_arrival_system.h"
#include "systems/movement/formation_move_dispatch_system.h"
#include "systems/movement/local_avoidance_system.h"
#include "systems/movement/movement_system.h"
#include "systems/movement/queued_move_system.h"
#include "systems/movement/route_follow_system.h"
#include "systems/movement/unit_traversal_layout_system.h"
#include "systems/navigation/terrain_alignment_system.h"
#include "town_growth_system.h"
#include "undead_awakening_system.h"
#include "vessel_system.h"
#include "wall_walk_system.h"

namespace Game::Systems {

void register_runtime_systems(Engine::Core::World& world) {
  auto& session = Game::Session::session_for(world);

  Game::Session::register_built_in_snapshot_contributors();
  Game::Session::SessionSnapshot::register_contributor(
      {.key = "ai",
       .capture = [](const Game::Session::SnapshotScope& scope) -> QJsonValue {
         auto* system =
             scope.world != nullptr ? scope.world->get_system<AISystem>() : nullptr;
         return system != nullptr ? QJsonValue(system->serialize_state())
                                  : QJsonValue();
       },
       .restore =
           [](const Game::Session::SnapshotScope& scope, const QJsonValue& value) {
             auto* system =
                 scope.world != nullptr ? scope.world->get_system<AISystem>() : nullptr;
             if (system != nullptr) {
               system->restore_state(value.toObject());
             }
           }});

  Game::Session::SessionSnapshot::register_contributor(
      {.key = "nation_economy",
       .capture = [](const Game::Session::SnapshotScope& scope) -> QJsonValue {
         auto* system = scope.world != nullptr
                            ? scope.world->get_system<NationEconomySystem>()
                            : nullptr;
         return system != nullptr ? QJsonValue(system->serialize_state())
                                  : QJsonValue();
       },
       .restore =
           [](const Game::Session::SnapshotScope& scope, const QJsonValue& value) {
             auto* system = scope.world != nullptr
                                ? scope.world->get_system<NationEconomySystem>()
                                : nullptr;
             if (system != nullptr) {
               system->restore_state(value.toObject());
             }
           },
       .digest = [](const Game::Session::SnapshotScope& scope) -> QJsonValue {
         auto* system = scope.world != nullptr
                            ? scope.world->get_system<NationEconomySystem>()
                            : nullptr;
         return system != nullptr ? QJsonValue(system->serialize_state())
                                  : QJsonValue();
       }});

  // The weapons in packs and on the ground. The ones in a commander's hands
  // are saved with him; restoring this re-reads their numbers from the
  // catalogue.
  Game::Session::SessionSnapshot::register_contributor(
      {.key = "commander_loot",
       .capture = [](const Game::Session::SnapshotScope& scope) -> QJsonValue {
         auto* system = scope.world != nullptr
                            ? scope.world->get_system<CommanderLootSystem>()
                            : nullptr;
         return system != nullptr ? QJsonValue(system->serialize_state())
                                  : QJsonValue();
       },
       .restore =
           [](const Game::Session::SnapshotScope& scope, const QJsonValue& value) {
             auto* system = scope.world != nullptr
                                ? scope.world->get_system<CommanderLootSystem>()
                                : nullptr;
             if (system != nullptr) {
               system->restore_state(scope.world, value.toObject());
             }
           },
       .digest = [](const Game::Session::SnapshotScope& scope) -> QJsonValue {
         auto* system = scope.world != nullptr
                            ? scope.world->get_system<CommanderLootSystem>()
                            : nullptr;
         return system != nullptr ? QJsonValue(system->serialize_state())
                                  : QJsonValue();
       }});

  world.add_system(std::make_unique<Game::Command::CommandSystem>(),
                   Engine::Core::SystemPhase::Input);
  world.add_system(std::make_unique<ArrowSystem>(), Engine::Core::SystemPhase::Input);
  world.add_system(std::make_unique<CombatStatusEffectSystem>(),
                   Engine::Core::SystemPhase::Input);
  world.add_system(std::make_unique<ProjectileSystem>(),
                   Engine::Core::SystemPhase::Input);
  world.add_system(std::make_unique<StaminaSystem>(), Engine::Core::SystemPhase::Input);

  world.add_system(std::make_unique<GateSystem>(), Engine::Core::SystemPhase::Movement);
  world.add_system(std::make_unique<SiegeTowerSystem>(),
                   Engine::Core::SystemPhase::Movement);
  world.add_system(std::make_unique<WallWalkSystem>(),
                   Engine::Core::SystemPhase::Movement);
  world.add_system(std::make_unique<RouteFollowSystem>(),
                   Engine::Core::SystemPhase::Movement);
  world.add_system(std::make_unique<LocalAvoidanceSystem>(),
                   Engine::Core::SystemPhase::Movement);
  world.add_system(std::make_unique<MovementSystem>(),
                   Engine::Core::SystemPhase::Movement);
  world.add_system(std::make_unique<DuellistSystem>(),
                   Engine::Core::SystemPhase::Movement);
  world.add_system(std::make_unique<Game::Commander::RampageSystem>(),
                   Engine::Core::SystemPhase::Movement);
  world.add_system(std::make_unique<Game::Commander::ScrambleSystem>(),
                   Engine::Core::SystemPhase::Movement);
  world.add_system(std::make_unique<SaddleHorseSystem>(),
                   Engine::Core::SystemPhase::Movement);
  world.add_system(std::make_unique<VesselSystem>(),
                   Engine::Core::SystemPhase::Movement);
  world.add_system(std::make_unique<BodyContactSystem>(),
                   Engine::Core::SystemPhase::Movement);
  world.add_system(std::make_unique<UnitTraversalLayoutSystem>(),
                   Engine::Core::SystemPhase::Movement);
  world.add_system(std::make_unique<PatrolSystem>(),
                   Engine::Core::SystemPhase::Movement);
  world.add_system(std::make_unique<GuardSystem>(),
                   Engine::Core::SystemPhase::Movement);
  world.add_system(std::make_unique<OrderResumeSystem>(),
                   Engine::Core::SystemPhase::Movement);
  world.add_system(std::make_unique<QueuedMoveSystem>(),
                   Engine::Core::SystemPhase::Movement);
  world.add_system(std::make_unique<CompanyArrivalSystem>(),
                   Engine::Core::SystemPhase::Movement);
  world.add_system(std::make_unique<SkirmishScreenSystem>(
                       SkirmishScreenSystem::Services{.owners = session.owners()}),
                   Engine::Core::SystemPhase::Movement);
  world.add_system(std::make_unique<Game::Formation::ArmyFormationRuntime>(),
                   Engine::Core::SystemPhase::Movement);
  world.add_system(std::make_unique<FormationMoveDispatchSystem>(),
                   Engine::Core::SystemPhase::Movement);
  world.add_system(std::make_unique<Game::Formation::UnitLayoutStateSystem>(),
                   Engine::Core::SystemPhase::Movement);
  world.add_system(std::make_unique<ForestCoverSystem>(),
                   Engine::Core::SystemPhase::Movement);
  world.add_system(
      std::make_unique<RaftSystem>(RaftSystem::Services{.terrain = session.terrain()}),
      Engine::Core::SystemPhase::Movement);
  world.add_system(std::make_unique<DarkPortalSystem>(),
                   Engine::Core::SystemPhase::Movement);
  world.add_system(
      std::make_unique<FordSystem>(FordSystem::Services{.terrain = session.terrain()}),
      Engine::Core::SystemPhase::Movement);

  world.add_system(std::make_unique<EngagementSlotSystem>(),
                   Engine::Core::SystemPhase::Combat);
  world.add_system(std::make_unique<RpgEngagementSystem>(),
                   Engine::Core::SystemPhase::Combat);
  world.add_system(std::make_unique<CombatSystem>(), Engine::Core::SystemPhase::Combat);
  world.add_system(std::make_unique<CommanderSystem>(),
                   Engine::Core::SystemPhase::Combat);
  // After the commander system, which notices the dead: a commander who fell
  // this tick leaves his weapons on the field in the same tick.
  world.add_system(std::make_unique<CommanderLootSystem>(
                       CommanderLootSystem::Services{.owners = session.owners(),
                                                     .match_seed =
                                                         [&session] {
                                                           return session.rng().seed();
                                                         }}),
                   Engine::Core::SystemPhase::Combat);
  world.add_system(std::make_unique<HealingBeamSystem>(),
                   Engine::Core::SystemPhase::Combat);
  world.add_system(std::make_unique<HealingSystem>(),
                   Engine::Core::SystemPhase::Combat);
  world.add_system(std::make_unique<CaptureSystem>(),
                   Engine::Core::SystemPhase::Combat);
  world.add_system(std::make_unique<RockfallSystem>(RockfallSystem::Services{
                       .terrain = session.terrain(), .owners = session.owners()}),
                   Engine::Core::SystemPhase::Combat);
  world.add_system(std::make_unique<AISystem>(
                       AISystem::Services{.owners = session.owners(),
                                          .nations = session.nations(),
                                          .authority = !session.log_follower()}),
                   Engine::Core::SystemPhase::Strategy);
  world.add_system(
      std::make_unique<UndeadAwakeningSystem>(
          UndeadAwakeningSystem::Services{.terrain = session.terrain(),
                                          .owners = session.owners(),
                                          .nations = session.nations(),
                                          .stats = session.stats(),
                                          .economy = session.economy(),
                                          .match_seed =
                                              [&session] {
                                                return session.rng().seed();
                                              }}),
      Engine::Core::SystemPhase::Strategy);
  world.add_system(std::make_unique<CursedGoldVeinSystem>(
                       CursedGoldVeinSystem::Services{.terrain = session.terrain(),
                                                      .owners = session.owners(),
                                                      .economy = session.economy()}),
                   Engine::Core::SystemPhase::Strategy);
  world.add_system(std::make_unique<ProductionSystem>(),
                   Engine::Core::SystemPhase::Economy);
  world.add_system(std::make_unique<DismantleSystem>(),
                   Engine::Core::SystemPhase::Economy);
  world.add_system(std::make_unique<HomeSystem>(), Engine::Core::SystemPhase::Economy);
  world.add_system(std::make_unique<CivilianReportingSystem>(),
                   Engine::Core::SystemPhase::Economy);
  world.add_system(std::make_unique<FarmSystem>(), Engine::Core::SystemPhase::Economy);
  world.add_system(std::make_unique<CivilianDeliverySystem>(),
                   Engine::Core::SystemPhase::Economy);
  world.add_system(std::make_unique<ResourceDeliverySystem>(),
                   Engine::Core::SystemPhase::Economy);
  world.add_system(std::make_unique<NationEconomySystem>(),
                   Engine::Core::SystemPhase::Economy);
  world.add_system(std::make_unique<GatherLoopSystem>(),
                   Engine::Core::SystemPhase::Economy);
  world.add_system(std::make_unique<SettlementLifeSystem>(),
                   Engine::Core::SystemPhase::Economy);
  world.add_system(std::make_unique<TownGrowthSystem>(),
                   Engine::Core::SystemPhase::Economy);
  world.add_system(std::make_unique<Game::Wildlife::WildlifeSystem>(),
                   Engine::Core::SystemPhase::Ambient);
  world.add_system(std::make_unique<ShowcaseRoutineSystem>(),
                   Engine::Core::SystemPhase::Ambient);
  world.add_system(std::make_unique<TerrainAlignmentSystem>(),
                   Engine::Core::SystemPhase::Presentation);
  world.add_system(std::make_unique<CleanupSystem>(),
                   Engine::Core::SystemPhase::Cleanup);
}

} // namespace Game::Systems
