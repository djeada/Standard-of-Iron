#include <cmath>
#include <gtest/gtest.h>
#include <set>
#include <string>
#include <tuple>

#include "core/component_combat.h"
#include "core/component_commander.h"
#include "core/entity.h"
#include "core/world.h"
#include "game/map/terrain_service.h"
#include "game/systems/arrow_projectile.h"
#include "game/systems/combat_actions/combat_action_definition.h"
#include "game/systems/combat_actions/combat_action_events.h"
#include "game/systems/combat_actions/weapon_trace_sampling.h"
#include "game/systems/combat_system/combat_action_processor.h"
#include "game/systems/default_content.h"
#include "game/systems/formation_combat_geometry.h"
#include "game/systems/nation_registry.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/owner_registry.h"
#include "game/systems/projectile_system.h"
#include "game/systems/rpg_combat_system/rpg_targeting.h"
#include "game/systems/runtime_system_registry.h"
#include "units/commander_catalog.h"
#include "units/factory.h"
#include "units/unit.h"

namespace {

using Engine::Core::CommanderComponent;
using Engine::Core::RpgCommanderActionComponent;
using Engine::Core::TransformComponent;
using Engine::Core::UnitComponent;
using Game::Systems::CombatActions::CombatActionId;

struct CommanderCase {
  Game::Units::SpawnType commander;
  Game::Units::TroopType troop;
  CombatActionId signature_action;
  const char* name;
};

class CommanderDuelTest : public ::testing::Test,
                          public ::testing::WithParamInterface<CommanderCase> {
protected:
  void SetUp() override {
    auto& owners = Game::Systems::OwnerRegistry::instance();
    owners.clear();
    owners.register_owner_with_id(1, Game::Systems::OwnerType::Player, "Player");
    owners.set_owner_team(1, 1);
    owners.register_owner_with_id(2, Game::Systems::OwnerType::AI, "Enemy");
    owners.set_owner_team(2, 2);
    owners.set_local_player_id(1);

    auto& nations = Game::Systems::NationRegistry::instance();
    nations.clear();
    Game::Systems::initialize_default_content(nations);

    Game::Map::MapDefinition map_definition;
    map_definition.grid.width = 48;
    map_definition.grid.height = 48;
    map_definition.grid.tile_size = 1.0F;
    Game::Map::TerrainService::instance().initialize(map_definition);
    Game::Systems::NavGrid::initialize(48, 48);

    registry = std::make_shared<Game::Units::UnitFactoryRegistry>();
    Game::Units::register_built_in_units(*registry);
  }

  void TearDown() override {
    Game::Map::TerrainService::instance().clear();
    Game::Systems::NationRegistry::instance().clear();
    Game::Systems::OwnerRegistry::instance().clear();
  }

  auto spawn(Engine::Core::World& world,
             Game::Units::SpawnType type,
             int owner_id,
             const QVector3D& position,
             Game::Systems::NationID nation) -> Engine::Core::Entity* {
    Game::Units::SpawnParams params;
    params.position = position;
    params.player_id = owner_id;
    params.spawn_type = type;
    params.nation_id = nation;
    params.is_initial_spawn = true;
    auto unit = registry->create(type, world, params);
    if (!unit) {
      return nullptr;
    }
    auto* entity = world.get_entity(unit->id());
    if (entity != nullptr) {
      if (auto* unit_comp = entity->get_component<UnitComponent>()) {
        unit_comp->render_individuals_per_unit_override = 1;
        unit_comp->health = unit_comp->max_health = 200000;
      }
    }
    return entity;
  }

  static void order_attack(Engine::Core::Entity& attacker,
                           const Engine::Core::Entity& target) {
    auto* attack_target = attacker.add_component<Engine::Core::AttackTargetComponent>();
    attack_target->target_id = target.get_id();
    attack_target->should_chase = true;
  }

  std::shared_ptr<Game::Units::UnitFactoryRegistry> registry;
};

} // namespace

