#include <QJsonObject>
#include <QVector3D>

#include <cmath>
#include <gtest/gtest.h>
#include <initializer_list>
#include <vector>

#include "core/component_gameplay.h"
#include "core/component_presentation.h"
#include "core/entity.h"
#include "core/event_manager.h"
#include "core/world.h"
#include "formation/unit_layout.h"
#include "formation/unit_layout_state_system.h"
#include "game/command/command.h"
#include "game/command/command_dispatcher.h"
#include "save/serialization.h"
#include "systems/combat_system/combat_hit_resolver.h"
#include "systems/combat_system/combat_utils.h"
#include "systems/combat_system/damage_application.h"
#include "systems/combat_system/formation_soldier_walk.h"
#include "systems/combat_system/threat_alert.h"
#include "systems/defensive_unit_layout_service.h"
#include "systems/movement/order_service.h"
#include "systems/movement/route_follow_system_gate.h"
#include "systems/nation_loader.h"
#include "systems/nation_registry.h"
#include "systems/owner_registry.h"
#include "systems/projectile_system.h"
#include "units/spawn_type.h"

using namespace Engine::Core;
using namespace Game::Systems;

namespace {

class DefensiveUnitLayoutTest : public ::testing::Test {
protected:
  void SetUp() override {
    world = std::make_unique<World>();
    OwnerRegistry::instance().clear();

    auto const nations = NationLoader::load_default_nations();
    ASSERT_FALSE(nations.empty());
    auto& registry = NationRegistry::instance();
    registry.clear();
    registry.clear_player_assignments();
    for (const auto& nation : nations) {
      registry.register_nation(nation);
    }
  }

  auto spawn(NationID nation,
             Game::Units::SpawnType type = Game::Units::SpawnType::Swordsman,
             float x = 0.0F,
             float z = 0.0F) -> Entity* {
    auto* entity = world->create_entity();
    entity->add_component<TransformComponent>(x, 0.0F, z);
    auto* unit = entity->add_component<UnitComponent>(400, 400, 2.0F, 12.0F);
    unit->owner_id = 1;
    unit->spawn_type = type;
    unit->nation_id = nation;
    entity->add_component<MovementComponent>();
    entity->add_component<AttackComponent>(8.0F, 20, 1.0F);
    return entity;
  }

  void initialize_layouts() { layouts.update(world.get(), 1.0F / 60.0F); }

  void issue_guard(std::initializer_list<Entity*> entities, bool active = true) {
    std::vector<EntityID> ids;
    ids.reserve(entities.size());
    for (auto* entity : entities) {
      ids.push_back(entity->get_id());
    }
    Game::Command::Command command{};
    command.source = Game::Command::Source::LocalPlayer;
    command.owner_id = 1;
    command.payload =
        Game::Command::SetGuard{.units = std::move(ids), .active = active};
    Game::Command::dispatch(*world, command);
  }

  void advance(float seconds, float step = 1.0F / 60.0F) {
    for (float elapsed = 0.0F; elapsed < seconds; elapsed += step) {
      layouts.update(world.get(), step);
    }
  }

  static auto layout(const Entity& entity) -> const UnitLayoutStateComponent* {
    return entity.get_component<UnitLayoutStateComponent>();
  }

