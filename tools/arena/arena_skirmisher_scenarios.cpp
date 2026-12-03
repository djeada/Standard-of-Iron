#include "arena_skirmisher_scenarios.h"

#include <utility>
#include <vector>

#include "arena_scenario_builders.h"
#include "arena_scenarios.h"

namespace Arena::Scenarios {
namespace {

using namespace builders;

using Command = ScenarioCommandKind;
using Expect = ArenaExpectationKind;
using Nation = Game::Systems::NationID;
using Troop = Game::Units::TroopType;

constexpr int k_rome_owner = 1;
constexpr int k_carthage_owner = 2;

auto skirmisher_lineup() -> ArenaScenarioDefinition {
  auto s = definition(
      QString::fromLatin1(k_skirmisher_lineup_id),
      QStringLiteral("Skirmisher Lineup"),
      QStringLiteral("Roman velites with parma, javelins and wolf-skin beside "
                     "unarmoured Balearic slingers, facing the camera and turned "
                     "away."),
      10.0F,
      {6.0F, 8.0F, 0.0F});
  s.suppress_terrain_scatter = true;
  s.select_spawned_units = false;
  s.suppress_spawn_anchor = true;
  s.suppress_ui_overlays = true;
  s.camera_focus = QVector3D(0.0F, 0.6F, 0.0F);
  s.owner_teams = {{.owner_id = k_rome_owner, .team_id = 1},
                   {.owner_id = k_carthage_owner, .team_id = 1}};

  struct LineupEntry {
    const char* group_name{};
    Troop troop;
    Nation nation;
    int owner{};
    float x{};
    float facing{};
  };
  const LineupEntry entries[] = {
      {"velites", Troop::Velites, Nation::RomanRepublic, k_rome_owner, -2.4F, 0.0F},
      {"velites_back",
       Troop::Velites,
       Nation::RomanRepublic,
       k_rome_owner,
       -0.8F,
       180.0F},
      {"slingers", Troop::Slinger, Nation::Carthage, k_carthage_owner, 0.8F, 0.0F},
      {"slingers_back",
       Troop::Slinger,
       Nation::Carthage,
       k_carthage_owner,
       2.4F,
       180.0F},
  };
  for (auto const& entry : entries) {
    auto troop = nation_group(QString::fromLatin1(entry.group_name),
                              entry.troop,
                              entry.nation,
                              entry.owner,
                              1,
                              {entry.x, 0.0F, 0.0F},
                              1);
    troop.facing_degrees = entry.facing;
    s.groups.push_back(std::move(troop));
    s.steps.push_back(at(0.05F, Command::Hold, QString::fromLatin1(entry.group_name)));
    s.expectations.push_back(
        expectation(Expect::GroupExists, QString::fromLatin1(entry.group_name)));
    s.expectations.push_back(
        expectation(Expect::GroupIsRendered, QString::fromLatin1(entry.group_name)));
  }
  s.expectations.push_back(expectation(Expect::FrameBudget, {}, {}, 33.34F, 0.25F));
  return s;
}

auto skirmisher_screen() -> ArenaScenarioDefinition {
  auto s = definition(
      QString::fromLatin1(k_skirmisher_screen_id),
      QStringLiteral("Skirmish Screen"),
      QStringLiteral("Velites and Balearic slingers trade javelins and stones ahead "
                     "of their lines. When the Carthaginian spearmen advance, the "
                     "velites fall back behind the legionaries on their own."),
      22.0F,
      {26.0F, 34.0F, -20.0F});
  s.camera_focus = QVector3D(0.0F, 0.0F, 2.0F);
  s.owner_teams = {{.owner_id = k_rome_owner, .team_id = 1},
                   {.owner_id = k_carthage_owner, .team_id = 2}};

  s.groups = {
      nation_group(QStringLiteral("roman_line"),
                   Troop::Swordsman,
                   Nation::RomanRepublic,
                   k_rome_owner,
                   2,
                   {-1.5F, 0.0F, -5.0F},
                   0,
                   {3.0F, 0.0F, 0.0F}),
      nation_group(QStringLiteral("velites"),
                   Troop::Velites,
                   Nation::RomanRepublic,
                   k_rome_owner,
                   1,
                   {0.0F, 0.0F, 1.0F}),
      nation_group(QStringLiteral("slingers"),
                   Troop::Slinger,
                   Nation::Carthage,
                   k_carthage_owner,
                   1,
                   {0.0F, 0.0F, 8.5F}),
      nation_group(QStringLiteral("carthage_line"),
                   Troop::Spearman,
                   Nation::Carthage,
                   k_carthage_owner,
                   2,
                   {-1.5F, 0.0F, 14.0F},
                   0,
                   {3.0F, 0.0F, 0.0F}),
  };
  s.steps = {
      at(0.0F, Command::Hold, QStringLiteral("roman_line")),
      at(0.2F, Command::Attack, QStringLiteral("velites"), QStringLiteral("slingers")),
      at(0.2F, Command::Attack, QStringLiteral("slingers"), QStringLiteral("velites")),
      at(4.0F,
         Command::Attack,
         QStringLiteral("carthage_line"),
         QStringLiteral("velites")),
  };
  s.expectations.push_back(expectation(Expect::ProjectileFlightObserved,
                                       QStringLiteral("velites"),
                                       QStringLiteral("slingers")));
  s.expectations.push_back(expectation(Expect::ProjectileFlightObserved,
                                       QStringLiteral("slingers"),
                                       QStringLiteral("velites")));
  s.expectations.push_back(
      expectation(Expect::AttackAnimationObserved, QStringLiteral("velites")));
  s.expectations.push_back(
      expectation(Expect::AttackAnimationObserved, QStringLiteral("slingers")));
  auto withdrew = expectation(
      Expect::GroupReachedDestination, QStringLiteral("velites"), {}, 0.0F, 4.0F, 2.5F);
  withdrew.position = QVector3D(0.0F, 0.0F, -2.0F);
  s.expectations.push_back(withdrew);
  return s;
}

auto slinger_cast() -> ArenaScenarioDefinition {
  auto s = definition(
      QString::fromLatin1(k_slinger_cast_id),
      QStringLiteral("Slinger Cast"),
      QStringLiteral("A close, side-on look at Balearic slingers whirling and "
                     "casting at a velites screen: the side-on set, the overhead "
                     "whirl, the release and the whip-down follow-through."),
      9.0F,
      {3.6F, 10.0F, 90.0F});
  s.suppress_terrain_scatter = true;
  s.suppress_spawn_anchor = true;
  s.suppress_ui_overlays = true;
  s.select_spawned_units = false;
  s.camera_focus = QVector3D(0.0F, 0.75F, 0.0F);
  s.owner_teams = {{.owner_id = k_rome_owner, .team_id = 1},
                   {.owner_id = k_carthage_owner, .team_id = 2}};
  auto slingers = nation_group(QStringLiteral("slingers"),
                               Troop::Slinger,
                               Nation::Carthage,
                               k_carthage_owner,
                               1,
                               {0.0F, 0.0F, 0.0F},
                               1);
  slingers.facing_degrees = 0.0F;
  s.groups = {
      std::move(slingers),
      nation_group(QStringLiteral("velites"),
                   Troop::Velites,
                   Nation::RomanRepublic,
                   k_rome_owner,
                   1,
                   {0.0F, 0.0F, 7.5F}),
  };
  s.steps = {
      at(0.1F, Command::Hold, QStringLiteral("velites")),
      at(0.2F, Command::Attack, QStringLiteral("slingers"), QStringLiteral("velites")),
  };
  s.expectations.push_back(
      expectation(Expect::AttackAnimationObserved, QStringLiteral("slingers")));
  return s;
}

auto march(float time,
           const QString& group_name,
           QVector3D destination) -> ArenaScenarioStep {
  auto step = at(time, Command::Move, group_name);
  step.destination = destination;
  return step;
}

// The forest-ambush example (#1661): Carthaginian bowmen hide in a wood beside
// a road and shoot the Roman column marching along it. Nobody on the road can
// see them, however close it passes, and the legionaries sent in after them
// halt at the tree line - only light troops go into a wood.
auto forest_ambush() -> ArenaScenarioDefinition {
  auto s = definition(
      QString::fromLatin1(k_forest_ambush_id),
      QStringLiteral("Forest Ambush"),
      QStringLiteral("Balearic slingers and archers wait in a wood beside the road. "
                     "A Roman column marches past within bowshot and cannot find "
                     "them; the legionaries ordered into the trees stop at the "
                     "tree line, because only light troops go into a wood."),
      30.0F,
      {30.0F, 34.0F, -24.0F});
  s.camera_focus = QVector3D(-4.0F, 0.0F, 0.0F);
  s.ground_type = QStringLiteral("forest_mud");
  s.owner_teams = {{.owner_id = k_rome_owner, .team_id = 1},
                   {.owner_id = k_carthage_owner, .team_id = 2}};

  s.roads.push_back(street({-1.0F, 0.0F, -30.0F}, {-1.0F, 0.0F, 30.0F}, 3.0F, "earth"));
  Game::Map::Forest wood;
  wood.id = QStringLiteral("ambush_wood");
  wood.x = -11.0F;
  wood.z = 0.0F;
  wood.radius = 7.0F;
  s.forests.push_back(wood);
  s.resource_patches = {
      patch("pine_tree", 6, {-16.0F, 0.0F, -6.0F}, {0.0F, 0.0F, 2.6F}, 1.15F),
      patch("pine_tree", 5, {-13.0F, 0.0F, -5.0F}, {0.0F, 0.0F, 2.8F}, 1.1F),
      patch("pine_tree", 4, {-10.0F, 0.0F, -6.5F}, {0.0F, 0.0F, 4.0F}, 1.2F),
  };

  s.groups = {
      nation_group(QStringLiteral("bows"),
                   Troop::Archer,
                   Nation::Carthage,
                   k_carthage_owner,
                   1,
                   {-7.0F, 0.0F, -1.5F}),
      nation_group(QStringLiteral("slingers"),
                   Troop::Slinger,
                   Nation::Carthage,
                   k_carthage_owner,
                   1,
                   {-7.5F, 0.0F, 2.0F}),
      nation_group(QStringLiteral("column"),
                   Troop::Spearman,
                   Nation::RomanRepublic,
                   k_rome_owner,
                   1,
                   {-1.0F, 0.0F, -24.0F}),
      nation_group(QStringLiteral("legion"),
                   Troop::Swordsman,
                   Nation::RomanRepublic,
                   k_rome_owner,
                   1,
                   {4.0F, 0.0F, -2.0F}),
  };
  s.steps = {
      at(0.0F, Command::Hold, QStringLiteral("bows")),
      at(0.0F, Command::Hold, QStringLiteral("slingers")),
      march(0.5F, QStringLiteral("column"), {-1.0F, 0.0F, 26.0F}),
      march(15.0F, QStringLiteral("legion"), {-11.0F, 0.0F, 0.0F}),
  };

  s.expectations.push_back(
      expectation(Expect::GroupHealthReduced, QStringLiteral("column")));
  s.expectations.push_back(expectation(Expect::ProjectileFlightObserved,
                                       QStringLiteral("bows"),
                                       QStringLiteral("column")));
  s.expectations.push_back(expectation(
      Expect::GroupConcealedFrom, QStringLiteral("bows"), QStringLiteral("column")));
  s.expectations.push_back(expectation(Expect::GroupConcealedFrom,
                                       QStringLiteral("slingers"),
                                       QStringLiteral("column")));
  auto held = expectation(Expect::GroupHeldOutsideDestination,
                          QStringLiteral("legion"),
                          {},
                          0.0F,
                          0.0F,
                          3.0F);
  held.position = QVector3D(-11.0F, 0.0F, 0.0F);
  s.expectations.push_back(held);
  return s;
}

} // namespace

auto build_skirmisher_definitions() -> std::vector<ArenaScenarioDefinition> {
  std::vector<ArenaScenarioDefinition> result;
  result.push_back(skirmisher_lineup());
  result.push_back(skirmisher_screen());
  result.push_back(slinger_cast());
  result.push_back(forest_ambush());
  return result;
}

} // namespace Arena::Scenarios