TEST(CommanderCatalogTest, EveryCommanderCarriesItsOwnSignatureMove) {
  auto const& definitions = Game::Units::all_commander_definitions();
  ASSERT_FALSE(definitions.empty());

  std::set<Game::Units::CommanderSignatureMove> moves;
  for (auto const& definition : definitions) {
    EXPECT_NE(definition.signature.move, Game::Units::CommanderSignatureMove::None)
        << definition.id << " has no signature duel move";
    EXPECT_FALSE(definition.signature.display_name.empty()) << definition.id;
    EXPECT_GT(definition.signature.cooldown_seconds, 0.0F) << definition.id;
    EXPECT_GE(definition.signature.damage_multiplier, 1.0F) << definition.id;
    moves.insert(definition.signature.move);
  }

  EXPECT_EQ(moves.size(), definitions.size())
      << "two commanders share a signature move; each one has to fight like itself";
}

TEST_F(CommanderDuelTest, DuellistsCloseToWithinTheirWeaponsReach) {
  struct Pair {
    Game::Units::SpawnType a;
    Game::Units::SpawnType b;
    float max_settled;
    const char* name;
  };
  for (auto const& pair : {Pair{Game::Units::SpawnType::RomanVeteranConsul,
                                Game::Units::SpawnType::CarthageSwordCommander,
                                1.45F,
                                "sword commanders"},
                           Pair{Game::Units::SpawnType::RomanVeteranConsul,
                                Game::Units::SpawnType::Swordsman,
                                1.40F,
                                "commander against a swordsman"}}) {
    Engine::Core::World world;
    Game::Systems::register_runtime_systems(world);
    auto* one = spawn(world,
                      pair.a,
                      1,
                      QVector3D(-6.0F, 0.0F, 0.0F),
                      Game::Systems::NationID::RomanRepublic);
    auto* two = spawn(world,
                      pair.b,
                      2,
                      QVector3D(6.0F, 0.0F, 0.0F),
                      Game::Systems::NationID::Carthage);
    ASSERT_NE(one, nullptr) << pair.name;
    ASSERT_NE(two, nullptr) << pair.name;
    order_attack(*one, *two);
    order_attack(*two, *one);
    for (int tick = 0; tick < 400; ++tick) {
      world.update(0.05F);
    }

    auto const* ta = one->get_component<TransformComponent>();
    auto const* tb = two->get_component<TransformComponent>();
    ASSERT_NE(ta, nullptr);
    ASSERT_NE(tb, nullptr);
    float const settled =
        std::hypot(tb->position.x - ta->position.x, tb->position.z - ta->position.z);
    auto const geometry = Game::Systems::FormationCombat::contact_geometry(*one, *two);

    EXPECT_LT(settled, pair.max_settled) << pair.name << " fights at arm's length";
    EXPECT_GT(settled, geometry.contact_center_distance)
        << pair.name << " has walked into its opponent";
  }
}

TEST_F(CommanderDuelTest, SiegeEnginesNeitherShootNorBrawlWithAnEnemyOnTopOfThem) {
  Engine::Core::World world;
  Game::Systems::register_runtime_systems(world);

  auto* ballista = spawn(world,
                         Game::Units::SpawnType::Ballista,
                         1,
                         QVector3D(0.0F, 0.0F, 0.0F),
                         Game::Systems::NationID::RomanRepublic);
  auto* brawler = spawn(world,
                        Game::Units::SpawnType::Swordsman,
                        2,
                        QVector3D(1.2F, 0.0F, 0.0F),
                        Game::Systems::NationID::Carthage);
  ASSERT_NE(ballista, nullptr);
  ASSERT_NE(brawler, nullptr);
  order_attack(*brawler, *ballista);
  order_attack(*ballista, *brawler);

  auto* projectiles = world.get_system<Game::Systems::ProjectileSystem>();
  ASSERT_NE(projectiles, nullptr);
  auto const* brawler_unit = brawler->get_component<Engine::Core::UnitComponent>();
  ASSERT_NE(brawler_unit, nullptr);
  ASSERT_EQ(brawler_unit->health, brawler_unit->max_health);

  std::size_t seen = 0;
  int shots = 0;
  int locked_frames = 0;
  int engine_alive_frames = 0;
  for (int tick = 0; tick < 400; ++tick) {
    world.update(0.05F);
    auto const* unit = ballista->get_component<Engine::Core::UnitComponent>();
    auto const* attack = ballista->get_component<Engine::Core::AttackComponent>();
    bool const alive = unit != nullptr && unit->health > 0;
    std::size_t const now =
        projectiles->projectiles().size() + projectiles->spent_projectiles().size();
    if (alive) {
      ++engine_alive_frames;
      if (attack != nullptr && attack->in_melee_lock) {
        ++locked_frames;
      }
      if (now > seen) {
        shots += static_cast<int>(now - seen);
      }
    }
    seen = std::max(seen, now);
  }

  ASSERT_GT(engine_alive_frames, 20)
      << "the ballista never stood with the swordsman on it";
  EXPECT_EQ(shots, 0) << "the swordsman is inside the ballista's minimum range";
  EXPECT_EQ(locked_frames, 0)
      << "an engine that cannot melee may not enter a melee lock";
  EXPECT_EQ(brawler_unit->health, brawler_unit->max_health)
      << "a siege engine is harmless at arm's length";
}