  std::unique_ptr<World> world;
  Game::Formation::UnitLayoutStateSystem layouts;
};

TEST_F(DefensiveUnitLayoutTest, NationDataDescribesOneUnitsInternalLayout) {
  auto const& registry = NationRegistry::instance();
  auto const* roman = registry.get_nation(NationID::RomanRepublic);
  auto const* carthage = registry.get_nation(NationID::Carthage);
  auto const* sepulcher = registry.get_nation(NationID::IronSepulcher);

  ASSERT_NE(roman, nullptr);
  ASSERT_NE(carthage, nullptr);
  ASSERT_NE(sepulcher, nullptr);
  ASSERT_TRUE(roman->defensive_unit_layout.has_value());
  ASSERT_TRUE(carthage->defensive_unit_layout.has_value());
  EXPECT_FALSE(sepulcher->defensive_unit_layout.has_value());

  EXPECT_EQ(roman->defensive_unit_layout->id, "testudo");
  EXPECT_EQ(carthage->defensive_unit_layout->id, "shield_wall");
  EXPECT_GT(roman->defensive_unit_layout->form_seconds,
            carthage->defensive_unit_layout->form_seconds);
  EXPECT_LT(roman->defensive_unit_layout->frontal_missile_multiplier,
            carthage->defensive_unit_layout->frontal_missile_multiplier);
  EXPECT_GT(carthage->defensive_unit_layout->move_speed_multiplier,
            roman->defensive_unit_layout->move_speed_multiplier);
}

TEST_F(DefensiveUnitLayoutTest, RomeUsesAShellAndCarthageUsesAnOpenShieldWall) {
  auto& library = Game::Formation::UnitLayoutLibrary::instance();
  auto const roman = library.resolve("rome", "shield_wall");
  auto const carthage = library.resolve("carthage", "shield_wall");

  ASSERT_NE(roman, Game::Formation::k_invalid_layout);
  ASSERT_NE(carthage, Game::Formation::k_invalid_layout);
  EXPECT_EQ(library.style(roman).shape, Game::Formation::UnitLayoutShape::Shell);
  EXPECT_EQ(library.style(carthage).shape, Game::Formation::UnitLayoutShape::Arc);
  EXPECT_LT(library.style(roman).lateral_spacing_scale,
            library.style(carthage).lateral_spacing_scale);
  EXPECT_LT(library.style(roman).depth_spacing_scale,
            library.style(carthage).depth_spacing_scale);
}

TEST_F(DefensiveUnitLayoutTest, TheTestudoLeavesEveryManAPlaceToStand) {
  auto& library = Game::Formation::UnitLayoutLibrary::instance();
  auto const shell = library.resolve("rome", "shield_wall");
  ASSERT_NE(shell, Game::Formation::k_invalid_layout);

  // A legionary's own body and the spacing a company of them stands at.
  constexpr float k_spacing = 1.0F;
  constexpr float k_legionary_radius = 0.31F;
  float const gap = Combat::soldier_place_gap(k_spacing, k_legionary_radius);

  for (int count : {12, 18, 25}) {
    auto const places = Game::Formation::UnitLayoutSystem::instance().compute(
        shell, count, 5, k_spacing, 7U);
    ASSERT_EQ(places.size(), static_cast<std::size_t>(count));
    for (std::size_t i = 0; i < places.size(); ++i) {
      for (std::size_t j = i + 1; j < places.size(); ++j) {
        float const dx = places[i].offset_x - places[j].offset_x;
        float const dz = places[i].offset_z - places[j].offset_z;
        EXPECT_GE(std::hypot(dx, dz), gap)
            << count << " men: places " << i << " and " << j
            << " are closer than two walking soldiers will stand, so the second "
               "never reaches the shell; a tighter testudo left a third of the "
               "company milling outside it";
      }
    }
  }
}

TEST_F(DefensiveUnitLayoutTest, TheShellIsPublishedByDegreesAndWholeOnceFormed) {
  auto* roman = spawn(NationID::RomanRepublic);
  initialize_layouts();
  auto const published = [&]() {
    auto const* presentation = publish_creature_presentation(roman, world.get());
    return presentation != nullptr ? presentation->defensive_layout_amount : -1.0F;
  };
  EXPECT_FLOAT_EQ(published(), 0.0F);

  issue_guard({roman});
  advance(1.5F);
  ASSERT_FALSE(DefensiveUnitLayoutService::is_formed(*roman));
  float const closing_up = published();
  EXPECT_GT(closing_up, 0.0F);
  EXPECT_LT(closing_up, layout(*roman)->transition_progress)
      << "shields lag the feet: most of the shell goes up once the men stand "
         "together, not while they are still walking in";

  advance(2.0F);
  ASSERT_TRUE(DefensiveUnitLayoutService::is_formed(*roman));
  EXPECT_FLOAT_EQ(published(), 1.0F);

  issue_guard({roman}, false);
  advance(0.05F);
  EXPECT_FLOAT_EQ(published(), 0.0F)
      << "the order ends at once; the renderer brings the shields down in its "
         "own time, so the simulation keeps no second clock for it";
}

TEST_F(DefensiveUnitLayoutTest, AReversedOrderRetracesOnlyTheWorkAlreadyDone) {
  auto* cohort = spawn(NationID::RomanRepublic);
  initialize_layouts();
  issue_guard({cohort});
  advance(1.0F);
  float const raised = layouts.formed_ratio(*cohort);
  ASSERT_NEAR(raised, 0.33F, 0.02F);
  issue_guard({cohort}, false);
  layouts.update(world.get(), 0.0F);
  EXPECT_NEAR(layouts.formed_ratio(*cohort), raised, 0.001F);
  advance(0.14F);
  float const lowered = layouts.formed_ratio(*cohort);
  EXPECT_LT(lowered, raised);
  issue_guard({cohort});
  layouts.update(world.get(), 0.0F);
  EXPECT_NEAR(layouts.formed_ratio(*cohort), lowered, 0.001F);
  EXPECT_FALSE(DefensiveUnitLayoutService::is_formed(*cohort));
  advance(2.5F);
  EXPECT_TRUE(DefensiveUnitLayoutService::is_formed(*cohort));
}

TEST_F(DefensiveUnitLayoutTest, ManualMarchKeepsShieldsUpAndStopsAtTheNewPost) {
  for (auto nation : {NationID::RomanRepublic, NationID::Carthage}) {
    auto* cohort = spawn(nation);
    initialize_layouts();
    const auto* unit = cohort->get_component<UnitComponent>();
    float const pace = formation_navigation_speed(*cohort, *unit, nullptr);
    issue_guard({cohort});
    advance(3.2F);
    auto* guard = cohort->get_component<GuardModeComponent>();
    ASSERT_NE(guard, nullptr);
    auto const* profile = DefensiveUnitLayoutService::profile_for(*cohort);
    ASSERT_NE(profile, nullptr);
    ASSERT_LT(profile->move_speed_multiplier, 0.65F);
    for (auto kind : {MoveOrderKind::PlayerMove, MoveOrderKind::FormationMove}) {
      OrderService::prepare_for_move(cohort, kind, false);
      advance(0.05F);
      EXPECT_TRUE(guard->active);
      EXPECT_TRUE(DefensiveUnitLayoutService::is_formed(*cohort));
      EXPECT_FLOAT_EQ(formation_navigation_speed(*cohort, *unit, nullptr),
                      pace * profile->move_speed_multiplier);
      auto* transform = cohort->get_component<TransformComponent>();
      transform->position.z += 5.0F;
      Combat::send_guard_home(*world, cohort);
      EXPECT_FALSE(guard->returning_to_guard_position);
      OrderService::apply_stop(cohort);
      Combat::send_guard_home(*world, cohort);
      EXPECT_FLOAT_EQ(guard->guard_position_z, transform->position.z);
      EXPECT_FALSE(cohort->get_component<MovementComponent>()->get_has_target());
    }
    OrderService::prepare_for_move(cohort, MoveOrderKind::AttackMove, false);
    advance(0.05F);
    EXPECT_FALSE(guard->active);
    EXPECT_FLOAT_EQ(formation_navigation_speed(*cohort, *unit, nullptr), pace);
  }
}

TEST_F(DefensiveUnitLayoutTest, AVolleyCannotTurnABracedMarchIntoRetaliation) {
  auto* cohort = spawn(NationID::RomanRepublic);
  auto* archers =
      spawn(NationID::Carthage, Game::Units::SpawnType::Archer, 0.0F, 14.0F);
  archers->get_component<UnitComponent>()->owner_id = 2;
  archers->get_component<AttackComponent>()->range = 18.0F;
  initialize_layouts();
  issue_guard({cohort});
  advance(3.2F);
  OrderService::prepare_for_move(cohort, MoveOrderKind::PlayerMove, false);
  Combat::answer_attacker(
      world.get(), cohort, archers, Combat::AnswerPolicy::KeepCurrentFight);
  auto const* intent = cohort->get_component<PlayerOrderIntentComponent>();
  ASSERT_NE(intent, nullptr);
  EXPECT_EQ(intent->kind, PlayerOrderIntentKind::ManualMove);
  EXPECT_FALSE(cohort->has_component<AttackTargetComponent>());
  archers->get_component<TransformComponent>()->position.z = 0.6F;
  EXPECT_TRUE(
      Combat::may_engage(cohort, archers, Combat::EngagementTrigger::Retaliation));
}

TEST_F(DefensiveUnitLayoutTest, AnEscortAndOrdinaryGuardStillLeaveOnMove) {
  auto* escort = spawn(NationID::RomanRepublic);
  auto* archers = spawn(NationID::RomanRepublic, Game::Units::SpawnType::Archer);
  issue_guard({escort, archers});
  escort->get_component<GuardModeComponent>()->guarded_entity_id = archers->get_id();
  for (auto* moving : {escort, archers}) {
    OrderService::prepare_for_move(moving, MoveOrderKind::PlayerMove, false);
    EXPECT_FALSE(moving->get_component<GuardModeComponent>()->active);
  }
}

TEST_F(DefensiveUnitLayoutTest, ArrowsUseTheLaunchSideEvenIfTheShooterMovesOrDies) {
  auto* cohort = spawn(NationID::RomanRepublic);
  auto* wall = spawn(NationID::Carthage);
  auto* attacker =
      spawn(NationID::Carthage, Game::Units::SpawnType::Archer, 0.0F, -10.0F);
  attacker->get_component<UnitComponent>()->owner_id = 2;
  attacker->get_component<AttackComponent>()->current_mode =
      AttackComponent::CombatMode::Melee;
  initialize_layouts();
  issue_guard({cohort, wall});
  advance(3.2F);
  auto shoot = [&](Entity& target, EntityID shooter, float z) {
    auto hit = Combat::resolve_projectile_impact_hit(
        world.get(),
        {.contact = {.attacker_id = shooter,
                     .target_id = target.get_id(),
                     .from_projectile = true,
                     .projectile_kind = ProjectileKind::Arrow,
                     .projectile_origin = QVector3D(0.0F, 2.0F, z)},
         .explicit_raw_damage = 100});
    return hit.damage.effective_damage;
  };
  auto const front = shoot(*cohort, attacker->get_id(), 10.0F);
  EXPECT_LT(front, 25);
  EXPECT_EQ(shoot(*cohort, 0, 10.0F), front);
  auto const roof = shoot(*cohort, 0, -10.0F);
  EXPECT_GT(roof, front);
  EXPECT_LT(roof, 50);
  EXPECT_GT(shoot(*wall, 0, 10.0F), front);
  EXPECT_GE(shoot(*wall, 0, -10.0F), 100);
  issue_guard({cohort}, false);
  advance(0.05F);
  EXPECT_EQ(shoot(*cohort, attacker->get_id(), 10.0F), 100);
}

TEST_F(DefensiveUnitLayoutTest,
       AVolleyReportsTheBlockWithoutAnotherBurstOrSpentArrows) {
  auto* cohort = spawn(NationID::RomanRepublic);
  auto* archer = spawn(NationID::Carthage, Game::Units::SpawnType::Archer, 0.0F, 10.0F);
  archer->get_component<UnitComponent>()->owner_id = 2;
  initialize_layouts();
  issue_guard({cohort});
  advance(3.2F);
  std::vector<LayoutImpact> impacts;
  ScopedEventSubscription<CombatHitEvent> const subscription(
      [&](const CombatHitEvent& event) { impacts.push_back(event.layout_impact); });
  ProjectileSystem shots;
  for (bool const damaging : {true, false}) {
    shots.spawn_arrow({0.0F, 1.5F, 10.0F},
                      {0.0F, 0.5F, 0.0F},
                      {},
                      20.0F,
                      false,
                      ProjectileKind::Arrow,
                      damaging,
                      100,
                      archer->get_id(),
                      cohort->get_id());
  }
  shots.update(world.get(), 1.0F);
  ASSERT_EQ(shots.impacts().size(), 2U);
  ASSERT_EQ(impacts.size(), 1U);
  EXPECT_EQ(impacts.front(), LayoutImpact::Shielded);
  for (auto const& impact : shots.impacts()) {
    EXPECT_TRUE(impact.hit_target);
    EXPECT_TRUE(impact.shield_contact);
    EXPECT_EQ(impact.target_id, cohort->get_id());
  }
  EXPECT_TRUE(shots.impacts().front().damage_applied);
  EXPECT_EQ(shots.impacts().front().position.y(),
            DefensiveUnitLayoutService::shield_surface_y(*cohort));
  EXPECT_FALSE(shots.impacts().back().damage_applied);
  EXPECT_TRUE(shots.spent_projectiles().empty());
  EXPECT_TRUE(world->render_effects_frame().projectile_impacts.empty());
}

TEST_F(DefensiveUnitLayoutTest, OnlyAnIncomingMissileRingsAgainstTheShield) {
  auto* cohort = spawn(NationID::RomanRepublic);
  auto* attacker =
      spawn(NationID::Carthage, Game::Units::SpawnType::Archer, 0.0F, -10.0F);
  attacker->get_component<UnitComponent>()->owner_id = 2;
  initialize_layouts();
  issue_guard({cohort});
  advance(3.2F);
  std::vector<LayoutImpact> impacts;
  ScopedEventSubscription<CombatHitEvent> const subscription(
      [&](const CombatHitEvent& event) { impacts.push_back(event.layout_impact); });
  auto impact = [&](ProjectileKind kind, bool unaimed = false) {
    return Combat::resolve_projectile_impact_hit(
        world.get(),
        {.contact = {.attacker_id = attacker->get_id(),
                     .target_id = cohort->get_id(),
                     .contact_point = QVector3D(0.1F, 0.3F, 0.0F),
                     .from_projectile = true,
                     .projectile_kind = kind,
                     .unaimed = unaimed,
                     .projectile_origin = QVector3D(0.0F, 2.0F, 10.0F)},
         .explicit_raw_damage = 100});
  };
  auto const arrow = impact(ProjectileKind::Arrow);
  EXPECT_TRUE(arrow.damage.blocked());
  EXPECT_EQ(arrow.contact.contact_point.y(),
            DefensiveUnitLayoutService::shield_surface_y(*cohort));
  EXPECT_FALSE(impact(ProjectileKind::CursedArrow, true).damage.blocked());
  auto const stone = impact(ProjectileKind::Stone);
  EXPECT_FALSE(stone.damage.blocked());
  EXPECT_EQ(stone.damage.effective_damage, 100);
  ASSERT_EQ(impacts.size(), 3U);
  EXPECT_EQ(impacts[0], LayoutImpact::Shielded);
  EXPECT_EQ(impacts[1], LayoutImpact::Neutral) << "an existing curse has no impact";
  EXPECT_EQ(impacts[2], LayoutImpact::Neutral) << "siege stones bypass shields";
  auto const* contact = cohort->get_component<RpgContactPresentationComponent>();
  ASSERT_NE(contact, nullptr);
  ASSERT_EQ(contact->entries.size(), 1U);
  EXPECT_EQ(contact->entries.front().outcome, RpgContactOutcome::Block);
}

TEST_F(DefensiveUnitLayoutTest, UnderTheRoofSwordsHaveLittleRoomToStrike) {
  auto* cohort = spawn(NationID::RomanRepublic);
  auto* enemy =
      spawn(NationID::Carthage, Game::Units::SpawnType::Swordsman, 0.0F, 3.0F);
  enemy->get_component<UnitComponent>()->owner_id = 2;
  initialize_layouts();
  issue_guard({cohort});
  advance(3.2F);
  std::vector<LayoutImpact> impacts;
  ScopedEventSubscription<CombatHitEvent> const subscription(
      [&](const CombatHitEvent& event) { impacts.push_back(event.layout_impact); });
  auto const strike = [&](Entity* from, Entity* to, int raw = 100) {
    return Combat::apply_unit_damage(world.get(), to, raw, from->get_id())
        .applied_damage;
  };
  EXPECT_LT(strike(cohort, enemy), 50);
  EXPECT_EQ(strike(enemy, cohort, 1), 1);
  EXPECT_GE(strike(enemy, cohort), 90);
  enemy->get_component<TransformComponent>()->position.z = -3.0F;
  EXPECT_GT(strike(enemy, cohort), 125);
  issue_guard({cohort}, false);
  advance(0.05F);
  EXPECT_EQ(strike(cohort, enemy), 100);
  EXPECT_EQ(strike(enemy, cohort, 20), 20);

  ASSERT_EQ(impacts.size(), 6U);
  EXPECT_EQ(impacts[0], LayoutImpact::Neutral) << "only the attacker was hindered";
  EXPECT_EQ(impacts[1], LayoutImpact::Neutral) << "rounding erased the reduction";
  EXPECT_EQ(impacts[2], LayoutImpact::Shielded);
  EXPECT_EQ(impacts[3], LayoutImpact::Exposed);
  EXPECT_EQ(impacts[4], LayoutImpact::Neutral);
  EXPECT_EQ(impacts[5], LayoutImpact::Neutral) << "the shields have unlocked";
}

TEST_F(DefensiveUnitLayoutTest, ASelectedSingleUnitCanFormTestudoByItself) {
  auto* roman = spawn(NationID::RomanRepublic);
  initialize_layouts();
  issue_guard({roman});

  advance(0.05F);
  ASSERT_NE(layout(*roman), nullptr);
  EXPECT_EQ(layout(*roman)->state,
            static_cast<std::uint8_t>(Game::Formation::UnitLayoutState::Defensive));
  EXPECT_FALSE(DefensiveUnitLayoutService::is_formed(*roman));

  advance(3.1F);
  EXPECT_TRUE(DefensiveUnitLayoutService::is_formed(*roman));
}

TEST_F(DefensiveUnitLayoutTest, SelectedUnitsDoNotReceiveInterUnitSlotsOrMoveOrders) {
  auto* left = spawn(NationID::RomanRepublic, Game::Units::SpawnType::Swordsman, -9.0F);
  auto* right =
      spawn(NationID::RomanRepublic, Game::Units::SpawnType::Swordsman, 11.0F);
  initialize_layouts();

  issue_guard({left, right});
  advance(3.2F);

  auto const* left_transform = left->get_component<TransformComponent>();
  auto const* right_transform = right->get_component<TransformComponent>();
  auto const* left_movement = left->get_component<MovementComponent>();
  auto const* right_movement = right->get_component<MovementComponent>();
  ASSERT_NE(left_transform, nullptr);
  ASSERT_NE(right_transform, nullptr);
  ASSERT_NE(left_movement, nullptr);
  ASSERT_NE(right_movement, nullptr);
  EXPECT_FLOAT_EQ(left_transform->position.x, -9.0F);
  EXPECT_FLOAT_EQ(right_transform->position.x, 11.0F);
  EXPECT_FALSE(left_movement->get_has_target());
  EXPECT_FALSE(right_movement->get_has_target());
  EXPECT_TRUE(DefensiveUnitLayoutService::is_formed(*left));
  EXPECT_TRUE(DefensiveUnitLayoutService::is_formed(*right));
}

TEST_F(DefensiveUnitLayoutTest, EachFactionUsesItsOwnFormationTime) {
  auto* roman =
      spawn(NationID::RomanRepublic, Game::Units::SpawnType::Swordsman, -3.0F);
  auto* carthage = spawn(NationID::Carthage, Game::Units::SpawnType::Swordsman, 3.0F);
  initialize_layouts();
  issue_guard({roman, carthage});

  advance(2.1F);
  EXPECT_FALSE(DefensiveUnitLayoutService::is_formed(*roman));
  EXPECT_TRUE(DefensiveUnitLayoutService::is_formed(*carthage));

  advance(1.0F);
  EXPECT_TRUE(DefensiveUnitLayoutService::is_formed(*roman));
}

TEST_F(DefensiveUnitLayoutTest, IneligibleTroopsKeepTheirOrdinaryLayout) {
  auto* archer = spawn(NationID::RomanRepublic, Game::Units::SpawnType::Archer);
  initialize_layouts();
  auto const normal_layout = layout(*archer)->layout_id;

  issue_guard({archer});
  advance(4.0F);

  EXPECT_FALSE(DefensiveUnitLayoutService::is_active(*archer));
  EXPECT_EQ(layout(*archer)->layout_id, normal_layout);
  EXPECT_NE(layout(*archer)->state,
            static_cast<std::uint8_t>(Game::Formation::UnitLayoutState::Defensive));
}

TEST_F(DefensiveUnitLayoutTest, BonusesWaitUntilTheInternalRanksAreLocked) {
  auto* roman = spawn(NationID::RomanRepublic);
  initialize_layouts();
  issue_guard({roman});
  advance(1.0F);

  EXPECT_TRUE(DefensiveUnitLayoutService::is_active(*roman));
  EXPECT_FALSE(DefensiveUnitLayoutService::is_formed(*roman));
  EXPECT_FLOAT_EQ(DefensiveUnitLayoutService::move_speed_multiplier(*roman), 1.0F);
  EXPECT_FLOAT_EQ(DefensiveUnitLayoutService::attack_output_multiplier(*roman), 1.0F);

  advance(2.1F);
  EXPECT_LT(DefensiveUnitLayoutService::move_speed_multiplier(*roman), 0.5F);
  EXPECT_LT(DefensiveUnitLayoutService::attack_output_multiplier(*roman), 0.5F);
  EXPECT_TRUE(DefensiveUnitLayoutService::blocks_charge(*roman));
  EXPECT_TRUE(DefensiveUnitLayoutService::holds_position(*roman));
}

TEST_F(DefensiveUnitLayoutTest, TestudoProtectsFrontAndPunishesRearExposure) {
  auto* roman = spawn(NationID::RomanRepublic);
  initialize_layouts();
  issue_guard({roman});
  advance(3.2F);

  auto* transform = roman->get_component<TransformComponent>();
  ASSERT_NE(transform, nullptr);
  transform->rotation.y = 0.0F;
  QVector3D const front(0.0F, 0.0F, 10.0F);
  QVector3D const flank(10.0F, 0.0F, 0.0F);
  QVector3D const rear(0.0F, 0.0F, -10.0F);

  float const front_missile = DefensiveUnitLayoutService::damage_multiplier(
      *roman, {.is_missile = true, .attack_origin = front});
  float const front_melee = DefensiveUnitLayoutService::damage_multiplier(
      *roman, {.is_missile = false, .attack_origin = front});
  float const flank_melee = DefensiveUnitLayoutService::damage_multiplier(
      *roman, {.is_missile = false, .attack_origin = flank});
  float const rear_melee = DefensiveUnitLayoutService::damage_multiplier(
      *roman, {.is_missile = false, .attack_origin = rear});

  EXPECT_LT(front_missile, front_melee);
  EXPECT_LT(front_melee, 1.0F);
  EXPECT_GT(flank_melee, 1.0F);
  EXPECT_GT(rear_melee, flank_melee);
}

TEST_F(DefensiveUnitLayoutTest, CarthaginianWallIsFasterButLessMissileProof) {
  auto* roman =
      spawn(NationID::RomanRepublic, Game::Units::SpawnType::Swordsman, -2.0F);
  auto* carthage = spawn(NationID::Carthage, Game::Units::SpawnType::Swordsman, 2.0F);
  initialize_layouts();
  issue_guard({roman, carthage});
  advance(3.2F);

  QVector3D const roman_front(-2.0F, 0.0F, 10.0F);
  QVector3D const carthage_front(2.0F, 0.0F, 10.0F);
  float const roman_missile = DefensiveUnitLayoutService::damage_multiplier(
      *roman, {.is_missile = true, .attack_origin = roman_front});
  float const carthage_missile = DefensiveUnitLayoutService::damage_multiplier(
      *carthage, {.is_missile = true, .attack_origin = carthage_front});

  EXPECT_LT(roman_missile, carthage_missile);
  EXPECT_GT(DefensiveUnitLayoutService::move_speed_multiplier(*carthage),
            DefensiveUnitLayoutService::move_speed_multiplier(*roman));
}

TEST_F(DefensiveUnitLayoutTest, GuardOffOpensTheSameUnitWithoutMovingIt) {
  auto* roman = spawn(NationID::RomanRepublic, Game::Units::SpawnType::Swordsman, 7.0F);
  initialize_layouts();
  issue_guard({roman});
  advance(3.2F);
  ASSERT_TRUE(DefensiveUnitLayoutService::is_formed(*roman));

  issue_guard({roman}, false);
  advance(0.05F);
  EXPECT_FALSE(DefensiveUnitLayoutService::is_active(*roman));
  EXPECT_EQ(layout(*roman)->phase,
            static_cast<std::uint8_t>(Game::Formation::LayoutPhase::Breaking));

  advance(1.5F);
  EXPECT_TRUE(layout(*roman)->is_formed());
  EXPECT_EQ(layout(*roman)->state,
            static_cast<std::uint8_t>(Game::Formation::UnitLayoutState::Normal));
  EXPECT_FLOAT_EQ(roman->get_component<TransformComponent>()->position.x, 7.0F);
}

TEST_F(DefensiveUnitLayoutTest, RoutingImmediatelyDropsDefensiveBenefits) {
  auto* roman = spawn(NationID::RomanRepublic);
  initialize_layouts();
  issue_guard({roman});
  advance(3.2F);
  ASSERT_TRUE(DefensiveUnitLayoutService::is_formed(*roman));

  auto* morale = roman->add_component<MoraleComponent>();
  morale->routing = true;
  advance(0.05F);

  EXPECT_FALSE(DefensiveUnitLayoutService::is_active(*roman));
  EXPECT_EQ(layout(*roman)->state,
            static_cast<std::uint8_t>(Game::Formation::UnitLayoutState::Routing));
}

TEST_F(DefensiveUnitLayoutTest, AWorkCrewOnlyRingsUpWhileItIsActuallyWorking) {
  auto* worker = spawn(NationID::RomanRepublic, Game::Units::SpawnType::Builder);
  auto* builder = worker->add_component<BuilderProductionComponent>();
  initialize_layouts();

  auto const& library = Game::Formation::UnitLayoutLibrary::instance();
  auto const work_party = library.resolve("rome", "work_party");
  ASSERT_NE(work_party, Game::Formation::k_invalid_layout);

  const auto* state = layout(*worker);
  ASSERT_NE(state, nullptr);
  const auto idle_layout = state->layout_id;
  EXPECT_NE(idle_layout, work_party)
      << "a crew waiting for orders should not already be ringed up";

  builder->in_progress = true;
  builder->at_construction_site = true;
  layouts.update(world.get(), 1.0F / 60.0F);

  EXPECT_EQ(state->requested_layout_id, work_party);
  EXPECT_EQ(state->previous_layout_id, idle_layout);
  EXPECT_LT(Game::Formation::UnitLayoutStateSystem::layout_blend(*worker).blend_ratio,
            1.0F)
      << "the ring should be walked into, not snapped to";

  advance(2.0F);
  EXPECT_EQ(state->layout_id, work_party);
  EXPECT_FLOAT_EQ(
      Game::Formation::UnitLayoutStateSystem::layout_blend(*worker).blend_ratio, 1.0F);

  builder->in_progress = false;
  builder->at_construction_site = false;
  layouts.update(world.get(), 1.0F / 60.0F);

  EXPECT_EQ(state->requested_layout_id, idle_layout);
  EXPECT_EQ(state->previous_layout_id, work_party);
  EXPECT_LT(Game::Formation::UnitLayoutStateSystem::layout_blend(*worker).blend_ratio,
            1.0F);

  advance(2.0F);
  EXPECT_EQ(state->layout_id, idle_layout);
}

TEST_F(DefensiveUnitLayoutTest, UnitLayoutTransitionSurvivesSaveAndLoad) {
  auto* roman = spawn(NationID::RomanRepublic);
  initialize_layouts();
  issue_guard({roman});
  advance(1.0F);
  ASSERT_NE(layout(*roman), nullptr);

  QJsonObject const json = Serialization::serialize_entity(roman);
  EXPECT_FALSE(json.contains("defense_formation"));
  ASSERT_TRUE(json.contains("unit_layout_state"));

  World restored_world;
  auto* restored = restored_world.create_entity();
  Serialization::deserialize_entity(restored, json);
  auto const* restored_layout = layout(*restored);
  ASSERT_NE(restored_layout, nullptr);
  EXPECT_EQ(restored_layout->state, layout(*roman)->state);
  EXPECT_EQ(restored_layout->phase, layout(*roman)->phase);
  EXPECT_EQ(restored_layout->layout_id, layout(*roman)->layout_id);
  EXPECT_FLOAT_EQ(restored_layout->transition_progress,
                  layout(*roman)->transition_progress);
}

} // namespace
