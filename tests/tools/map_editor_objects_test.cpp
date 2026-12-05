#include <QJsonObject>

#include <gtest/gtest.h>
#include <memory>

#include "map_data.h"
#include "object_index.h"

namespace {

using namespace MapEditor;

auto troops(const QString& type,
            int player_id,
            const QString& nation,
            float x) -> TroopSpawnElement {
  TroopSpawnElement spawn;
  spawn.type = type;
  spawn.player_id = player_id;
  spawn.nation = nation;
  spawn.x = x;
  spawn.z = 10.0F;
  return spawn;
}

auto building(const QString& type,
              int player_id,
              bool generated,
              float x) -> StructureElement {
  StructureElement structure;
  structure.type = type;
  structure.player_id = player_id;
  structure.x = x;
  structure.z = 30.0F;
  if (generated) {
    structure.extra_fields.insert(QStringLiteral("settlement"),
                                  QStringLiteral("hill_town"));
  }
  return structure;
}

// Two spearmen with the same name, a Carthaginian elephant, a generated and
// an authored home, and two forests, one without an id.
auto crowded_map() -> std::unique_ptr<MapData> {
  auto map = std::make_unique<MapData>();
  map->set_grid({.width = 101, .height = 101, .tile_size = 1.0F});
  map->add_troop_spawn(
      troops(QStringLiteral("spearman"), 1, QStringLiteral("roman"), 10));
  map->add_troop_spawn(
      troops(QStringLiteral("spearman"), 1, QStringLiteral("roman"), 20));
  map->add_troop_spawn(
      troops(QStringLiteral("elephant"), 2, QStringLiteral("carthage"), 80));
  map->add_structure(building(QStringLiteral("home"), 0, true, 40));
  map->add_structure(building(QStringLiteral("home"), 0, false, 50));
  ForestElement grove;
  grove.id = QStringLiteral("grove_7");
  grove.x = 60;
  grove.z = 60;
  map->add_forest(grove);
  // add_forest would name it; a map loaded from an older file keeps the gap.
  ForestElement anonymous;
  anonymous.x = 70;
  anonymous.z = 70;
  map->insert_forest(1, anonymous);
  return map;
}

auto refs_of(const QVector<ObjectEntry>& entries) -> QVector<ElementRef> {
  QVector<ElementRef> refs;
  for (const auto& entry : entries) {
    refs.append(entry.ref);
  }
  return refs;
}

constexpr int k_troops = static_cast<int>(ElementKind::TroopSpawn);
constexpr int k_buildings = static_cast<int>(ElementKind::Structure);
constexpr int k_forests = static_cast<int>(ElementKind::Forest);

} // namespace

TEST(ObjectIndex, EveryElementIsAnEntryEvenWithTheSameName) {
  const auto map = crowded_map();
  const auto entries = index_objects(*map);
  ASSERT_EQ(entries.size(), 7);
  const auto spearmen = filter_objects(entries, {.text = QStringLiteral("spearman")});
  EXPECT_EQ(refs_of(spearmen), (QVector<ElementRef>{{k_troops, 0}, {k_troops, 1}}))
      << "two rows, told apart by their element, not their name";
}

TEST(ObjectIndex, AllCarthaginianSpawns) {
  const auto map = crowded_map();
  const auto entries = index_objects(*map);
  const auto found =
      filter_objects(entries, {.kind = k_troops, .nation = QStringLiteral("Carthage")});
  EXPECT_EQ(refs_of(found), (QVector<ElementRef>{{k_troops, 2}}));
  EXPECT_EQ(refs_of(filter_objects(entries, {.text = QStringLiteral("player 2")})),
            (QVector<ElementRef>{{k_troops, 2}}));
}

TEST(ObjectIndex, OwnersAndNeutralBuildings) {
  const auto map = crowded_map();
  const auto entries = index_objects(*map);
  EXPECT_EQ(filter_objects(entries, {.player = 1}).size(), 2);
  EXPECT_EQ(refs_of(filter_objects(entries, {.player = 0})),
            (QVector<ElementRef>{{k_buildings, 0}, {k_buildings, 1}}))
      << "forests have no owner and are not neutral buildings";
}

TEST(ObjectIndex, GeneratedAndAuthoredAreToldApartWithTheirStage) {
  const auto map = crowded_map();
  const auto entries = index_objects(*map);
  const auto generated = filter_objects(entries, {.provenance = Provenance::Generated});
  ASSERT_EQ(refs_of(generated), (QVector<ElementRef>{{k_buildings, 0}}));
  EXPECT_EQ(generated.first().stage, QStringLiteral("settlement: hill_town"));
  EXPECT_EQ(filter_objects(entries, {.provenance = Provenance::Authored}).size(), 6);
  EXPECT_EQ(
      refs_of(filter_objects(entries, {.text = QStringLiteral("hill_town home")})),
      (QVector<ElementRef>{{k_buildings, 0}}));
}

TEST(ObjectIndex, SparseIdsStillListEveryForest) {
  const auto map = crowded_map();
  const auto forests = filter_objects(index_objects(*map), {.kind = k_forests});
  ASSERT_EQ(forests.size(), 2);
  EXPECT_EQ(forests[0].id, QStringLiteral("grove_7"));
  EXPECT_TRUE(forests[1].id.isEmpty());
  EXPECT_EQ(
      refs_of(filter_objects(index_objects(*map), {.text = QStringLiteral("grove_7")})),
      (QVector<ElementRef>{{k_forests, 0}}));
}

TEST(ObjectIndex, OnlyTheNamedElements) {
  const auto map = crowded_map();
  ObjectFilter filter;
  filter.only = QSet<ElementRef>{{k_troops, 2}, {k_forests, 1}};
  EXPECT_EQ(refs_of(filter_objects(index_objects(*map), filter)),
            (QVector<ElementRef>{{k_troops, 2}, {k_forests, 1}}));
}

TEST(ObjectIndex, TheIndexFollowsTheMapAfterADelete) {
  const auto map = crowded_map();
  map->remove_troop_spawn(0);
  const auto entries = index_objects(*map);
  const auto spearmen = filter_objects(entries, {.text = QStringLiteral("spearman")});
  ASSERT_EQ(spearmen.size(), 1);
  EXPECT_EQ(spearmen.first().ref, (ElementRef{k_troops, 0}))
      << "the survivor moved up; its row points at its new index";
  ASSERT_TRUE(spearmen.first().at.has_value());
  EXPECT_FLOAT_EQ(static_cast<float>(spearmen.first().at->x()), 20.0F);
}