TEST_F(CommanderDuelTest, SiegeEnginesStillShootWhenNothingIsOnTopOfThem) {
  Engine::Core::World world;
  Game::Systems::register_runtime_systems(world);

  auto* ballista = spawn(world,
                         Game::Units::SpawnType::Ballista,
                         1,
                         QVector3D(0.0F, 0.0F, 0.0F),
                         Game::Systems::NationID::RomanRepublic);
  auto* quarry = spawn(world,
                       Game::Units::SpawnType::Swordsman,
                       2,
                       QVector3D(12.0F, 0.0F, 0.0F),
                       Game::Systems::NationID::Carthage);
  ASSERT_NE(ballista, nullptr);
  ASSERT_NE(quarry, nullptr);
  quarry->get_component<UnitComponent>()->speed = 0.0F;
  order_attack(*ballista, *quarry);

  auto* projectiles = world.get_system<Game::Systems::ProjectileSystem>();
  ASSERT_NE(projectiles, nullptr);

  std::size_t fired = 0;
  for (int tick = 0; tick < 300; ++tick) {
    world.update(0.05F);
    fired = std::max(fired,
                     projectiles->projectiles().size() +
                         projectiles->spent_projectiles().size());
  }
  EXPECT_GT(fired, 0U) << "the melee-lock rule has silenced siege entirely";
}

TEST_F(CommanderDuelTest, ShootersSwitchToTheirSidearmWhenLocked) {
  for (auto const spawn_type : {Game::Units::SpawnType::Archer,
                                Game::Units::SpawnType::SkeletonArcher,
                                Game::Units::SpawnType::GravePriest}) {
    Engine::Core::World world;
    Game::Systems::register_runtime_systems(world);
    auto* shooter = spawn(world,
                          spawn_type,
                          1,
                          QVector3D(0.0F, 0.0F, 0.0F),
                          Game::Systems::NationID::RomanRepublic);
    auto* brawler = spawn(world,
                          Game::Units::SpawnType::Swordsman,
                          2,
                          QVector3D(1.2F, 0.0F, 0.0F),
                          Game::Systems::NationID::Carthage);
    ASSERT_NE(shooter, nullptr);
    ASSERT_NE(brawler, nullptr);
    order_attack(*brawler, *shooter);
    order_attack(*shooter, *brawler);

    int locked_frames = 0;
    int ranged_while_locked = 0;
    for (int tick = 0; tick < 400; ++tick) {
      world.update(0.05F);
      auto const* attack = shooter->get_component<Engine::Core::AttackComponent>();
      if (attack == nullptr || !attack->in_melee_lock) {
        continue;
      }
      ++locked_frames;
      if (attack->current_mode == Engine::Core::AttackComponent::CombatMode::Ranged) {
        ++ranged_while_locked;
      }
    }
    ASSERT_GT(locked_frames, 200) << static_cast<int>(spawn_type);
    EXPECT_LE(ranged_while_locked, 1) << static_cast<int>(spawn_type);
  }
}

