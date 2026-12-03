#include <QJsonObject>

#include <gtest/gtest.h>
#include <memory>

#include "map_data.h"
#include "map_diff.h"

namespace {

using namespace MapEditor;

auto forest(const QString& id, float x, const QString& stage = {}) -> ForestElement {
  ForestElement element;
  element.id = id;
  element.x = x;
  element.z = 40.0F;
  if (!stage.isEmpty()) {
    element.extra_fields.insert(QStringLiteral("generated"), stage);
  }
  return element;
}

auto prop(const QString& type, float x, const QString& stage = {}) -> WorldPropElement {
  WorldPropElement element;
  element.type = type;
  element.x = x;
  element.z = 60.0F;
  if (!stage.isEmpty()) {
    element.extra_fields.insert(QStringLiteral("generated"), stage);
  }
  return element;
}

auto base_map() -> std::unique_ptr<MapData> {
  auto map = std::make_unique<MapData>();
  map->set_grid({.width = 101, .height = 101, .tile_size = 1.0F});
  map->add_forest(forest(QStringLiteral("north_wood"), 20, QStringLiteral("forests")));
  map->add_forest(forest(QStringLiteral("south_wood"), 70, QStringLiteral("forests")));
  map->add_world_prop(prop(QStringLiteral("firecamp"), 30, QStringLiteral("dressing")));
  map->add_world_prop(prop(QStringLiteral("well"), 50));
  return map;
}

auto copy_of(const MapData& map) -> std::unique_ptr<MapData> {
  auto copy = std::make_unique<MapData>();
  EXPECT_TRUE(copy->load_from_bytes(map.to_json_bytes()));
  return copy;
}

constexpr int k_props = static_cast<int>(ElementKind::WorldProp);
constexpr int k_forests = static_cast<int>(ElementKind::Forest);

} // namespace

TEST(MapDiff, TheSameDocumentHasNoChanges) {
  const auto before = base_map();
  const auto after = copy_of(*before);
  const MapDiff diff = diff_maps(*before, *after, {QStringLiteral("forests")});
  EXPECT_TRUE(diff.unchanged());
  EXPECT_TRUE(diff.warnings.isEmpty());
  for (const auto& counts : diff.categories) {
    EXPECT_EQ(counts.before, counts.after);
  }
}

TEST(MapDiff, ReorderingIsNotAChange) {
  const auto before = base_map();
  auto after = std::make_unique<MapData>();
  after->set_grid(before->grid());
  after->add_world_prop(prop(QStringLiteral("well"), 50));
  after->add_world_prop(
      prop(QStringLiteral("firecamp"), 30, QStringLiteral("dressing")));
  after->add_forest(
      forest(QStringLiteral("south_wood"), 70, QStringLiteral("forests")));
  after->add_forest(
      forest(QStringLiteral("north_wood"), 20, QStringLiteral("forests")));
  EXPECT_TRUE(diff_maps(*before, *after).unchanged());
}

TEST(MapDiff, ARerolledStageShowsAsItsOwnChangesOnly) {
  const auto before = base_map();
  const auto after = copy_of(*before);
  // The dressing stage rerolled: its firecamp went, two new props came.
  after->remove_world_prop(0);
  after->add_world_prop(
      prop(QStringLiteral("firecamp"), 80, QStringLiteral("dressing")));
  after->add_world_prop(prop(QStringLiteral("cart"), 85, QStringLiteral("dressing")));
  const MapDiff diff = diff_maps(*before, *after, {QStringLiteral("forests")});

  EXPECT_EQ(diff.count(ChangeKind::Moved), 1)
      << "the same firecamp somewhere else is a move, not a removal and an addition";
  EXPECT_EQ(diff.count(ChangeKind::Added), 1);
  EXPECT_EQ(diff.count(ChangeKind::Removed), 0);
  EXPECT_TRUE(diff.warnings.isEmpty()) << diff.warnings.join("; ").toStdString();
  for (const auto& change : diff.changes) {
    EXPECT_EQ(change.category, k_props);
    EXPECT_EQ(change.stage, QStringLiteral("dressing"));
  }
}

TEST(MapDiff, ALockedStageThatMovesIsAWarning) {
  const auto before = base_map();
  const auto after = copy_of(*before);
  after->update_forest(
      0, forest(QStringLiteral("north_wood"), 25, QStringLiteral("forests")));
  const MapDiff diff = diff_maps(*before, *after, {QStringLiteral("forests")});
  ASSERT_EQ(diff.changes.size(), 1);
  EXPECT_EQ(diff.changes.first().kind, ChangeKind::Moved);
  EXPECT_TRUE(diff.changes.first().paired_by_id);
  EXPECT_EQ(diff.changes.first().before, (ElementRef{k_forests, 0}));
  ASSERT_EQ(diff.warnings.size(), 1);
  EXPECT_TRUE(diff.warnings.first().contains(QStringLiteral("locked forests")))
      << diff.warnings.first().toStdString();

  EXPECT_TRUE(diff_maps(*before, *after).warnings.isEmpty())
      << "with forests unlocked the move is the reroll's business";
}

TEST(MapDiff, AMovedAuthoredElementIsAlwaysAWarning) {
  const auto before = base_map();
  const auto after = copy_of(*before);
  after->update_world_prop(1, prop(QStringLiteral("well"), 55));
  const MapDiff diff = diff_maps(*before, *after);
  ASSERT_EQ(diff.changes.size(), 1);
  EXPECT_EQ(diff.changes.first().kind, ChangeKind::Moved);
  EXPECT_TRUE(diff.changes.first().authored);
  ASSERT_EQ(diff.warnings.size(), 1);
  EXPECT_TRUE(diff.warnings.first().contains(QStringLiteral("authored")));
}

TEST(MapDiff, AddedAndRemovedTogetherAreCountedPerCategory) {
  const auto before = base_map();
  const auto after = copy_of(*before);
  after->remove_forest(1);
  after->add_forest(forest(QStringLiteral("east_wood"), 90, QStringLiteral("forests")));
  after->update_forest(0, [] {
    auto edited = forest(QStringLiteral("north_wood"), 20, QStringLiteral("forests"));
    edited.radius = 30.0F;
    return edited;
  }());
  const MapDiff diff = diff_maps(*before, *after);
  const auto& counts = diff.categories.at(k_forests);
  EXPECT_EQ(counts.before, 2);
  EXPECT_EQ(counts.after, 2);
  EXPECT_EQ(counts.added, 1);
  EXPECT_EQ(counts.removed, 1);
  EXPECT_EQ(counts.changed, 1) << "north_wood kept its id and grew";
  EXPECT_EQ(counts.moved, 0);
}

TEST(MapDiff, ElementsWithoutIdsThatMovedAndChangedAreNotGuessed) {
  const auto before = base_map();
  const auto after = copy_of(*before);
  auto bigger = prop(QStringLiteral("well"), 58);
  bigger.scale = 2.0F;
  after->update_world_prop(1, bigger);
  const MapDiff diff = diff_maps(*before, *after);
  EXPECT_EQ(diff.count(ChangeKind::Removed), 1);
  EXPECT_EQ(diff.count(ChangeKind::Added), 1);
  EXPECT_FALSE(diff.limitations.isEmpty())
      << "the diff says why it could not pair them";
}
