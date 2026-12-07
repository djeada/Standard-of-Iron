#include <QJsonObject>
#include <QStringList>

#include <algorithm>
#include <gtest/gtest.h>
#include <iterator>
#include <memory>
#include <string>

#include "battlefield_problems.h"
#include "element_ops.h"
#include "map_data.h"
#include "mission_data.h"
#include "placement_audit.h"

namespace {

using namespace MapEditor;

auto road(QPointF a,
          QPointF b,
          const QString& type = QStringLiteral("road")) -> LinearElement {
  LinearElement element;
  element.type = type;
  element.start = QVector2D(static_cast<float>(a.x()), static_cast<float>(a.y()));
  element.end = QVector2D(static_cast<float>(b.x()), static_cast<float>(b.y()));
  element.waypoints = {a, b};
  return element;
}

auto troops(const QString& type, int player_id, QPointF at) -> TroopSpawnElement {
  TroopSpawnElement spawn;
  spawn.type = type;
  spawn.player_id = player_id;
  spawn.x = static_cast<float>(at.x());
  spawn.z = static_cast<float>(at.y());
  return spawn;
}

// A two-sided map with one through road: nothing to report.
auto sound_map() -> std::unique_ptr<MapData> {
  auto data = std::make_unique<MapData>();
  data->set_name(QStringLiteral("problems"));
  data->set_grid({.width = 101, .height = 101, .tile_size = 1.0F});
  data->add_linear_element(road({0, 50}, {100, 50}));
  data->add_troop_spawn(troops(QStringLiteral("spearman"), 1, {20, 40}));
  data->add_troop_spawn(troops(QStringLiteral("archer"), 2, {80, 60}));
  return data;
}

auto with_check(const QVector<BattlefieldProblem>& problems,
                const QString& check_id) -> QVector<BattlefieldProblem> {
  QVector<BattlefieldProblem> found;
  std::copy_if(problems.begin(),
               problems.end(),
               std::back_inserter(found),
               [&](const BattlefieldProblem& p) { return p.check_id == check_id; });
  return found;
}

auto describe(const QVector<BattlefieldProblem>& problems) -> std::string {
  QStringList lines;
  for (const auto& problem : problems) {
    lines.append(problem.check_id + QStringLiteral(": ") + problem.message);
  }
  return lines.join(QStringLiteral("\n")).toStdString();
}

} // namespace

TEST(BattlefieldProblems, ASoundMapHasNone) {
  const auto map = sound_map();
  const auto problems = collect_battlefield_problems(*map);
  EXPECT_TRUE(problems.isEmpty()) << describe(problems);
}

TEST(BattlefieldProblems, ARoadThatStopsInAFieldPointsAtTheRoadAndItsEnd) {
  const auto map = sound_map();
  map->add_linear_element(road({30, 50}, {30, 80}));
  const auto problems = collect_battlefield_problems(*map);
  const auto dead = with_check(problems, QStringLiteral("roads.dead_end"));
  ASSERT_EQ(dead.size(), 1) << describe(problems);
  EXPECT_EQ(dead.first().severity, ProblemSeverity::Warning);
  ASSERT_TRUE(dead.first().at.has_value());
  EXPECT_NEAR(dead.first().at->x(), 30.0, 0.5);
  EXPECT_NEAR(dead.first().at->y(), 80.0, 0.5);
  EXPECT_EQ(dead.first().element,
            (ElementRef{static_cast<int>(ElementKind::Linear), 1}))
      << "the spur, not the through road it leaves";
}

TEST(BattlefieldProblems, FixingOneProblemClearsOnlyThatOne) {
  const auto map = sound_map();
  map->add_linear_element(road({30, 50}, {30, 80}));
  map->add_troop_spawn(troops(QStringLiteral("dragon"), 2, {70, 30}));
  const auto before = collect_battlefield_problems(*map);
  ASSERT_EQ(with_check(before, QStringLiteral("roads.dead_end")).size(), 1);
  const auto unknown = with_check(before, QStringLiteral("spawns.unknown_type"));
  ASSERT_EQ(unknown.size(), 1) << describe(before);
  EXPECT_EQ(unknown.first().severity, ProblemSeverity::Error);
  EXPECT_EQ(unknown.first().element,
            (ElementRef{static_cast<int>(ElementKind::TroopSpawn), 2}));
  EXPECT_EQ(before.first().severity, ProblemSeverity::Error)
      << "errors are listed first";

  map->update_troop_spawn(2, troops(QStringLiteral("swordsman"), 2, {70, 30}));
  const auto after = collect_battlefield_problems(*map);
  EXPECT_TRUE(with_check(after, QStringLiteral("spawns.unknown_type")).isEmpty());
  EXPECT_EQ(with_check(after, QStringLiteral("roads.dead_end")),
            with_check(before, QStringLiteral("roads.dead_end")))
      << "the road's problem is untouched by fixing the troops";
}