TEST_P(CommanderDuelTest, CommanderThrowsItsSignatureInADuel) {
  Engine::Core::World world;
  Game::Systems::register_runtime_systems(world);

  auto* commander = spawn(world,
                          GetParam().commander,
                          1,
                          QVector3D(-4.0F, 0.0F, 0.0F),
                          Game::Systems::NationID::RomanRepublic);
  auto* rival = spawn(world,
                      Game::Units::SpawnType::Swordsman,
                      2,
                      QVector3D(0.0F, 0.0F, 0.0F),
                      Game::Systems::NationID::Carthage);
  ASSERT_NE(commander, nullptr);
  ASSERT_NE(rival, nullptr);

  auto const* definition = Game::Units::commander_definition(GetParam().troop);
  ASSERT_NE(definition, nullptr);

  auto* commander_comp = commander->get_component<CommanderComponent>();
  ASSERT_NE(commander_comp, nullptr);
  EXPECT_EQ(commander_comp->signature_move,
            static_cast<std::uint8_t>(definition->signature.move));

  order_attack(*commander, *rival);

  bool threw_signature = false;
  bool threw_routine = false;
  for (int tick = 0; tick < 600; ++tick) {
    world.update(0.05F);
    const auto* action = commander->get_component<RpgCommanderActionComponent>();
    if (action == nullptr || action->combat_action_id == 0U) {
      continue;
    }
    auto const id = static_cast<CombatActionId>(action->combat_action_id);
    threw_signature = threw_signature || id == GetParam().signature_action;

    threw_routine = threw_routine || id != GetParam().signature_action;
  }

  EXPECT_TRUE(threw_signature)
      << GetParam().name << " never used " << definition->signature.display_name;
  EXPECT_TRUE(threw_routine)
      << GetParam().name
      << " threw nothing but its signature; the move has to stay a moment, not a habit";
}

INSTANTIATE_TEST_SUITE_P(
    Commanders,
    CommanderDuelTest,
    ::testing::Values(CommanderCase{Game::Units::SpawnType::RomanLegionOrganizer,
                                    Game::Units::TroopType::RomanLegionOrganizer,
                                    CombatActionId::RtsCommanderThrust,
                                    "Fabius"},
                      CommanderCase{Game::Units::SpawnType::RomanVeteranConsul,
                                    Game::Units::TroopType::RomanVeteranConsul,
                                    CombatActionId::RtsCommanderCut,
                                    "Scipio"},
                      CommanderCase{Game::Units::SpawnType::CarthageSpearCommander,
                                    Game::Units::TroopType::CarthageSpearCommander,
                                    CombatActionId::RtsCommanderThrust,
                                    "Carthaginian spear commander"},
                      CommanderCase{Game::Units::SpawnType::CarthageSwordCommander,
                                    Game::Units::TroopType::CarthageSwordCommander,
                                    CombatActionId::RtsCommanderCut,
                                    "Hannibal"},
                      CommanderCase{Game::Units::SpawnType::RomanFieldCommander,
                                    Game::Units::TroopType::RomanFieldCommander,
                                    CombatActionId::RtsCommanderShot,
                                    "Marcellus"},
                      CommanderCase{Game::Units::SpawnType::CarthageBowCommander,
                                    Game::Units::TroopType::CarthageBowCommander,
                                    CombatActionId::RtsCommanderShot,
                                    "Carthaginian bow commander"}),
    [](const testing::TestParamInfo<CommanderCase>& info) {
      std::string name(info.param.name);
      for (char& character : name) {
        if (character == ' ') {
          character = '_';
        }
      }
      return name;
    });

