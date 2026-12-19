#include "arena_formation_scenarios.h"

#include <algorithm>
#include <initializer_list>
#include <ranges>
#include <utility>

#include "arena_scenarios.h"
#include "formation_comparisons.h"
#include "game/systems/nation_loader.h"
#include "utils/resource_utils.h"

namespace Arena::Scenarios {
namespace {

using Command = ScenarioCommandKind;
using Expect = ArenaExpectationKind;
using Nation = Game::Systems::NationID;
using Trigger = ScenarioTriggerKind;
using Troop = Game::Units::TroopType;

auto troop_group(QString name,
                 Troop troop,
                 Nation nation,
                 int owner,
                 int count,
                 QVector3D origin,
                 int individuals = 0,
                 QVector3D spacing = {3.0F, 0.0F, 0.0F}) -> ArenaScenarioGroup {
  ArenaScenarioGroup result;
  result.name = std::move(name);
  result.troop_type = troop;
  result.nation_id = nation;
  result.owner_id = owner;
  result.count = count;
  result.individuals_per_unit = individuals;
  result.origin = origin;
  result.spacing = spacing;
  result.facing_degrees = owner == 1 ? 0.0F : 180.0F;
  return result;
}

auto step_at(float time,
             Command command,
             QString source,
             QVector3D destination = {}) -> ArenaScenarioStep {
  ArenaScenarioStep result;
  result.name = QStringLiteral("%1_%2").arg(QString::number(time, 'f', 2), source);
  result.trigger = {Trigger::AtTime, time, {}, {}, 0.0F};
  result.command = command;
  result.group = std::move(source);
  result.destination = destination;
  return result;
}

auto guard_step(float time,
                QString source,
                QString anchor,
                bool enabled = true) -> ArenaScenarioStep {
  ArenaScenarioStep result;
  result.name =
      QStringLiteral("%1_%2_guard").arg(QString::number(time, 'f', 2), source);
  result.trigger = {Trigger::AtTime, time, {}, {}, 0.0F};
  result.command = Command::Guard;
  result.group = std::move(source);
  result.target_group = std::move(anchor);
  result.enabled = enabled;
  return result;
}

auto attack_step(float time, QString source, QString target) -> ArenaScenarioStep {
  ArenaScenarioStep result;
  result.name =
      QStringLiteral("%1_%2_attack").arg(QString::number(time, 'f', 2), source);
  result.trigger = {Trigger::AtTime, time, {}, {}, 0.0F};
  result.command = Command::Attack;
  result.group = std::move(source);
  result.target_group = std::move(target);
  return result;
}

auto expect(Expect kind,
            QString source = {},
            QString target = {},
            float threshold = 0.0F,
            float start = 0.0F) -> ArenaExpectation {
  ArenaExpectation result;
  result.kind = kind;
  result.group = std::move(source);
  result.target_group = std::move(target);
  result.threshold = threshold;
  result.start_seconds = start;
  return result;
}

auto formation_definition(QString id,
                          QString label,
                          QString description,
                          float duration,
                          ArenaCameraView camera) -> ArenaScenarioDefinition {
  ArenaScenarioDefinition result;
  result.id = std::move(id);
  result.label = std::move(label);
  result.description = std::move(description);
  result.duration_seconds = duration;
  result.camera = camera;
  result.camera_focus = QVector3D(0.0F, 0.0F, 0.0F);
  result.suppress_terrain_scatter = true;
  result.suppress_spawn_anchor = true;
  result.suppress_ui_overlays = true;
  result.select_spawned_units = false;
  result.force_full_creature_lod = true;
  return result;
}

void add_layout_expectations(ArenaScenarioDefinition& scenario,
                             std::initializer_list<QString> groups) {
  for (auto const& name : groups) {
    scenario.expectations.push_back(expect(Expect::GroupIsRendered, name));
    scenario.expectations.push_back(expect(Expect::NoPoseOscillation, name));
    scenario.expectations.push_back(expect(Expect::NoRootTeleport, name));
    scenario.expectations.push_back(expect(Expect::NoUnexpectedFallPose, name));
  }
  scenario.expectations.push_back(expect(Expect::FrameBudget, {}, {}, 33.34F, 0.25F));
}

auto overhead_camera(float distance) -> ArenaCameraView {
  return {distance, 68.0F, 0.0F};
}

auto three_quarter_camera(float distance) -> ArenaCameraView {
  return {distance, 48.0F, 24.0F};
}

void add_unit_roster_galleries(std::vector<ArenaScenarioDefinition>& out) {
  const auto directory =
      Utils::Resources::resolve_resource_path(QStringLiteral(":/assets/data/nations"));
  auto nations = Game::Systems::NationLoader::load_from_directory(directory);
  std::ranges::sort(nations, {}, &Game::Systems::Nation::id);
  for (auto const& nation : nations) {
    auto s = formation_definition(
        QStringLiteral("unit_layout_roster_") +
            Game::Systems::nation_id_to_qstring(nation.id),
        QStringLiteral("Unit Layout: %1 Roster")
            .arg(QString::fromStdString(nation.display_name)),
        QStringLiteral("One full-strength unit of every troop type in the nation, "
                       "at the same camera scale and facing as the other rosters."),
        3.0F,
        overhead_camera(76.0F));
    s.arena_floor_half_extent = 38.0F;
    s.suppress_boundary_mountains = true;
    s.suppress_procedural_props = true;
    s.suppress_terrain_features = true;
    s.owner_teams.push_back({.owner_id = 1, .team_id = 1});
    constexpr int k_columns = 5;
    int const count = static_cast<int>(nation.available_troops.size());
    int const rows = (count + k_columns - 1) / k_columns;
    for (int i = 0; i < count; ++i) {
      int const row = i / k_columns;
      int const columns_in_row = std::min(k_columns, count - row * k_columns);
      float const x = 14.0F * (static_cast<float>(i % k_columns) -
                               0.5F * static_cast<float>(columns_in_row - 1));
      float const z =
          11.0F * (0.5F * static_cast<float>(rows - 1) - static_cast<float>(row));
      auto const troop = nation.available_troops[static_cast<std::size_t>(i)].unit_type;
      auto const name = QString::fromStdString(Game::Units::troop_typeToString(troop));
      int owner = 1;
      if (Game::Units::is_commander_troop(troop)) {
        owner = 2 + static_cast<int>(s.owner_teams.size());
        s.owner_teams.push_back({.owner_id = owner, .team_id = 1});
      }
      auto group = troop_group(name, troop, nation.id, owner, 1, {x, 0.0F, z});
      group.facing_degrees = 0.0F;
      s.groups.push_back(std::move(group));
      bool const samples_soldier_pose =
          troop != Troop::Elephant && troop != Troop::Catapult &&
          troop != Troop::Ballista && troop != Troop::Ram && troop != Troop::SiegeTower;
      s.expectations.push_back(expect(
          samples_soldier_pose ? Expect::GroupIsRendered : Expect::GroupExists, name));
    }
    out.push_back(std::move(s));
  }
}

void add_formation_comparisons(std::vector<ArenaScenarioDefinition>& out) {
  using namespace FormationComparisons;
  auto const front = QStringLiteral("front");
  auto const rear = QStringLiteral("rear");
  auto const west = QStringLiteral("west_archers");
  auto const east = QStringLiteral("east_archers");
  auto volley = formation_definition(
      QString::fromLatin1(Volley::k_id),
      QStringLiteral("Facing a volley with a shield wall"),
      QStringLiteral("Two Carthaginian walls take equal Roman volleys. Compare "
                     "health on the wall facing the archers and the one facing away."),
      k_duration_seconds,
      overhead_camera(34.0F));
  volley.owner_teams = {{.owner_id = 1, .team_id = 1}, {.owner_id = 2, .team_id = 2}};
  volley.groups = {
      troop_group(front, Troop::Swordsman, Nation::Carthage, 1, 1, Volley::k_front),
      troop_group(rear, Troop::Swordsman, Nation::Carthage, 1, 1, Volley::k_rear),
      troop_group(
          west, Troop::Archer, Nation::RomanRepublic, 2, 1, Volley::k_west_archers),
      troop_group(
          east, Troop::Archer, Nation::RomanRepublic, 2, 1, Volley::k_east_archers),
  };
  volley.groups[1].facing_degrees = 180.0F;
  volley.steps = {guard_step(0.0F, front, {}),
                  guard_step(0.0F, rear, {}),
                  attack_step(0.0F, west, front),
                  attack_step(0.0F, east, rear)};
  for (const auto& group : {front, rear}) {
    volley.expectations.push_back(expect(Expect::DefensiveUnitLayoutLocked, group));
    volley.expectations.push_back(expect(Expect::GroupHealthReduced, group));
  }

  auto const testudo = QStringLiteral("testudo");
  auto const open = QStringLiteral("open_ranks");
  auto march = formation_definition(
      QString::fromLatin1(March::k_id),
      QStringLiteral("Marching in testudo"),
      QStringLiteral("Two Roman companies set off together after four seconds. "
                     "Compare how far the testudo and open ranks march."),
      k_duration_seconds,
      overhead_camera(34.0F));
  march.groups = {
      troop_group(testudo,
                  Troop::Swordsman,
                  Nation::RomanRepublic,
                  1,
                  1,
                  March::k_guarded_start),
      troop_group(
          open, Troop::Swordsman, Nation::RomanRepublic, 1, 1, March::k_open_start),
  };
  march.steps = {
      guard_step(0.0F, testudo, {}),
      step_at(March::k_start_seconds, Command::Move, testudo, March::k_guarded_goal),
      step_at(March::k_start_seconds, Command::Move, open, March::k_open_goal),
  };
  march.expectations = {expect(Expect::DefensiveUnitLayoutLocked, testudo),
                        expect(Expect::MovementIsContinuous, testudo),
                        expect(Expect::MovementIsContinuous, open)};

  for (auto* scene : {&volley, &march}) {
    scene->suppress_ui_overlays = false;
    scene->force_full_creature_lod = false;
    scene->suppress_procedural_props = true;
    scene->suppress_terrain_features = true;
    for (auto& group : scene->groups) {
      group.keep_troop_speed = true;
    }
    out.push_back(std::move(*scene));
  }
}

void add_unit_layout_scenarios(std::vector<ArenaScenarioDefinition>& out) {
  {
    auto s = formation_definition(
        QStringLiteral("unit_layout_role_lineup"),
        QStringLiteral("Unit Layout: Role Lineup"),
        QStringLiteral("Every troop role at rest, side by side, so role-specific "
                       "silhouettes can be compared in one frame."),
        6.0F,
        overhead_camera(64.0F));
    s.groups = {
        troop_group(QStringLiteral("swords"),
                    Troop::Swordsman,
                    Nation::RomanRepublic,
                    1,
                    1,
                    {-24.0F, 0.0F, 0.0F},
                    16),
        troop_group(QStringLiteral("spears"),
                    Troop::Spearman,
                    Nation::RomanRepublic,
                    1,
                    1,
                    {-14.0F, 0.0F, 0.0F},
                    18),
        troop_group(QStringLiteral("archers"),
                    Troop::Archer,
                    Nation::RomanRepublic,
                    1,
                    1,
                    {-4.0F, 0.0F, 0.0F},
                    16),
        troop_group(QStringLiteral("cavalry"),
                    Troop::MountedSwordsman,
                    Nation::RomanRepublic,
                    1,
                    1,
                    {8.0F, 0.0F, 0.0F},
                    9),
        troop_group(QStringLiteral("siege"),
                    Troop::Catapult,
                    Nation::RomanRepublic,
                    1,
                    1,
                    {20.0F, 0.0F, 0.0F},
                    1),
        troop_group(QStringLiteral("builders"),
                    Troop::Builder,
                    Nation::RomanRepublic,
                    1,
                    1,
                    {28.0F, 0.0F, 0.0F},
                    6),
    };
    add_layout_expectations(s,
                            {QStringLiteral("swords"),
                             QStringLiteral("spears"),
                             QStringLiteral("archers"),
                             QStringLiteral("cavalry"),
                             QStringLiteral("siege"),
                             QStringLiteral("builders")});
    out.push_back(std::move(s));
  }

  {
    auto s = formation_definition(
        QStringLiteral("unit_layout_faction_comparison"),
        QStringLiteral("Unit Layout: Rome vs Carthage vs Sepulcher"),
        QStringLiteral("The same troop role in all three doctrines, rendered "
                       "overhead. Spacing, stagger and rank rhythm must read as "
                       "three different armies without relying on colour."),
        6.0F,
        overhead_camera(52.0F));
    s.groups = {
        troop_group(QStringLiteral("rome"),
                    Troop::Swordsman,
                    Nation::RomanRepublic,
                    1,
                    1,
                    {-18.0F, 0.0F, 0.0F},
                    24),
        troop_group(QStringLiteral("carthage"),
                    Troop::Swordsman,
                    Nation::Carthage,
                    2,
                    1,
                    {0.0F, 0.0F, 0.0F},
                    24),
        troop_group(QStringLiteral("sepulcher"),
                    Troop::SkeletonSwordsman,
                    Nation::IronSepulcher,
                    3,
                    1,
                    {18.0F, 0.0F, 0.0F},
                    24),
    };
    add_layout_expectations(s,
                            {QStringLiteral("rome"),
                             QStringLiteral("carthage"),
                             QStringLiteral("sepulcher")});
    out.push_back(std::move(s));
  }

  {
    auto s = formation_definition(
        QStringLiteral("unit_layout_size_range"),
        QStringLiteral("Unit Layout: Small, Medium and Large Units"),
        QStringLiteral("Three, twelve and forty soldiers in one troop unit. All "
                       "three counts must produce a readable block with no "
                       "overlapping bodies."),
        6.0F,
        overhead_camera(56.0F));
    s.groups = {
        troop_group(QStringLiteral("small"),
                    Troop::Swordsman,
                    Nation::RomanRepublic,
                    1,
                    1,
                    {-20.0F, 0.0F, 0.0F},
                    3),
        troop_group(QStringLiteral("medium"),
                    Troop::Swordsman,
                    Nation::RomanRepublic,
                    1,
                    1,
                    {-2.0F, 0.0F, 0.0F},
                    12),
        troop_group(QStringLiteral("large"),
                    Troop::Swordsman,
                    Nation::RomanRepublic,
                    1,
                    1,
                    {18.0F, 0.0F, 0.0F},
                    40),
    };
    add_layout_expectations(
        s,
        {QStringLiteral("small"), QStringLiteral("medium"), QStringLiteral("large")});
    out.push_back(std::move(s));
  }

  {
    auto s = formation_definition(
        QStringLiteral("unit_layout_move_and_rotate"),
        QStringLiteral("Unit Layout: Movement and Rotation"),
        QStringLiteral("A block marches out and turns ninety degrees. Soldiers "
                       "must not swap slots or cross through each other while "
                       "the unit rotates."),
        10.0F,
        three_quarter_camera(46.0F));
    s.groups = {troop_group(QStringLiteral("block"),
                            Troop::Swordsman,
                            Nation::RomanRepublic,
                            1,
                            1,
                            {0.0F, 0.0F, -14.0F},
                            20)};
    s.steps = {
        step_at(0.5F, Command::Move, QStringLiteral("block"), {0.0F, 0.0F, 6.0F}),
        step_at(5.0F, Command::Move, QStringLiteral("block"), {14.0F, 0.0F, 6.0F}),
    };
    s.expectations = {
        expect(Expect::MovementIsContinuous, QStringLiteral("block")),
        expect(Expect::FormationOrderPreserved, QStringLiteral("block")),
        expect(Expect::GroupReachedDestination, QStringLiteral("block")),
    };
    add_layout_expectations(s, {QStringLiteral("block")});
    out.push_back(std::move(s));
  }

  {
    auto s = formation_definition(
        QStringLiteral("unit_layout_casualty_reflow"),
        QStringLiteral("Unit Layout: Casualty Reflow"),
        QStringLiteral("Sustained losses thin a block out. The survivors must "
                       "close up smoothly instead of snapping to a new grid."),
        12.0F,
        three_quarter_camera(38.0F));
    s.groups = {
        troop_group(QStringLiteral("defenders"),
                    Troop::Swordsman,
                    Nation::RomanRepublic,
                    1,
                    1,
                    {-4.0F, 0.0F, 0.0F},
                    24),
        troop_group(QStringLiteral("attackers"),
                    Troop::Archer,
                    Nation::Carthage,
                    2,
                    2,
                    {12.0F, 0.0F, 0.0F},
                    12),
    };
    s.steps = {step_at(1.0F, Command::Attack, QStringLiteral("attackers"))};
    s.steps.front().target_group = QStringLiteral("defenders");
    s.expectations = {
        expect(Expect::GroupHealthReduced, QStringLiteral("defenders")),
        expect(Expect::FormationOrderPreserved, QStringLiteral("defenders")),
        expect(Expect::NoRootTeleport, QStringLiteral("defenders")),
    };
    add_layout_expectations(s,
                            {QStringLiteral("defenders"), QStringLiteral("attackers")});
    out.push_back(std::move(s));
  }

  {
    auto s = formation_definition(
        QStringLiteral("unit_layout_slope_adaptation"),
        QStringLiteral("Unit Layout: Slopes and Uneven Ground"),
        QStringLiteral("A block stands and then advances across a rise. Soldier "
                       "feet must follow the terrain without the block losing "
                       "its rank structure."),
        10.0F,
        three_quarter_camera(42.0F));
    s.suppress_terrain_scatter = false;
    ArenaScenarioElevationPatch rise;
    rise.center = QVector3D(0.0F, 0.0F, 4.0F);
    rise.radius = 16.0F;
    rise.height = 4.5F;
    s.elevation_patches = {rise};
    s.groups = {troop_group(QStringLiteral("climbers"),
                            Troop::Spearman,
                            Nation::RomanRepublic,
                            1,
                            1,
                            {0.0F, 0.0F, -14.0F},
                            20)};
    s.steps = {
        step_at(1.0F, Command::Move, QStringLiteral("climbers"), {0.0F, 0.0F, 10.0F})};
    s.expectations = {
        expect(Expect::MovementIsContinuous, QStringLiteral("climbers")),
        expect(Expect::ElevationGainObserved, QStringLiteral("climbers")),
        expect(Expect::NoUnexpectedFallPose, QStringLiteral("climbers")),
    };
    add_layout_expectations(s, {QStringLiteral("climbers")});
    out.push_back(std::move(s));
  }

  {
    auto s = formation_definition(
        QStringLiteral("unit_layout_defensive_transition"),
        QStringLiteral("Unit Layout: Entering and Leaving Defensive Layout"),
        QStringLiteral("A shielded block enters its defensive layout, holds, then "
                       "breaks out of it. The forming and breaking phases must "
                       "both be visible and must end in a valid layout."),
        12.0F,
        three_quarter_camera(34.0F));
    s.groups = {
        troop_group(QStringLiteral("shields"),
                    Troop::Swordsman,
                    Nation::RomanRepublic,
                    1,
                    1,
                    {0.0F, 0.0F, 0.0F},
                    20),
        troop_group(QStringLiteral("volley"),
                    Troop::Archer,
                    Nation::Carthage,
                    2,
                    2,
                    {16.0F, 0.0F, 0.0F},
                    12),
    };
    s.steps = {
        step_at(1.0F, Command::Hold, QStringLiteral("shields")),
        step_at(7.0F, Command::Stop, QStringLiteral("shields")),
        step_at(8.0F, Command::Move, QStringLiteral("shields"), {0.0F, 0.0F, 8.0F}),
    };
    s.expectations = {
        expect(Expect::HoldPoseMaintained, QStringLiteral("shields")),
        expect(Expect::MovementIsContinuous, QStringLiteral("shields"), {}, 0.0F, 8.5F),
    };
    add_layout_expectations(s, {QStringLiteral("shields"), QStringLiteral("volley")});
    out.push_back(std::move(s));
  }

  for (auto const nation : {Nation::RomanRepublic, Nation::Carthage}) {
    bool const roman = nation == Nation::RomanRepublic;
    auto s = formation_definition(
        roman ? QStringLiteral("unit_layout_testudo_lock")
              : QStringLiteral("unit_layout_shield_wall_lock"),
        roman ? QStringLiteral("Unit Layout: Roman Testudo Locks and Releases")
              : QStringLiteral(
                    "Unit Layout: Carthaginian Shield Wall Locks and Releases"),
        roman ? QStringLiteral("The cohort closes into a testudo under a Carthaginian "
                               "volley, then opens ranks in place.")
              : QStringLiteral("The Carthaginians close into a shallow wall of round "
                               "shields with an open top under a Roman volley."),
        16.0F,
        three_quarter_camera(30.0F));
    auto const cohort = QStringLiteral("cohort");
    auto const volley = QStringLiteral("volley");
    s.groups = {
        troop_group(cohort, Troop::Swordsman, nation, 1, 1, {}, 25, {}),
        troop_group(volley,
                    Troop::Archer,
                    roman ? Nation::Carthage : Nation::RomanRepublic,
                    2,
                    3,
                    {0.0F, 0.0F, 15.0F},
                    10),
    };
    s.groups.front().health_override = 10000;
    s.groups.front().max_health_override = 10000;
    s.groups.back().attack_range_override = 18.0F;
    s.steps = {
        attack_step(0.5F, volley, cohort),
        guard_step(1.0F, cohort, {}),
        guard_step(11.0F, cohort, {}, false),
    };
    s.expectations = {expect(Expect::DefensiveUnitLayoutLocked, cohort)};
    add_layout_expectations(s, {cohort});
    out.push_back(s);

    s.id = roman ? QStringLiteral("testudo_advance")
                 : QStringLiteral("shield_wall_advance");
    s.label = roman ? QStringLiteral("Testudo under fire")
                    : QStringLiteral("Shield wall under fire");
    s.description = QStringLiteral(
        "Raise shields, advance under arrow fire, hold the new post and open ranks.");
    s.camera = {13.0F, 32.0F, 337.0F};
    s.groups.front().origin.setZ(-3.0F);
    s.groups.back().origin.setZ(21.0F);
    s.groups.back().attack_range_override = 28.0F;
    QVector3D const post(0.0F, 0.0F, 3.0F);
    // The cohort must arrive with the shields still up. A pursuit after
    // opening ranks must never count as a successful guarded march.
    s.expectations.front().position = post;
    s.expectations.front().start_seconds = 9.0F;
    s.steps.insert(s.steps.begin() + 2, step_at(4.5F, Command::Move, cohort, post));
    s.steps.back() = guard_step(13.5F, cohort, {}, false);
    s.expectations.push_back(expect(Expect::MovementIsContinuous, cohort));
    out.push_back(std::move(s));
  }

  {
    auto s = formation_definition(
        QStringLiteral("unit_layout_disruption_recovery"),
        QStringLiteral("Unit Layout: Disruption and Recovery"),
        QStringLiteral("A cavalry charge disrupts an infantry block, which then "
                       "reforms. The interrupted transition must return to a "
                       "valid layout rather than leaving soldiers stranded."),
        14.0F,
        three_quarter_camera(40.0F));
    s.groups = {
        troop_group(QStringLiteral("infantry"),
                    Troop::Swordsman,
                    Nation::RomanRepublic,
                    1,
                    1,
                    {0.0F, 0.0F, 0.0F},
                    24),
        troop_group(QStringLiteral("chargers"),
                    Troop::MountedSwordsman,
                    Nation::Carthage,
                    2,
                    2,
                    {0.0F, 0.0F, 22.0F},
                    6),
    };
    s.steps = {
        step_at(1.0F, Command::Charge, QStringLiteral("chargers")),
        step_at(9.0F, Command::Move, QStringLiteral("infantry"), {-12.0F, 0.0F, 0.0F}),
    };
    s.steps.front().target_group = QStringLiteral("infantry");
    s.expectations = {
        expect(Expect::ChargeImpactPrecedesMeleeLock, QStringLiteral("chargers")),
        expect(
            Expect::MovementIsContinuous, QStringLiteral("infantry"), {}, 0.0F, 9.5F),
    };
    add_layout_expectations(s,
                            {QStringLiteral("infantry"), QStringLiteral("chargers")});
    out.push_back(std::move(s));
  }

  {
    auto s = formation_definition(
        QStringLiteral("unit_layout_large_army_cost"),
        QStringLiteral("Unit Layout: Large Army Performance"),
        QStringLiteral("Sixteen full-strength blocks at full creature detail. "
                       "Confirms the layout pass stays inside the frame budget "
                       "at battle scale."),
        8.0F,
        overhead_camera(78.0F));
    s.graphics_quality = Render::GraphicsQuality::Ultra;
    s.require_rigged_instancing = true;
    s.collect_animation_diagnostics = false;
    s.groups = {
        troop_group(QStringLiteral("rome_line"),
                    Troop::Swordsman,
                    Nation::RomanRepublic,
                    1,
                    8,
                    {-24.0F, 0.0F, -12.0F},
                    20,
                    {6.5F, 0.0F, 0.0F}),
        troop_group(QStringLiteral("carthage_line"),
                    Troop::Swordsman,
                    Nation::Carthage,
                    2,
                    8,
                    {-24.0F, 0.0F, 12.0F},
                    20,
                    {6.5F, 0.0F, 0.0F}),
    };
    s.expectations = {
        expect(Expect::FrameBudget, {}, {}, 10.0F, 0.25F),
        expect(Expect::GroupIsRendered, QStringLiteral("rome_line")),
        expect(Expect::GroupIsRendered, QStringLiteral("carthage_line")),
    };
    out.push_back(std::move(s));
  }
}

void add_army_formation_scenarios(std::vector<ArenaScenarioDefinition>& out) {
  auto mixed_force = [](Nation nation, int owner, float base_z) {
    return std::vector<ArenaScenarioGroup>{
        troop_group(QStringLiteral("swords"),
                    Troop::Swordsman,
                    nation,
                    owner,
                    4,
                    {-12.0F, 0.0F, base_z},
                    16,
                    {5.0F, 0.0F, 0.0F}),
        troop_group(QStringLiteral("spears"),
                    Troop::Spearman,
                    nation,
                    owner,
                    3,
                    {-8.0F, 0.0F, base_z - 6.0F},
                    18,
                    {5.0F, 0.0F, 0.0F}),
        troop_group(QStringLiteral("archers"),
                    Troop::Archer,
                    nation,
                    owner,
                    3,
                    {-8.0F, 0.0F, base_z - 12.0F},
                    14,
                    {5.0F, 0.0F, 0.0F}),
        troop_group(QStringLiteral("cavalry"),
                    Troop::MountedSwordsman,
                    nation,
                    owner,
                    4,
                    {14.0F, 0.0F, base_z - 6.0F},
                    8,
                    {5.0F, 0.0F, 0.0F}),
    };
  };

  auto deployment_scenario = [&](const char* id,
                                 const char* label,
                                 const char* description,
                                 Nation nation,
                                 float camera_distance) {
    auto s = formation_definition(QString::fromLatin1(id),
                                  QString::fromLatin1(label),
                                  QString::fromLatin1(description),
                                  30.0F,
                                  overhead_camera(camera_distance));
    s.groups = mixed_force(nation, 1, -18.0F);
    ArenaScenarioStep deploy;
    deploy.name = QStringLiteral("faction_default");
    deploy.trigger = {Trigger::AtTime, 1.0F, {}, {}, 0.0F};
    deploy.command = Command::FormArmy;
    deploy.group = QStringLiteral("swords");
    deploy.formation.groups = {QStringLiteral("swords"),
                               QStringLiteral("spears"),
                               QStringLiteral("archers"),
                               QStringLiteral("cavalry")};
    deploy.formation.intent = Game::Formation::ArmyFormationIntent::FactionDefault;
    deploy.formation.anchor = {0.0F, 0.0F, 6.0F};
    deploy.formation.facing_degrees = 0.0F;
    s.steps = {deploy};
    s.expectations = {
        expect(Expect::AllGroupsRespondWithin, {}, {}, 2.0F),
        expect(Expect::FormationOrderPreserved, QStringLiteral("swords")),
        expect(Expect::GroupReachedDestination, QStringLiteral("swords")),
        expect(Expect::GroupReachedDestination, QStringLiteral("archers")),
    };
    add_layout_expectations(s,
                            {QStringLiteral("swords"),
                             QStringLiteral("spears"),
                             QStringLiteral("archers"),
                             QStringLiteral("cavalry")});
    return s;
  };

  {
    // One mixed army steps through every named formation, so a capture just
    // before each change shows the shape settled on the ground.
    auto s = formation_definition(
        QStringLiteral("army_formation_shape_gallery"),
        QStringLiteral("Army Formation: Shape Gallery"),
        QStringLiteral("A mixed Roman army re-forms into the faction array, line, "
                       "column, defensive ring, assault wedge and encirclement in "
                       "turn; each shape must read as its name at RTS zoom."),
        92.0F,
        overhead_camera(80.0F));
    // Room for a full line: on the default 36 m floor the planner rightly
    // narrows a 70 m line into two ranks to fit.
    s.arena_floor_half_extent = 60.0F;
    s.groups = mixed_force(Nation::RomanRepublic, 1, -18.0F);
    QStringList const everyone{QStringLiteral("swords"),
                               QStringLiteral("spears"),
                               QStringLiteral("archers"),
                               QStringLiteral("cavalry")};
    std::vector<std::pair<const char*, Game::Formation::ArmyFormationIntent>> const
        shapes{
            {"faction_default", Game::Formation::ArmyFormationIntent::FactionDefault},
            {"line", Game::Formation::ArmyFormationIntent::Line},
            {"column", Game::Formation::ArmyFormationIntent::Column},
            {"defensive", Game::Formation::ArmyFormationIntent::Defensive},
            {"assault", Game::Formation::ArmyFormationIntent::Assault},
            {"encirclement", Game::Formation::ArmyFormationIntent::Encirclement}};
    float time = 1.0F;
    for (auto const& [name, intent] : shapes) {
      ArenaScenarioStep step;
      step.name = QString::fromLatin1(name);
      step.trigger = {Trigger::AtTime, time, {}, {}, 0.0F};
      step.command = Command::FormArmy;
      step.group = QStringLiteral("swords");
      step.formation.groups = everyone;
      step.formation.intent = intent;
      step.formation.anchor = {0.0F, 0.0F, 6.0F};
      step.formation.facing_degrees = 0.0F;
      s.steps.push_back(step);
      // The first deployment marches in from the spawn, so it gets longer.
      time += s.steps.size() == 1U ? 20.0F : 14.0F;
    }
    // No response-time check: a troop already standing in its next slot has
    // nothing to do when the army re-forms.
    s.expectations = {
        expect(Expect::GroupReachedDestination, QStringLiteral("swords")),
        expect(Expect::GroupReachedDestination, QStringLiteral("cavalry")),
    };
    add_layout_expectations(s,
                            {QStringLiteral("swords"),
                             QStringLiteral("spears"),
                             QStringLiteral("archers"),
                             QStringLiteral("cavalry")});
    out.push_back(std::move(s));
  }

  out.push_back(deployment_scenario(
      "army_formation_rome_default",
      "Army Formation: Roman Default Battle Line",
      "The Roman faction-default deployment for a mixed force. Heavy centre, "
      "spears screening, ranged behind, balanced cavalry wings.",
      Nation::RomanRepublic,
      66.0F));

  out.push_back(deployment_scenario(
      "army_formation_carthage_default",
      "Army Formation: Carthaginian Default Deployment",
      "The same mixed force under the Carthaginian doctrine. Wider centre, "
      "echelon, and an asymmetric cavalry weighting.",
      Nation::Carthage,
      66.0F));

  {
    auto s = formation_definition(
        QStringLiteral("army_formation_rome_vs_carthage"),
        QStringLiteral("Army Formation: Rome vs Carthage Comparison"),
        QStringLiteral("Identical force compositions deployed side by side under "
                       "the two doctrines. The two blocks must read as visibly "
                       "different deployments from overhead."),
        10.0F,
        overhead_camera(82.0F));
    s.groups = {
        troop_group(QStringLiteral("rome_swords"),
                    Troop::Swordsman,
                    Nation::RomanRepublic,
                    1,
                    4,
                    {-34.0F, 0.0F, -8.0F},
                    16,
                    {5.0F, 0.0F, 0.0F}),
        troop_group(QStringLiteral("rome_archers"),
                    Troop::Archer,
                    Nation::RomanRepublic,
                    1,
                    2,
                    {-32.0F, 0.0F, -16.0F},
                    14,
                    {5.0F, 0.0F, 0.0F}),
        troop_group(QStringLiteral("rome_cavalry"),
                    Troop::MountedSwordsman,
                    Nation::RomanRepublic,
                    1,
                    2,
                    {-20.0F, 0.0F, -12.0F},
                    8,
                    {5.0F, 0.0F, 0.0F}),
        troop_group(QStringLiteral("carthage_swords"),
                    Troop::Swordsman,
                    Nation::Carthage,
                    2,
                    4,
                    {14.0F, 0.0F, -8.0F},
                    16,
                    {5.0F, 0.0F, 0.0F}),
        troop_group(QStringLiteral("carthage_archers"),
                    Troop::Archer,
                    Nation::Carthage,
                    2,
                    2,
                    {16.0F, 0.0F, -16.0F},
                    14,
                    {5.0F, 0.0F, 0.0F}),
        troop_group(QStringLiteral("carthage_cavalry"),
                    Troop::MountedSwordsman,
                    Nation::Carthage,
                    2,
                    2,
                    {28.0F, 0.0F, -12.0F},
                    8,
                    {5.0F, 0.0F, 0.0F}),
    };
    s.steps = {
        step_at(1.0F,
                Command::FormationMove,
                QStringLiteral("rome_swords"),
                {-20.0F, 0.0F, 8.0F}),
        step_at(1.0F,
                Command::FormationMove,
                QStringLiteral("rome_archers"),
                {-20.0F, 0.0F, 8.0F}),
        step_at(1.0F,
                Command::FormationMove,
                QStringLiteral("rome_cavalry"),
                {-20.0F, 0.0F, 8.0F}),
        step_at(1.0F,
                Command::FormationMove,
                QStringLiteral("carthage_swords"),
                {20.0F, 0.0F, 8.0F}),
        step_at(1.0F,
                Command::FormationMove,
                QStringLiteral("carthage_archers"),
                {20.0F, 0.0F, 8.0F}),
        step_at(1.0F,
                Command::FormationMove,
                QStringLiteral("carthage_cavalry"),
                {20.0F, 0.0F, 8.0F}),
    };
    add_layout_expectations(s,
                            {QStringLiteral("rome_swords"),
                             QStringLiteral("rome_archers"),
                             QStringLiteral("rome_cavalry"),
                             QStringLiteral("carthage_swords"),
                             QStringLiteral("carthage_archers"),
                             QStringLiteral("carthage_cavalry")});
    out.push_back(std::move(s));
  }

  {
    auto s = formation_definition(
        QStringLiteral("army_formation_sepulcher_shrine_defence"),
        QStringLiteral("Army Formation: Iron Sepulcher Shrine Defence"),
        QStringLiteral("Awakened troops close around a shrine position. Expendable "
                       "ranks hold the front while the grave priests stay behind "
                       "the mass."),
        10.0F,
        overhead_camera(58.0F));
    s.groups = {
        troop_group(QStringLiteral("guard"),
                    Troop::SkeletonSwordsman,
                    Nation::IronSepulcher,
                    3,
                    5,
                    {-10.0F, 0.0F, -14.0F},
                    18,
                    {5.0F, 0.0F, 0.0F}),
        troop_group(QStringLiteral("bows"),
                    Troop::SkeletonArcher,
                    Nation::IronSepulcher,
                    3,
                    3,
                    {-6.0F, 0.0F, -20.0F},
                    14,
                    {5.0F, 0.0F, 0.0F}),
        troop_group(QStringLiteral("priests"),
                    Troop::GravePriest,
                    Nation::IronSepulcher,
                    3,
                    2,
                    {0.0F, 0.0F, -26.0F},
                    1,
                    {5.0F, 0.0F, 0.0F}),
    };
    s.steps = {
        step_at(
            1.0F, Command::FormationMove, QStringLiteral("guard"), {0.0F, 0.0F, 0.0F}),
        step_at(
            1.0F, Command::FormationMove, QStringLiteral("bows"), {0.0F, 0.0F, 0.0F}),
        step_at(1.0F,
                Command::FormationMove,
                QStringLiteral("priests"),
                {0.0F, 0.0F, 0.0F}),
    };
    add_layout_expectations(
        s,
        {QStringLiteral("guard"), QStringLiteral("bows"), QStringLiteral("priests")});
    out.push_back(std::move(s));
  }

  {
    auto s = formation_definition(
        QStringLiteral("army_formation_mixed_contingents"),
        QStringLiteral("Army Formation: Mixed-Faction Doctrine Policy"),
        QStringLiteral("A force with both Roman and Carthaginian contingents "
                       "deploys under one anchor. The doctrine policy, not the "
                       "units' current positions, must decide the ordering."),
        10.0F,
        overhead_camera(64.0F));
    s.groups = {
        troop_group(QStringLiteral("roman_line"),
                    Troop::Swordsman,
                    Nation::RomanRepublic,
                    1,
                    3,
                    {-16.0F, 0.0F, -16.0F},
                    16,
                    {5.0F, 0.0F, 0.0F}),
        troop_group(QStringLiteral("punic_line"),
                    Troop::Spearman,
                    Nation::Carthage,
                    1,
                    3,
                    {4.0F, 0.0F, -16.0F},
                    18,
                    {5.0F, 0.0F, 0.0F}),
        troop_group(QStringLiteral("shared_bows"),
                    Troop::Archer,
                    Nation::RomanRepublic,
                    1,
                    2,
                    {-6.0F, 0.0F, -24.0F},
                    14,
                    {5.0F, 0.0F, 0.0F}),
    };
    s.steps = {
        step_at(1.0F,
                Command::FormationMove,
                QStringLiteral("roman_line"),
                {0.0F, 0.0F, 4.0F}),
        step_at(1.0F,
                Command::FormationMove,
                QStringLiteral("punic_line"),
                {0.0F, 0.0F, 4.0F}),
        step_at(1.0F,
                Command::FormationMove,
                QStringLiteral("shared_bows"),
                {0.0F, 0.0F, 4.0F}),
    };
    add_layout_expectations(s,
                            {QStringLiteral("roman_line"),
                             QStringLiteral("punic_line"),
                             QStringLiteral("shared_bows")});
    out.push_back(std::move(s));
  }

  {
    auto s = formation_definition(
        QStringLiteral("army_formation_narrow_gate"),
        QStringLiteral("Army Formation: Narrow Gate Passage"),
        QStringLiteral("A wide deployment is ordered through a walled gate. The "
                       "formation must convert to a column, pass, and reform "
                       "without units stacking on a single fallback point."),
        40.0F,
        three_quarter_camera(58.0F));
    s.suppress_terrain_scatter = false;
    s.groups = {
        troop_group(QStringLiteral("column"),
                    Troop::Swordsman,
                    Nation::RomanRepublic,
                    1,
                    6,
                    {-6.0F, 0.0F, -22.0F},
                    14,
                    {4.0F, 0.0F, 0.0F}),
    };
    s.groups.push_back([] {
      ArenaScenarioGroup wall;
      wall.name = QStringLiteral("west_wall");
      wall.spawn_type = Game::Units::SpawnType::WallSegment;
      wall.nation_id = Nation::RomanRepublic;
      wall.owner_id = 1;
      wall.count = 5;
      wall.origin = QVector3D(-8.0F, 0.0F, -4.0F);
      wall.spacing = QVector3D(2.0F, 0.0F, 0.0F);
      return wall;
    }());
    s.groups.push_back([] {
      ArenaScenarioGroup wall;
      wall.name = QStringLiteral("east_wall");
      wall.spawn_type = Game::Units::SpawnType::WallSegment;
      wall.nation_id = Nation::RomanRepublic;
      wall.owner_id = 1;
      wall.count = 5;
      wall.origin = QVector3D(8.0F, 0.0F, -4.0F);
      wall.spacing = QVector3D(2.0F, 0.0F, 0.0F);
      return wall;
    }());
    s.steps = {step_at(
        1.0F, Command::FormationMove, QStringLiteral("column"), {0.0F, 0.0F, 16.0F})};
    s.expectations = {
        expect(Expect::GroupReachedDestination, QStringLiteral("column")),
        expect(Expect::MovementIsContinuous, QStringLiteral("column")),
        expect(Expect::NoRootTeleport, QStringLiteral("column")),
    };
    add_layout_expectations(s, {QStringLiteral("column")});
    out.push_back(std::move(s));
  }

  {
    auto s = formation_definition(
        QStringLiteral("army_formation_around_buildings"),
        QStringLiteral("Army Formation: Placement Around Buildings"),
        QStringLiteral("A deployment anchor lands on occupied ground. Slots must "
                       "be nudged around the obstruction independently, never "
                       "collapsed onto one shared fallback."),
        12.0F,
        overhead_camera(52.0F));
    s.suppress_terrain_scatter = false;
    s.groups = {
        troop_group(QStringLiteral("deployers"),
                    Troop::Swordsman,
                    Nation::RomanRepublic,
                    1,
                    6,
                    {-4.0F, 0.0F, -22.0F},
                    12,
                    {4.5F, 0.0F, 0.0F}),
    };
    s.groups.push_back([] {
      ArenaScenarioGroup barracks;
      barracks.name = QStringLiteral("obstruction");
      barracks.spawn_type = Game::Units::SpawnType::Barracks;
      barracks.nation_id = Nation::RomanRepublic;
      barracks.owner_id = 1;
      barracks.count = 2;
      barracks.origin = QVector3D(-4.0F, 0.0F, 4.0F);
      barracks.spacing = QVector3D(10.0F, 0.0F, 0.0F);
      return barracks;
    }());
    s.steps = {step_at(
        1.0F, Command::FormationMove, QStringLiteral("deployers"), {0.0F, 0.0F, 4.0F})};
    s.expectations = {
        expect(Expect::MovementIsContinuous, QStringLiteral("deployers")),
        expect(Expect::NoRootTeleport, QStringLiteral("deployers")),
    };
    add_layout_expectations(s, {QStringLiteral("deployers")});
    out.push_back(std::move(s));
  }

  {
    auto s = formation_definition(
        QStringLiteral("army_formation_member_losses"),
        QStringLiteral("Army Formation: Member Death and Reform"),
        QStringLiteral("A formed group loses members mid-deployment. The group "
                       "record must drop them and replan rather than leaving "
                       "holes in the line."),
        14.0F,
        three_quarter_camera(46.0F));
    s.groups = {
        troop_group(QStringLiteral("line"),
                    Troop::Swordsman,
                    Nation::RomanRepublic,
                    1,
                    5,
                    {-10.0F, 0.0F, -6.0F},
                    12,
                    {5.0F, 0.0F, 0.0F}),
        troop_group(QStringLiteral("bombard"),
                    Troop::Catapult,
                    Nation::Carthage,
                    2,
                    2,
                    {0.0F, 0.0F, 26.0F},
                    1,
                    {6.0F, 0.0F, 0.0F}),
    };
    s.steps = {
        step_at(
            1.0F, Command::FormationMove, QStringLiteral("line"), {0.0F, 0.0F, 2.0F}),
        step_at(2.0F, Command::Attack, QStringLiteral("bombard")),
        step_at(
            10.0F, Command::FormationMove, QStringLiteral("line"), {0.0F, 0.0F, -8.0F}),
    };
    s.steps[1].target_group = QStringLiteral("line");
    s.expectations = {
        expect(Expect::GroupHealthReduced, QStringLiteral("line")),
        expect(Expect::MovementIsContinuous, QStringLiteral("line"), {}, 0.0F, 10.5F),
    };
    add_layout_expectations(s, {QStringLiteral("line")});
    out.push_back(std::move(s));
  }

  {
    auto s = formation_definition(
        QStringLiteral("army_formation_maintain_advance"),
        QStringLiteral("Army Formation: Maintain Formation Advance"),
        QStringLiteral("A short battlefield advance under the maintain-formation "
                       "policy. The deployment must keep its shape while it "
                       "moves, at a visibly reduced speed."),
        14.0F,
        three_quarter_camera(52.0F));
    s.groups = {
        troop_group(QStringLiteral("advance_line"),
                    Troop::Swordsman,
                    Nation::RomanRepublic,
                    1,
                    5,
                    {-10.0F, 0.0F, -18.0F},
                    14,
                    {5.0F, 0.0F, 0.0F}),
        troop_group(QStringLiteral("advance_bows"),
                    Troop::Archer,
                    Nation::RomanRepublic,
                    1,
                    2,
                    {-4.0F, 0.0F, -24.0F},
                    12,
                    {5.0F, 0.0F, 0.0F}),
    };
    s.steps = {
        step_at(1.0F,
                Command::FormationMove,
                QStringLiteral("advance_line"),
                {0.0F, 0.0F, 8.0F}),
        step_at(1.0F,
                Command::FormationMove,
                QStringLiteral("advance_bows"),
                {0.0F, 0.0F, 8.0F}),
    };
    s.expectations = {
        expect(Expect::MovementIsContinuous, QStringLiteral("advance_line")),
        expect(Expect::FormationOrderPreserved, QStringLiteral("advance_line")),
        expect(Expect::GroupReachedDestination, QStringLiteral("advance_line")),
    };
    add_layout_expectations(
        s, {QStringLiteral("advance_line"), QStringLiteral("advance_bows")});
    out.push_back(std::move(s));
  }

  {
    auto s = formation_definition(
        QStringLiteral("army_formation_siege_escort"),
        QStringLiteral("Army Formation: Siege Escort"),
        QStringLiteral("Engines advance behind their escort. Siege units must "
                       "never end up in the front rank of the deployment."),
        12.0F,
        overhead_camera(60.0F));
    s.groups = {
        troop_group(QStringLiteral("escort"),
                    Troop::Swordsman,
                    Nation::RomanRepublic,
                    1,
                    4,
                    {-10.0F, 0.0F, -20.0F},
                    14,
                    {5.0F, 0.0F, 0.0F}),
        troop_group(QStringLiteral("engines"),
                    Troop::Catapult,
                    Nation::RomanRepublic,
                    1,
                    2,
                    {0.0F, 0.0F, -28.0F},
                    1,
                    {7.0F, 0.0F, 0.0F}),
        troop_group(QStringLiteral("screen"),
                    Troop::Spearman,
                    Nation::RomanRepublic,
                    1,
                    2,
                    {-4.0F, 0.0F, -14.0F},
                    16,
                    {5.0F, 0.0F, 0.0F}),
    };
    s.steps = {
        step_at(
            1.0F, Command::FormationMove, QStringLiteral("escort"), {0.0F, 0.0F, 2.0F}),
        step_at(1.0F,
                Command::FormationMove,
                QStringLiteral("engines"),
                {0.0F, 0.0F, 2.0F}),
        step_at(
            1.0F, Command::FormationMove, QStringLiteral("screen"), {0.0F, 0.0F, 2.0F}),
    };
    add_layout_expectations(s,
                            {QStringLiteral("escort"),
                             QStringLiteral("engines"),
                             QStringLiteral("screen")});
    out.push_back(std::move(s));
  }
}

void add_terrain_formation_scenarios(std::vector<ArenaScenarioDefinition>& out) {
  {
    auto s = formation_definition(
        QStringLiteral("army_formation_bridge_crossing"),
        QStringLiteral("Army Formation: Bridge Crossing"),
        QStringLiteral("A deployed line is ordered across a river with a single "
                       "bridge. It must funnel onto the deck, cross without a "
                       "slot landing in the water, and reform on the far bank."),
        18.0F,
        three_quarter_camera(56.0F));
    s.suppress_terrain_scatter = true;
    s.rivers.push_back(
        Game::Map::RiverSegment{{-30.0F, 0.0F, 0.0F}, {30.0F, 0.0F, 0.0F}, 6.0F});
    s.bridges.push_back(
        Game::Map::Bridge{{0.0F, 0.0F, -6.0F}, {0.0F, 0.0F, 6.0F}, 8.0F, 0.5F});
    s.groups = {
        troop_group(QStringLiteral("vanguard"),
                    Troop::Swordsman,
                    Nation::RomanRepublic,
                    1,
                    4,
                    {-6.0F, 0.0F, -18.0F},
                    12,
                    {4.5F, 0.0F, 0.0F}),
        troop_group(QStringLiteral("support"),
                    Troop::Archer,
                    Nation::RomanRepublic,
                    1,
                    2,
                    {-2.0F, 0.0F, -24.0F},
                    10,
                    {4.5F, 0.0F, 0.0F}),
    };
    s.steps = {
        step_at(1.0F,
                Command::FormationMove,
                QStringLiteral("vanguard"),
                {0.0F, 0.0F, 16.0F}),
        step_at(2.0F,
                Command::FormationMove,
                QStringLiteral("support"),
                {0.0F, 0.0F, 14.0F}),
    };
    s.expectations = {
        expect(Expect::BridgeTraversalObserved, QStringLiteral("vanguard")),
        expect(Expect::BridgeCenterlineAligned, QStringLiteral("vanguard")),
        expect(Expect::GroupReachedDestination, QStringLiteral("vanguard")),
        expect(Expect::MovementIsContinuous, QStringLiteral("vanguard")),
    };
    add_layout_expectations(s, {QStringLiteral("vanguard"), QStringLiteral("support")});
    out.push_back(std::move(s));
  }

  {
    auto s = formation_definition(
        QStringLiteral("army_formation_hill_deployment"),
        QStringLiteral("Army Formation: Deploying Onto A Hill"),
        QStringLiteral("A line deploys onto rising ground. Slots must follow the "
                       "slope and reach the crown through the entrance rather "
                       "than piling against an impassable flank."),
        16.0F,
        three_quarter_camera(50.0F));
    s.suppress_terrain_scatter = true;
    ArenaScenarioElevationPatch crown;
    crown.center = QVector3D(0.0F, 0.0F, 6.0F);
    crown.radius = 14.0F;
    crown.height = 6.0F;
    s.elevation_patches = {crown};
    s.groups = {
        troop_group(QStringLiteral("climbers"),
                    Troop::Spearman,
                    Nation::RomanRepublic,
                    1,
                    4,
                    {-6.0F, 0.0F, -18.0F},
                    14,
                    {5.0F, 0.0F, 0.0F}),
    };
    s.steps = {step_at(
        1.0F, Command::FormationMove, QStringLiteral("climbers"), {0.0F, 0.0F, 6.0F})};
    s.expectations = {
        expect(Expect::ElevationGainObserved, QStringLiteral("climbers")),
        expect(Expect::MovementIsContinuous, QStringLiteral("climbers")),
        expect(Expect::GroupReachedDestination, QStringLiteral("climbers")),
        expect(Expect::NoUnexpectedFallPose, QStringLiteral("climbers")),
    };
    add_layout_expectations(s, {QStringLiteral("climbers")});
    out.push_back(std::move(s));
  }

  {
    auto s = formation_definition(
        QStringLiteral("army_formation_obstacle_course"),
        QStringLiteral("Army Formation: Mixed Obstacle Course"),
        QStringLiteral("River, bridge, walls, buildings and rising ground in one "
                       "fixture. Every slot must end on walkable ground with no "
                       "two units sharing a tile."),
        20.0F,
        three_quarter_camera(70.0F));
    s.suppress_terrain_scatter = true;
    s.rivers.push_back(
        Game::Map::RiverSegment{{-34.0F, 0.0F, 4.0F}, {34.0F, 0.0F, 4.0F}, 5.0F});
    s.bridges.push_back(
        Game::Map::Bridge{{-6.0F, 0.0F, -2.0F}, {-6.0F, 0.0F, 10.0F}, 8.0F, 0.5F});
    ArenaScenarioElevationPatch rise;
    rise.center = QVector3D(16.0F, 0.0F, 16.0F);
    rise.radius = 10.0F;
    rise.height = 4.0F;
    s.elevation_patches = {rise};

    s.groups = {
        troop_group(QStringLiteral("column"),
                    Troop::Swordsman,
                    Nation::RomanRepublic,
                    1,
                    5,
                    {-8.0F, 0.0F, -20.0F},
                    12,
                    {4.5F, 0.0F, 0.0F}),
        troop_group(QStringLiteral("bows"),
                    Troop::Archer,
                    Nation::RomanRepublic,
                    1,
                    2,
                    {-2.0F, 0.0F, -26.0F},
                    10,
                    {4.5F, 0.0F, 0.0F}),
    };
    s.groups.push_back([] {
      ArenaScenarioGroup wall;
      wall.name = QStringLiteral("wall_line");
      wall.spawn_type = Game::Units::SpawnType::WallSegment;
      wall.nation_id = Nation::RomanRepublic;
      wall.owner_id = 1;
      wall.count = 5;
      wall.origin = QVector3D(4.0F, 0.0F, 12.0F);
      wall.spacing = QVector3D(2.0F, 0.0F, 0.0F);
      return wall;
    }());
    s.groups.push_back([] {
      ArenaScenarioGroup barracks;
      barracks.name = QStringLiteral("depot");
      barracks.spawn_type = Game::Units::SpawnType::Barracks;
      barracks.nation_id = Nation::RomanRepublic;
      barracks.owner_id = 1;
      barracks.count = 1;
      barracks.origin = QVector3D(-16.0F, 0.0F, 14.0F);
      return barracks;
    }());

    s.steps = {
        step_at(1.0F,
                Command::FormationMove,
                QStringLiteral("column"),
                {-6.0F, 0.0F, 16.0F}),
        step_at(
            2.0F, Command::FormationMove, QStringLiteral("bows"), {-6.0F, 0.0F, 12.0F}),
    };
    s.expectations = {
        expect(Expect::BridgeTraversalObserved, QStringLiteral("column")),
        expect(Expect::MovementIsContinuous, QStringLiteral("column")),
        expect(Expect::GroupReachedDestination, QStringLiteral("column")),
        expect(Expect::NoRootTeleport, QStringLiteral("column")),
    };
    add_layout_expectations(s, {QStringLiteral("column"), QStringLiteral("bows")});
    out.push_back(std::move(s));
  }
}

using Intent = Game::Formation::ArmyFormationIntent;

auto form_step(float time,
               QStringList groups,
               Intent intent,
               QVector3D anchor,
               float facing_degrees,
               float frontage = 0.0F) -> ArenaScenarioStep {
  ArenaScenarioStep result;
  result.name =
      QStringLiteral("%1_%2").arg(QString::number(time, 'f', 2), groups.value(0));
  result.trigger = {Trigger::AtTime, time, {}, {}, 0.0F};
  result.command = Command::FormArmy;
  result.group = groups.value(0);
  result.formation.groups = std::move(groups);
  result.formation.intent = intent;
  result.formation.anchor = anchor;
  result.formation.facing_degrees = facing_degrees;
  result.formation.frontage = frontage;
  return result;
}

void dress_for_capture(ArenaScenarioDefinition& scenario, float hour) {
  scenario.suppress_terrain_scatter = false;
  scenario.select_spawned_units = false;
  scenario.suppress_spawn_anchor = true;
  scenario.suppress_ui_overlays = true;
  scenario.force_full_creature_lod = true;
  scenario.collect_animation_diagnostics = false;
  scenario.graphics_quality = Render::GraphicsQuality::Ultra;
  scenario.arena_floor_half_extent = 40.0F;
  scenario.environment.start_time = hour;

  scenario.environment.time_mode = Game::Map::TimeMode::Locked;
}

void add_formation_promo_scenarios(std::vector<ArenaScenarioDefinition>& out) {
  {
    auto s = formation_definition(
        QStringLiteral("promo_rome_iron_line"),
        QStringLiteral("Promo: Rome, The Iron Line"),
        QStringLiteral("A full Roman army marches up in column, deploys into the "
                       "doctrine battle line, closes into a shield wall, and then "
                       "advances holding the shape."),
        46.0F,
        three_quarter_camera(72.0F));
    dress_for_capture(s, 10.5F);
    s.groups = {
        troop_group(QStringLiteral("first_line"),
                    Troop::Swordsman,
                    Nation::RomanRepublic,
                    1,
                    9,
                    {-24.0F, 0.0F, -26.0F},
                    18,
                    {6.0F, 0.0F, 0.0F}),
        troop_group(QStringLiteral("second_line"),
                    Troop::Swordsman,
                    Nation::RomanRepublic,
                    1,
                    9,
                    {-24.0F, 0.0F, -31.0F},
                    18,
                    {6.0F, 0.0F, 0.0F}),
        troop_group(QStringLiteral("spear_screen"),
                    Troop::Spearman,
                    Nation::RomanRepublic,
                    1,
                    7,
                    {-18.0F, 0.0F, -36.0F},
                    18,
                    {6.0F, 0.0F, 0.0F}),
        troop_group(QStringLiteral("velites"),
                    Troop::Archer,
                    Nation::RomanRepublic,
                    1,
                    5,
                    {-12.0F, 0.0F, -30.0F},
                    12,
                    {6.0F, 0.0F, 0.0F}),
        troop_group(QStringLiteral("equites"),
                    Troop::MountedSwordsman,
                    Nation::RomanRepublic,
                    1,
                    5,
                    {12.0F, 0.0F, -30.0F},
                    8,
                    {6.0F, 0.0F, 0.0F}),
        troop_group(QStringLiteral("consul"),
                    Troop::RomanVeteranConsul,
                    Nation::RomanRepublic,
                    1,
                    1,
                    {0.0F, 0.0F, -36.0F},
                    1),
    };
    const QStringList legion{QStringLiteral("first_line"),
                             QStringLiteral("second_line"),
                             QStringLiteral("spear_screen"),
                             QStringLiteral("velites"),
                             QStringLiteral("equites"),
                             QStringLiteral("consul")};
    s.steps = {
        form_step(1.0F, legion, Intent::Column, {0.0F, 0.0F, -24.0F}, 0.0F, 22.0F),
        form_step(14.0F, legion, Intent::Line, {0.0F, 0.0F, -6.0F}, 0.0F, 58.0F),
        form_step(27.0F, legion, Intent::Defensive, {0.0F, 0.0F, -4.0F}, 0.0F, 48.0F),
    };
    auto advance =
        form_step(36.0F, legion, Intent::Assault, {0.0F, 0.0F, 18.0F}, 0.0F, 54.0F);
    s.steps.push_back(std::move(advance));
    s.expectations = {
        expect(Expect::GroupIsRendered, QStringLiteral("first_line")),
        expect(Expect::GroupIsRendered, QStringLiteral("equites")),
        expect(Expect::MovementIsContinuous, QStringLiteral("second_line")),
        expect(Expect::NoRootTeleport, QStringLiteral("spear_screen")),
        expect(Expect::NoUnexpectedFallPose, QStringLiteral("first_line")),
    };
    out.push_back(std::move(s));
  }

  {
    auto s = formation_definition(
        QStringLiteral("promo_carthage_crescent"),
        QStringLiteral("Promo: Carthage, The Crescent"),
        QStringLiteral("A Carthaginian host forms its wide bow, throws the "
                       "Numidian wings out to either flank, and then closes the "
                       "horns into an encirclement."),
        56.0F,
        three_quarter_camera(78.0F));
    dress_for_capture(s, 10.2F);
    s.groups = {
        troop_group(QStringLiteral("libyan_spears"),
                    Troop::Spearman,
                    Nation::Carthage,
                    1,
                    9,
                    {-24.0F, 0.0F, -24.0F},
                    18,
                    {6.0F, 0.0F, 0.0F}),
        troop_group(QStringLiteral("iberian_swords"),
                    Troop::Swordsman,
                    Nation::Carthage,
                    1,
                    7,
                    {-18.0F, 0.0F, -30.0F},
                    16,
                    {6.0F, 0.0F, 0.0F}),
        troop_group(QStringLiteral("balearic_slingers"),
                    Troop::Archer,
                    Nation::Carthage,
                    1,
                    6,
                    {-15.0F, 0.0F, -36.0F},
                    12,
                    {6.0F, 0.0F, 0.0F}),
        troop_group(QStringLiteral("numidian_left"),
                    Troop::HorseArcher,
                    Nation::Carthage,
                    1,
                    8,
                    {-32.0F, 0.0F, -30.0F},
                    8,
                    {6.0F, 0.0F, 0.0F}),
        troop_group(QStringLiteral("numidian_right"),
                    Troop::HorseSpearman,
                    Nation::Carthage,
                    1,
                    8,
                    {16.0F, 0.0F, -30.0F},
                    8,
                    {6.0F, 0.0F, 0.0F}),
        troop_group(QStringLiteral("war_elephants"),
                    Troop::Elephant,
                    Nation::Carthage,
                    1,
                    6,
                    {-15.0F, 0.0F, -18.0F},
                    1,
                    {6.0F, 0.0F, 0.0F}),
        troop_group(QStringLiteral("elephant_master"),
                    Troop::CarthageSwordCommander,
                    Nation::Carthage,
                    1,
                    1,
                    {0.0F, 0.0F, -38.0F},
                    1),
    };
    const QStringList host{QStringLiteral("libyan_spears"),
                           QStringLiteral("iberian_swords"),
                           QStringLiteral("balearic_slingers"),
                           QStringLiteral("war_elephants"),
                           QStringLiteral("elephant_master")};
    const QStringList wings{QStringLiteral("numidian_left"),
                            QStringLiteral("numidian_right")};

    auto bow = form_step(1.0F, host, Intent::Line, {0.0F, 0.0F, -12.0F}, 0.0F, 62.0F);
    bow.formation.options.ranged_placement = Game::Formation::RangedPlacement::Skirmish;
    s.steps.push_back(std::move(bow));

    auto left_wing = form_step(4.0F,
                               {QStringLiteral("numidian_left")},
                               Intent::Assault,
                               {-33.0F, 0.0F, -2.0F},
                               35.0F,
                               18.0F);
    left_wing.formation.options.flank_preference =
        Game::Formation::FlankPreference::StrongLeft;
    s.steps.push_back(std::move(left_wing));

    auto right_wing = form_step(4.0F,
                                {QStringLiteral("numidian_right")},
                                Intent::Assault,
                                {33.0F, 0.0F, -2.0F},
                                -35.0F,
                                18.0F);
    right_wing.formation.options.flank_preference =
        Game::Formation::FlankPreference::StrongRight;
    s.steps.push_back(std::move(right_wing));

    auto centre_holds =
        form_step(18.0F, host, Intent::Line, {0.0F, 0.0F, 2.0F}, 0.0F, 66.0F);
    centre_holds.formation.options.frontage_scale = 1.2F;
    s.steps.push_back(std::move(centre_holds));

    s.steps.push_back(form_step(
        26.0F, host + wings, Intent::Encirclement, {0.0F, 0.0F, 11.0F}, 0.0F, 58.0F));

    s.expectations = {
        expect(Expect::GroupIsRendered, QStringLiteral("libyan_spears")),
        expect(Expect::GroupIsRendered, QStringLiteral("war_elephants")),
        expect(Expect::GroupIsRendered, QStringLiteral("numidian_left")),
        expect(Expect::MovementIsContinuous, QStringLiteral("iberian_swords")),
        expect(Expect::NoRootTeleport, QStringLiteral("libyan_spears")),
    };
    out.push_back(std::move(s));
  }

  {
    auto s = formation_definition(
        QStringLiteral("promo_rome_hill_drill"),
        QStringLiteral("Promo: Rome, Drill On The Ridge"),
        QStringLiteral("The same legion cycles column, line, defensive and "
                       "assault across a ridge, so the doctrine shapes and the "
                       "terrain fitting read from overhead."),
        52.0F,
        overhead_camera(92.0F));
    dress_for_capture(s, 13.0F);
    ArenaScenarioElevationPatch ridge;
    ridge.center = QVector3D(0.0F, 0.0F, 4.0F);
    ridge.radius = 30.0F;
    ridge.height = 6.0F;
    s.elevation_patches = {ridge};
    s.groups = {
        troop_group(QStringLiteral("cohorts"),
                    Troop::Swordsman,
                    Nation::RomanRepublic,
                    1,
                    10,
                    {-27.0F, 0.0F, -26.0F},
                    18,
                    {6.0F, 0.0F, 0.0F}),
        troop_group(QStringLiteral("pikes"),
                    Troop::Spearman,
                    Nation::RomanRepublic,
                    1,
                    7,
                    {-18.0F, 0.0F, -32.0F},
                    18,
                    {6.0F, 0.0F, 0.0F}),
        troop_group(QStringLiteral("bows"),
                    Troop::Archer,
                    Nation::RomanRepublic,
                    1,
                    6,
                    {-15.0F, 0.0F, -38.0F},
                    12,
                    {6.0F, 0.0F, 0.0F}),
        troop_group(QStringLiteral("wings"),
                    Troop::MountedSwordsman,
                    Nation::RomanRepublic,
                    1,
                    6,
                    {12.0F, 0.0F, -34.0F},
                    8,
                    {6.0F, 0.0F, 0.0F}),
    };
    const QStringList legion{QStringLiteral("cohorts"),
                             QStringLiteral("pikes"),
                             QStringLiteral("bows"),
                             QStringLiteral("wings")};
    s.steps = {
        form_step(1.0F, legion, Intent::Column, {0.0F, 0.0F, -26.0F}, 0.0F, 16.0F),
        form_step(13.0F, legion, Intent::Line, {0.0F, 0.0F, 2.0F}, 0.0F, 44.0F),
        form_step(25.0F, legion, Intent::Defensive, {0.0F, 0.0F, 4.0F}, 0.0F, 32.0F),
        form_step(35.0F, legion, Intent::Assault, {0.0F, 0.0F, 6.0F}, 0.0F, 40.0F),
        form_step(45.0F, legion, Intent::Column, {0.0F, 0.0F, 26.0F}, 0.0F, 16.0F),
    };
    s.expectations = {
        expect(Expect::GroupIsRendered, QStringLiteral("cohorts")),
        expect(Expect::MovementIsContinuous, QStringLiteral("cohorts")),
        expect(Expect::NoUnexpectedFallPose, QStringLiteral("pikes")),
        expect(Expect::NoRootTeleport, QStringLiteral("bows")),
    };
    out.push_back(std::move(s));
  }
}

void dress_spotlight_field(ArenaScenarioDefinition& scenario) {
  dress_for_capture(scenario, 16.2F);
  scenario.ground_type = QStringLiteral("grass_dry");
  scenario.suppress_boundary_mountains = true;
  scenario.terrain_grid_extent = 321;
  scenario.arena_floor_half_extent = 70.0F;
  scenario.terrain_height_scale_override = 9.0F;
  scenario.environment.exposure_override = 1.18F;
  scenario.environment.fog_density_override = 0.0015F;
}

auto carthaginian_host(float z) -> std::vector<ArenaScenarioGroup> {
  return {
      troop_group(QStringLiteral("libyan_spears"),
                  Troop::Spearman,
                  Nation::Carthage,
                  1,
                  8,
                  {-24.0F, 0.0F, z},
                  18,
                  {6.5F, 0.0F, 0.0F}),
      troop_group(QStringLiteral("iberian_swords"),
                  Troop::Swordsman,
                  Nation::Carthage,
                  1,
                  8,
                  {-24.0F, 0.0F, z - 6.0F},
                  16,
                  {6.5F, 0.0F, 0.0F}),
      troop_group(QStringLiteral("balearic_slingers"),
                  Troop::Archer,
                  Nation::Carthage,
                  1,
                  5,
                  {-14.0F, 0.0F, z - 12.0F},
                  12,
                  {6.5F, 0.0F, 0.0F}),
      troop_group(QStringLiteral("numidian_left"),
                  Troop::HorseArcher,
                  Nation::Carthage,
                  1,
                  5,
                  {-44.0F, 0.0F, z - 4.0F},
                  8,
                  {5.0F, 0.0F, 0.0F}),
      troop_group(QStringLiteral("numidian_right"),
                  Troop::HorseSpearman,
                  Nation::Carthage,
                  1,
                  5,
                  {24.0F, 0.0F, z - 4.0F},
                  8,
                  {5.0F, 0.0F, 0.0F}),
      troop_group(QStringLiteral("hannibal"),
                  Troop::CarthageSwordCommander,
                  Nation::Carthage,
                  1,
                  1,
                  {0.0F, 0.0F, z - 16.0F},
                  1),
  };
}

auto carthaginian_host_names() -> QStringList {
  return {QStringLiteral("libyan_spears"),
          QStringLiteral("iberian_swords"),
          QStringLiteral("balearic_slingers"),
          QStringLiteral("numidian_left"),
          QStringLiteral("numidian_right"),
          QStringLiteral("hannibal")};
}

void add_spotlight_formation_scenarios(std::vector<ArenaScenarioDefinition>& out) {
  {
    auto s = formation_definition(
        QStringLiteral("spotlight_formations_drill"),
        QStringLiteral("Spotlight: Formations Drill"),
        QStringLiteral("One Carthaginian host on an empty field goes through the "
                       "army formation vocabulary in order - line, column, "
                       "defensive, assault, encirclement - with time between "
                       "orders for every shape to settle."),
        90.0F,
        three_quarter_camera(80.0F));
    dress_spotlight_field(s);
    s.suppress_procedural_props = true;
    s.groups = carthaginian_host(-14.0F);
    const QStringList host = carthaginian_host_names();
    s.steps = {
        form_step(0.3F, host, Intent::Line, {0.0F, 0.0F, -10.0F}, 0.0F, 64.0F),
        form_step(13.0F, host, Intent::Column, {0.0F, 0.0F, -8.0F}, 0.0F, 10.0F),
        form_step(26.0F, host, Intent::Defensive, {0.0F, 0.0F, -6.0F}, 0.0F, 46.0F),
    };
    s.steps.push_back(
        form_step(39.0F, host, Intent::Assault, {0.0F, 0.0F, 2.0F}, 0.0F, 58.0F));
    auto left_horn = form_step(56.0F,
                               {QStringLiteral("numidian_left")},
                               Intent::Assault,
                               {-34.0F, 0.0F, 22.0F},
                               35.0F,
                               16.0F);
    left_horn.formation.options.flank_preference =
        Game::Formation::FlankPreference::StrongLeft;
    s.steps.push_back(std::move(left_horn));
    auto right_horn = form_step(56.0F,
                                {QStringLiteral("numidian_right")},
                                Intent::Assault,
                                {34.0F, 0.0F, 22.0F},
                                -35.0F,
                                16.0F);
    right_horn.formation.options.flank_preference =
        Game::Formation::FlankPreference::StrongRight;
    s.steps.push_back(std::move(right_horn));
    s.steps.push_back(
        form_step(60.0F, host, Intent::Encirclement, {0.0F, 0.0F, 14.0F}, 0.0F, 58.0F));
    s.expectations = {
        expect(Expect::GroupIsRendered, QStringLiteral("libyan_spears")),
        expect(Expect::MovementIsContinuous, QStringLiteral("iberian_swords")),
        expect(Expect::NoRootTeleport, QStringLiteral("libyan_spears")),
    };
    out.push_back(std::move(s));
  }

  {
    auto s = formation_definition(
        QStringLiteral("spotlight_formations_battle"),
        QStringLiteral("Spotlight: Formations In Battle"),
        QStringLiteral("A Roman legion marches up in column, deploys into line "
                       "and drives a wedge forward; the Carthaginian host waits "
                       "in its square, then opens into a crescent before the "
                       "wedge lands so the horns close around it."),
        60.0F,
        three_quarter_camera(90.0F));
    dress_spotlight_field(s);
    s.groups = carthaginian_host(-16.0F);
    const QStringList host = carthaginian_host_names();
    const QStringList legion{QStringLiteral("hastati"),
                             QStringLiteral("principes"),
                             QStringLiteral("triarii"),
                             QStringLiteral("velites"),
                             QStringLiteral("equites"),
                             QStringLiteral("consul")};
    s.groups.push_back(troop_group(legion[0],
                                   Troop::Swordsman,
                                   Nation::RomanRepublic,
                                   2,
                                   7,
                                   {-10.0F, 0.0F, 52.0F},
                                   16,
                                   {0.0F, 0.0F, 5.0F}));
    s.groups.push_back(troop_group(legion[1],
                                   Troop::Swordsman,
                                   Nation::RomanRepublic,
                                   2,
                                   6,
                                   {-4.0F, 0.0F, 52.0F},
                                   16,
                                   {0.0F, 0.0F, 5.0F}));
    s.groups.push_back(troop_group(legion[2],
                                   Troop::Spearman,
                                   Nation::RomanRepublic,
                                   2,
                                   4,
                                   {2.0F, 0.0F, 52.0F},
                                   16,
                                   {0.0F, 0.0F, 5.0F}));
    s.groups.push_back(troop_group(legion[3],
                                   Troop::Archer,
                                   Nation::RomanRepublic,
                                   2,
                                   4,
                                   {8.0F, 0.0F, 52.0F},
                                   12,
                                   {0.0F, 0.0F, 5.0F}));
    s.groups.push_back(troop_group(legion[4],
                                   Troop::MountedSwordsman,
                                   Nation::RomanRepublic,
                                   2,
                                   3,
                                   {14.0F, 0.0F, 52.0F},
                                   8,
                                   {0.0F, 0.0F, 5.0F}));
    s.groups.push_back(troop_group(legion[5],
                                   Troop::RomanVeteranConsul,
                                   Nation::RomanRepublic,
                                   2,
                                   1,
                                   {0.0F, 0.0F, 76.0F},
                                   1));

    auto line = form_step(0.3F, host, Intent::Line, {0.0F, 0.0F, -14.0F}, 0.0F, 64.0F);
    line.formation.options.ranged_placement =
        Game::Formation::RangedPlacement::Skirmish;
    s.steps.push_back(std::move(line));
    s.steps.push_back(
        form_step(0.3F, legion, Intent::Column, {0.0F, 0.0F, 36.0F}, 180.0F, 18.0F));
    s.steps.push_back(
        form_step(3.0F, host, Intent::Defensive, {0.0F, 0.0F, -12.0F}, 0.0F, 50.0F));
    s.steps.push_back(
        form_step(9.0F, legion, Intent::Line, {0.0F, 0.0F, 22.0F}, 180.0F, 54.0F));
    s.steps.push_back(
        form_step(17.0F, legion, Intent::Assault, {0.0F, 0.0F, -12.0F}, 180.0F, 50.0F));
    s.steps.push_back(
        form_step(22.0F, host, Intent::Encirclement, {0.0F, 0.0F, -4.0F}, 0.0F, 58.0F));
    for (auto const& [horn, quarry] :
         {std::pair{QStringLiteral("numidian_left"), QStringLiteral("triarii")},
          std::pair{QStringLiteral("numidian_right"), QStringLiteral("velites")}}) {
      auto close = step_at(36.0F, Command::AttackMove, horn);
      close.target_group = quarry;
      s.steps.push_back(std::move(close));
    }
    s.battle_sides = {{1, QStringLiteral("Carthage"), {0.0F, 0.0F, -16.0F}, 30.0F},
                      {2, QStringLiteral("Rome"), {0.0F, 0.0F, 52.0F}, 30.0F}};
    s.expectations = {
        expect(Expect::GroupIsRendered, QStringLiteral("hastati")),
        expect(Expect::GroupIsRendered, QStringLiteral("libyan_spears")),
        expect(Expect::NoRootTeleport, QStringLiteral("iberian_swords")),
    };
    out.push_back(std::move(s));
  }
}

} // namespace

auto build_formation_definitions() -> std::vector<ArenaScenarioDefinition> {
  std::vector<ArenaScenarioDefinition> result;
  result.reserve(28);
  add_unit_roster_galleries(result);
  add_unit_layout_scenarios(result);
  add_formation_comparisons(result);
  add_army_formation_scenarios(result);
  add_terrain_formation_scenarios(result);
  add_formation_promo_scenarios(result);
  add_spotlight_formation_scenarios(result);
  return result;
}

} // namespace Arena::Scenarios