TEST(BattlefieldProblems, AHistoricalCommanderIsAKnownTroop) {
  const auto map = sound_map();
  map->add_troop_spawn(troops(QStringLiteral("roman_veteran_consul"), 1, {25, 45}));
  map->add_troop_spawn(troops(QStringLiteral("civilian"), 1, {25, 55}));
  const auto problems = collect_battlefield_problems(*map);
  EXPECT_TRUE(with_check(problems, QStringLiteral("spawns.unknown_type")).isEmpty())
      << describe(problems);
}

TEST(BattlefieldProblems, TroopsOffTheGridAreAnErrorOnTheEdge) {
  const auto map = sound_map();
  map->add_troop_spawn(troops(QStringLiteral("archer"), 1, {130, 20}));
  const auto problems = collect_battlefield_problems(*map);
  const auto outside = with_check(problems, QStringLiteral("bounds.outside"));
  ASSERT_EQ(outside.size(), 1) << describe(problems);
  EXPECT_EQ(outside.first().element,
            (ElementRef{static_cast<int>(ElementKind::TroopSpawn), 2}));
  ASSERT_TRUE(outside.first().at.has_value());
  EXPECT_LE(outside.first().at->x(), 100.5) << "the marker sits on the map's edge";
}

TEST(BattlefieldProblems, AOneSidedMapSaysASkirmishNeedsTwo) {
  MapData map;
  map.set_grid({.width = 101, .height = 101, .tile_size = 1.0F});
  map.add_linear_element(road({0, 50}, {100, 50}));
  map.add_troop_spawn(troops(QStringLiteral("archer"), 1, {20, 40}));
  const auto problems = collect_battlefield_problems(map);
  const auto sides = with_check(problems, QStringLiteral("players.too_few"));
  ASSERT_EQ(sides.size(), 1) << describe(problems);
  EXPECT_EQ(sides.first().severity, ProblemSeverity::Info);

  MissionData mission;
  const auto with_mission = collect_battlefield_problems(map, &mission);
  EXPECT_TRUE(with_check(with_mission, QStringLiteral("players.too_few")).isEmpty())
      << "a mission brings its own sides";
  EXPECT_TRUE(with_check(with_mission, QStringLiteral("mission.invalid")).isEmpty())
      << "a freshly made mission is a valid one";

  mission.set_root(QJsonObject{});
  EXPECT_FALSE(with_check(collect_battlefield_problems(map, &mission),
                          QStringLiteral("mission.invalid"))
                   .isEmpty())
      << "an empty mission fails its own validation";
}

TEST(PlacementAuditFindings, EachFindingIsPlacedAndTiedToItsElement) {
  const auto map = sound_map();
  const QByteArray json = R"([
    {"category": "crossing", "object": "roads[0]", "type": "road",
     "x": 40.0, "z": 50.0, "message": "road in water"},
    {"category": "water", "object": "spawns[1]", "type": "archer",
     "x": 80.0, "z": 60.0, "message": "archer in water"},
    {"category": "slope", "object": "world_props[9]", "type": "tent",
     "x": 5.0, "z": 5.0, "message": "tent on broken ground"}
  ])";
  const auto problems = PlacementAudit::parse_findings(json, *map);
  ASSERT_TRUE(problems.has_value());
  ASSERT_EQ(problems->size(), 3);

  EXPECT_EQ(problems->at(0).check_id, QStringLiteral("placement.crossing"));
  EXPECT_EQ(problems->at(0).element.kind, static_cast<int>(ElementKind::Linear));
  EXPECT_EQ(problems->at(1).element.kind, static_cast<int>(ElementKind::TroopSpawn));
  EXPECT_EQ(problems->at(1).element.index, 1);
  // Nothing of the document stands there, so the problem is only a place.
  EXPECT_FALSE(problems->at(2).element.is_valid());
  EXPECT_EQ(problems->at(2).at, QPointF(5.0, 5.0));
}

TEST(PlacementAuditFindings, OutputThatIsNotAFindingsListIsRefused) {
  QString error;
  EXPECT_FALSE(
      PlacementAudit::parse_findings("Traceback", *sound_map(), &error).has_value());
  EXPECT_FALSE(error.isEmpty());
}