TEST_F(CommanderDuelTest, SignatureLeavesAContactBurstForTheRenderer) {
  Engine::Core::World world;
  Game::Systems::register_runtime_systems(world);

  auto* commander = spawn(world,
                          Game::Units::SpawnType::CarthageSwordCommander,
                          1,
                          QVector3D(-4.0F, 0.0F, 0.0F),
                          Game::Systems::NationID::Carthage);
  auto* rival = spawn(world,
                      Game::Units::SpawnType::Swordsman,
                      2,
                      QVector3D(0.0F, 0.0F, 0.0F),
                      Game::Systems::NationID::RomanRepublic);
  ASSERT_NE(commander, nullptr);
  ASSERT_NE(rival, nullptr);

  order_attack(*commander, *rival);

  bool saw_burst = false;
  for (int tick = 0; tick < 600 && !saw_burst; ++tick) {
    world.update(0.05F);
    auto const* presentation =
        commander
            ->get_component<Engine::Core::CommanderSignaturePresentationComponent>();
    if (presentation == nullptr || presentation->entries.empty()) {
      continue;
    }
    saw_burst = true;
    auto const& entry = presentation->entries.back();
    EXPECT_EQ(entry.form, Engine::Core::CommanderSignatureForm::Cut);
    EXPECT_NEAR(std::hypot(entry.dir_x, entry.dir_z), 1.0F, 0.01F);

    auto const* commander_transform = commander->get_component<TransformComponent>();
    ASSERT_NE(commander_transform, nullptr);
    EXPECT_GT(std::hypot(entry.x - commander_transform->position.x,
                         entry.z - commander_transform->position.z),
              0.2F);
  }

  EXPECT_TRUE(saw_burst) << "a signature strike left no cue for the renderer to draw";
}

TEST_F(CommanderDuelTest, ContactBurstsExpireInsteadOfPilingUp) {
  Engine::Core::World world;
  Game::Systems::register_runtime_systems(world);

  auto* commander = spawn(world,
                          Game::Units::SpawnType::CarthageSwordCommander,
                          1,
                          QVector3D(-4.0F, 0.0F, 0.0F),
                          Game::Systems::NationID::Carthage);
  auto* rival = spawn(world,
                      Game::Units::SpawnType::Swordsman,
                      2,
                      QVector3D(0.0F, 0.0F, 0.0F),
                      Game::Systems::NationID::RomanRepublic);
  ASSERT_NE(commander, nullptr);
  ASSERT_NE(rival, nullptr);

  order_attack(*commander, *rival);

  std::size_t peak_entries = 0;
  for (int tick = 0; tick < 1200; ++tick) {
    world.update(0.05F);
    if (auto const* presentation =
            commander->get_component<
                Engine::Core::CommanderSignaturePresentationComponent>()) {
      peak_entries = std::max(peak_entries, presentation->entries.size());
    }
  }

  EXPECT_LE(peak_entries,
            Engine::Core::CommanderSignaturePresentationComponent::k_max_entries);
}

TEST_F(CommanderDuelTest, SweepSignatureCatchesASecondFighter) {
  Engine::Core::World world;
  Game::Systems::register_runtime_systems(world);

  auto* commander = spawn(world,
                          Game::Units::SpawnType::CarthageSpearCommander,
                          1,
                          QVector3D(-3.0F, 0.0F, 0.0F),
                          Game::Systems::NationID::Carthage);
  auto* rival = spawn(world,
                      Game::Units::SpawnType::Swordsman,
                      2,
                      QVector3D(0.0F, 0.0F, 0.0F),
                      Game::Systems::NationID::RomanRepublic);
  auto* bystander = spawn(world,
                          Game::Units::SpawnType::Swordsman,
                          2,
                          QVector3D(-0.2F, 0.0F, 1.2F),
                          Game::Systems::NationID::RomanRepublic);
  ASSERT_NE(commander, nullptr);
  ASSERT_NE(rival, nullptr);
  ASSERT_NE(bystander, nullptr);

  auto* bystander_unit = bystander->get_component<UnitComponent>();
  ASSERT_NE(bystander_unit, nullptr);
  const int bystander_health_before = bystander_unit->health;

  order_attack(*commander, *rival);

  for (int tick = 0; tick < 600; ++tick) {
    world.update(0.05F);
    if (bystander_unit->health < bystander_health_before) {
      break;
    }
  }

  EXPECT_LT(bystander_unit->health, bystander_health_before)
      << "a sweeping signature has to catch the fighters crowding the commander";
}

