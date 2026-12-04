#include <QFileInfo>
#include <QVariantList>
#include <QVariantMap>

#include <gtest/gtest.h>

#include "game/map/map_catalog.h"

namespace {

auto load_map_entry(const QString& relative_path) -> QVariantMap {
  const QString path = QStringLiteral("assets/maps/%1").arg(relative_path);
  EXPECT_TRUE(QFileInfo::exists(path)) << path.toStdString();
  return Game::Map::MapCatalog::load_single_map(path);
}

} // namespace

TEST(MapCatalogTest, MapsWithUndeadZonesAreSoloPlayable) {

  const QVariantMap entry = load_map_entry(QStringLiteral("map_forest.json"));

  ASSERT_FALSE(entry.isEmpty());
  EXPECT_TRUE(entry.value(QStringLiteral("soloPlayable")).toBool())
      << "Blackpine Hollow rings its shrine bowl with undead zones, so it is worth "
         "starting with no second player";
  EXPECT_GE(entry.value(QStringLiteral("playerCount")).toInt(), 2);
}

TEST(MapCatalogTest, ConventionalSkirmishMapsAreNotSoloPlayable) {

  const QVariantMap entry = load_map_entry(QStringLiteral("map_rivers.json"));

  ASSERT_FALSE(entry.isEmpty());
  EXPECT_FALSE(entry.value(QStringLiteral("soloPlayable")).toBool())
      << "The Two Fords is the skirmish set's plain match: it ships no undead "
         "zone, so it needs a second player to be worth starting";
  EXPECT_GE(entry.value(QStringLiteral("playerCount")).toInt(), 2);
}

TEST(MapCatalogTest, MapsHiddenFromSkirmishAreNotListed) {
  const QVariantMap entry = load_map_entry(QStringLiteral("map_tutorial.json"));

  EXPECT_TRUE(entry.isEmpty())
      << "the tutorial map is a scripted mission stage, not a free-play choice";
}

TEST(MapCatalogTest, AnAuthoredCityFixesItsSidesNation) {
  const QVariantMap entry = load_map_entry(QStringLiteral("map_rome.json"));

  ASSERT_FALSE(entry.isEmpty());
  const QVariantMap cities = entry.value(QStringLiteral("city_nations")).toMap();
  EXPECT_EQ(cities.value(QStringLiteral("1")).toString(),
            QStringLiteral("roman_republic"))
      << "the side handed Rome's insulae must play Rome, or its new homes rise "
         "Punic among the Roman streets";
  EXPECT_FALSE(cities.contains(QStringLiteral("2")))
      << "a lone authored barracks is a camp, not a city: that side picks freely";
}

TEST(MapCatalogTest, ConventionalMapsFixNoNation) {
  const QVariantMap entry = load_map_entry(QStringLiteral("map_rivers.json"));

  ASSERT_FALSE(entry.isEmpty());
  EXPECT_TRUE(entry.value(QStringLiteral("city_nations")).toMap().isEmpty());
}