namespace {

using Engine::Core::CommanderSignaturePresentationComponent;
using Engine::Core::CommanderStrikeCue;

} // namespace

TEST_F(CommanderDuelTest, EveryCommanderLinkLeavesASwingCueNotOnlyTheSignature) {
  Engine::Core::World world;
  Game::Systems::register_runtime_systems(world);

  auto* commander = spawn(world,
                          Game::Units::SpawnType::CarthageSwordCommander,
                          1,
                          QVector3D(-4.0F, 0.0F, 0.0F),
                          Game::Systems::NationID::Carthage);
  auto* rival = spawn(world,
                      Game::Units::SpawnType::Swordsman,
                      2,
                      QVector3D(0.0F, 0.0F, 0.0F),
                      Game::Systems::NationID::RomanRepublic);
  ASSERT_NE(commander, nullptr);
  ASSERT_NE(rival, nullptr);
  order_attack(*commander, *rival);

  std::set<Engine::Core::CommanderSignatureForm> swing_forms;
  int swing_cues = 0;
  int impact_cues = 0;
  for (int tick = 0; tick < 800; ++tick) {
    world.update(0.05F);
    auto const* presentation =
        commander->get_component<CommanderSignaturePresentationComponent>();
    if (presentation == nullptr) {
      continue;
    }
    for (auto const& entry : presentation->entries) {
      if (entry.age > 0.0F) {
        continue;
      }
      if (entry.cue == CommanderStrikeCue::Swing) {
        ++swing_cues;
        swing_forms.insert(entry.form);
        EXPECT_GT(entry.reach,
                  0.5F * Game::Systems::CombatActions::drawn_reach(*commander))
            << "the arc drawn for a swing is as long as the weapon that swings it";
        EXPECT_NEAR(std::hypot(entry.dir_x, entry.dir_z), 1.0F, 0.01F);
      } else {
        ++impact_cues;
      }
    }
  }

  EXPECT_GE(swing_cues, 4) << "a commander chain left almost no swing arcs to draw";
  EXPECT_GE(swing_forms.size(), 2U)
      << "the chain's links all read as the same arc; the finisher and sweep "
         "should have their own form";
  EXPECT_GE(impact_cues, 2) << "ordinary links landed but left no impact burst";
}

TEST_F(CommanderDuelTest, APlayedCommanderLeavesTheSameStrikeCuesAsAnOrderedOne) {
  Engine::Core::World world;
  Game::Systems::register_runtime_systems(world);

  auto* commander = spawn(world,
                          Game::Units::SpawnType::RomanVeteranConsul,
                          1,
                          QVector3D(0.0F, 0.0F, 0.0F),
                          Game::Systems::NationID::RomanRepublic);
  auto* rival = spawn(world,
                      Game::Units::SpawnType::Swordsman,
                      2,
                      QVector3D(0.0F, 0.0F, 1.0F),
                      Game::Systems::NationID::Carthage);
  ASSERT_NE(commander, nullptr);
  ASSERT_NE(rival, nullptr);

  auto* commander_data = commander->get_component<CommanderComponent>();
  ASSERT_NE(commander_data, nullptr);
  commander_data->fpv_controlled = true;
  auto* rpg_health =
      Engine::Core::get_or_add_component<Engine::Core::RpgHealthComponent>(commander);
  ASSERT_NE(rpg_health, nullptr);
  rpg_health->active = true;

  auto* transform = commander->get_component<TransformComponent>();
  ASSERT_NE(transform, nullptr);
  transform->rotation.y = 0.0F;

  auto* combat_state =
      Engine::Core::get_or_add_component<Engine::Core::CombatStateComponent>(commander);
  auto* action =
      Engine::Core::get_or_add_component<RpgCommanderActionComponent>(commander);
  ASSERT_NE(action, nullptr);
  action->combat_action_id =
      static_cast<std::uint8_t>(CombatActionId::RpgSwordSlashLeft);
  Game::Systems::CombatActions::reset_combat_action_event_runtime(*action);

  int swing_cues = 0;
  int impact_cues = 0;
  for (int tick = 0; tick < 40; ++tick) {
    Game::Systems::Combat::process_authored_combat_action(
        &world, *commander, combat_state, 0.02F);
    auto const* presentation =
        commander
            ->get_component<Engine::Core::CommanderSignaturePresentationComponent>();
    if (presentation == nullptr) {
      continue;
    }
    for (auto const& entry : presentation->entries) {
      if (entry.age > 0.0F) {
        continue;
      }
      if (entry.cue == Engine::Core::CommanderStrikeCue::Swing) {
        ++swing_cues;
        EXPECT_NEAR(std::hypot(entry.dir_x, entry.dir_z), 1.0F, 0.01F);
      } else {
        ++impact_cues;
      }
    }
  }

  EXPECT_GE(swing_cues, 1)
      << "a played commander's swing left no arc to draw, so his blows land on a "
         "battlefield with nothing on it";
  EXPECT_GE(impact_cues, 1) << "a played commander's hit left no impact burst";
}

TEST_F(CommanderDuelTest, CommanderPressesIntoAFormationInsteadOfBeingShovedOut) {
  Engine::Core::World world;
  Game::Systems::register_runtime_systems(world);

  auto* commander = spawn(world,
                          Game::Units::SpawnType::RomanVeteranConsul,
                          1,
                          QVector3D(-5.0F, 0.0F, 0.0F),
                          Game::Systems::NationID::RomanRepublic);
  auto* block = spawn(world,
                      Game::Units::SpawnType::Spearman,
                      2,
                      QVector3D(0.0F, 0.0F, 0.0F),
                      Game::Systems::NationID::Carthage);
  ASSERT_NE(commander, nullptr);
  ASSERT_NE(block, nullptr);
  auto* block_unit = block->get_component<UnitComponent>();
  ASSERT_NE(block_unit, nullptr);
  block_unit->render_individuals_per_unit_override = 0;
  ASSERT_EQ(block_unit->health, block_unit->max_health);

  order_attack(*commander, *block);
  order_attack(*block, *commander);

  auto distance_to_block = [&] {
    auto const* a = commander->get_component<TransformComponent>();
    float nearest = 1.0e9F;
    for (auto const& soldier : Game::Systems::RpgCombat::live_soldier_targets(*block)) {
      nearest = std::min(nearest,
                         std::hypot(soldier.position.x() - a->position.x,
                                    soldier.position.z() - a->position.z));
    }
    return nearest;
  };

  float closest_after_contact = 1.0e9F;
  float farthest_after_contact = 0.0F;
  bool contact = false;
  for (int tick = 0; tick < 480; ++tick) {
    world.update(0.05F);
    auto const* attack = commander->get_component<Engine::Core::AttackComponent>();
    if (attack != nullptr && attack->in_melee_lock) {
      contact = true;
    }
    if (contact && tick >= 160) {
      float const d = distance_to_block();
      closest_after_contact = std::min(closest_after_contact, d);
      farthest_after_contact = std::max(farthest_after_contact, d);
    }
  }

  ASSERT_TRUE(contact) << "the commander never engaged the spear block";
  EXPECT_LT(farthest_after_contact, 3.2F)
      << "the commander was shoved out of the press by the block's flinches";
  EXPECT_LT(closest_after_contact, 1.6F)
      << "the commander's strikes never carried him into the block";
  EXPECT_LT(block_unit->health, block_unit->max_health)
      << "a commander pressed into a block has to be landing blows";
}

TEST_F(CommanderDuelTest, CommanderChainLinksAreNotCutOffMidSwing) {
  Engine::Core::World world;
  Game::Systems::register_runtime_systems(world);

  auto* commander = spawn(world,
                          Game::Units::SpawnType::CarthageSwordCommander,
                          1,
                          QVector3D(-4.0F, 0.0F, 0.0F),
                          Game::Systems::NationID::Carthage);
  auto* rival = spawn(world,
                      Game::Units::SpawnType::Swordsman,
                      2,
                      QVector3D(0.0F, 0.0F, 0.0F),
                      Game::Systems::NationID::RomanRepublic);
  ASSERT_NE(commander, nullptr);
  ASSERT_NE(rival, nullptr);
  order_attack(*commander, *rival);

  std::uint8_t previous_id = 0U;
  float previous_time = 0.0F;
  bool previous_running = false;
  bool previous_staggered = false;
  int links = 0;
  int cut_short = 0;
  for (int tick = 0; tick < 800; ++tick) {
    world.update(0.05F);
    auto const* action = commander->get_component<RpgCommanderActionComponent>();
    bool const staggered = commander->has_component<Engine::Core::StaggerComponent>();
    if (action == nullptr) {
      continue;
    }
    bool const restarted =
        action->action_running && (action->combat_action_id != previous_id ||
                                   action->normalized_action_time < previous_time);
    if (restarted && previous_running) {
      auto const* previous_definition =
          Game::Systems::CombatActions::find_combat_action_definition(
              static_cast<CombatActionId>(previous_id));
      if (previous_definition != nullptr && previous_definition->commander_only &&
          !staggered && !previous_staggered) {
        ++links;
        if (previous_time < 0.85F) {
          ++cut_short;
        }
      }
    }
    previous_id = action->combat_action_id;
    previous_time = action->normalized_action_time;
    previous_running = action->action_running;
    previous_staggered = staggered;
  }

  EXPECT_GE(links, 4) << "the commander never chained links";
  EXPECT_EQ(cut_short, 0) << "a link was replaced before its clip reached ExitSafe";
}

TEST_F(CommanderDuelTest, CommanderArrowsCarryTheCommanderStyle) {
  Engine::Core::World world;
  Game::Systems::register_runtime_systems(world);

  auto* commander = spawn(world,
                          Game::Units::SpawnType::RomanFieldCommander,
                          1,
                          QVector3D(-7.0F, 0.0F, 0.0F),
                          Game::Systems::NationID::RomanRepublic);
  auto* rival = spawn(world,
                      Game::Units::SpawnType::Swordsman,
                      2,
                      QVector3D(0.0F, 0.0F, 0.0F),
                      Game::Systems::NationID::RomanRepublic);
  ASSERT_NE(commander, nullptr);
  ASSERT_NE(rival, nullptr);
  if (auto* rival_unit = rival->get_component<UnitComponent>()) {
    rival_unit->speed = 0.0F;
  }
  order_attack(*commander, *rival);

  auto* projectiles = world.get_system<Game::Systems::ProjectileSystem>();
  ASSERT_NE(projectiles, nullptr);

  int routine = 0;
  int signature = 0;
  int other = 0;

  std::set<std::tuple<const Game::Systems::Projectile*, float, float, float>> seen;
  for (int tick = 0; tick < 400; ++tick) {
    world.update(0.05F);
    for (auto const& projectile : projectiles->projectiles()) {
      QVector3D const start = projectile->get_start();
      if (!seen.emplace(projectile.get(), start.x(), start.y(), start.z()).second) {
        continue;
      }
      auto const* arrow =
          dynamic_cast<const Game::Systems::ArrowProjectile*>(projectile.get());
      if (arrow == nullptr || arrow->get_attacker_id() != commander->get_id()) {
        continue;
      }
      switch (arrow->visual_style()) {
      case Game::Systems::ArrowVisualStyle::Commander:
        ++routine;
        break;
      case Game::Systems::ArrowVisualStyle::CommanderSignature:
        ++signature;
        EXPECT_GT(arrow->get_scale(), 1.5F);
        break;
      default:
        ++other;
        break;
      }
    }
  }

  EXPECT_GT(routine, 0) << "the bow commander's routine shots look like any archer's";
  EXPECT_GE(signature, 3) << "the point-blank volley signature should loose a fan of "
                             "three commander arrows";
  EXPECT_EQ(other, 0) << "a commander arrow fell back to the generic style";
}
