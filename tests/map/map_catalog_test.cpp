#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QTemporaryDir>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

#include <gtest/gtest.h>

#include "game/map/json_file.h"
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

TEST(MapCatalogTest, ASkirmishOffersTheMapsOfItsListEachOnceAndNoOthers) {
  const QStringList listed =
      Game::Map::read_json_object(QStringLiteral("assets/data/skirmish_maps.json"))
          .value(QStringLiteral("maps"))
          .toVariant()
          .toStringList();
  QStringList offered;
  QSet<QString> names;
  for (const QVariant& row : Game::Map::MapCatalog::available_maps()) {
    const QVariantMap map = row.toMap();
    const QString name = map.value(QStringLiteral("name")).toString();
    offered.append(QFileInfo(map.value(QStringLiteral("path")).toString()).fileName());
    names.insert(name);
    EXPECT_TRUE(map.value(QStringLiteral("playerCount")).toInt() >= 2 ||
                map.value(QStringLiteral("soloPlayable")).toBool())
        << name.toStdString() << " has nobody to fight";
  }

  EXPECT_EQ(offered, listed);
  EXPECT_EQ(names.size(), listed.size())
      << "the player sees the same battlefield in two rows";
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

TEST(MapCatalogTest, OnlySupportedLocalExportsAppearInMyMaps) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  QFile input(QStringLiteral("assets/maps/map_rivers.json"));
  ASSERT_TRUE(input.open(QIODevice::ReadOnly));
  auto map = QJsonDocument::fromJson(input.readAll()).object();
  const auto put = [&](const QString& name, const QJsonObject& root) {
    QFile file(dir.filePath(name));
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    const auto bytes = QJsonDocument(root).toJson();
    ASSERT_EQ(file.write(bytes), bytes.size());
  };
  put(QStringLiteral("draft.json"), map);
  map["player_map_version"] = 2;
  put(QStringLiteral("future.json"), map);
  map["player_map_version"] = 1;
  map["name"] = QStringLiteral("The crossing");
  map["thumbnail"] = QStringLiteral("file:///private-image");
  put(QStringLiteral("map_rivers.json"), map);
  map["grid"] = QJsonObject{{"width", 50000}, {"height", 50000}};
  put(QStringLiteral("oversize.json"), map);
#ifndef Q_OS_WIN
  ASSERT_TRUE(QFile::link(dir.filePath(QStringLiteral("map_rivers.json")),
                          dir.filePath(QStringLiteral("link.json"))));
#endif
  Game::Map::MapCatalog catalog;
  QEventLoop loop;
  QObject::connect(
      &catalog, &Game::Map::MapCatalog::loading_changed, &loop, &QEventLoop::quit);
  QTimer::singleShot(5000, &loop, &QEventLoop::quit);
  catalog.load_player_maps_async(dir.path());
  EXPECT_TRUE(catalog.isLoading());
  EXPECT_TRUE(catalog.maps().isEmpty());
  loop.exec();
  ASSERT_FALSE(catalog.isLoading());
  const auto maps = catalog.maps();
  ASSERT_EQ(maps.size(), 1);
  const auto entry = maps.first().toMap();
  EXPECT_EQ(entry.value("path").toString(),
            dir.filePath(QStringLiteral("map_rivers.json")));
  EXPECT_EQ(entry.value("name").toString(), QStringLiteral("The crossing"));
  EXPECT_TRUE(entry.value("thumbnail").toString().isEmpty());
  EXPECT_EQ(entry.value("player_ids").toList().size(), 2);
  ASSERT_TRUE(QFile::remove(dir.filePath(QStringLiteral("map_rivers.json"))));
  catalog.load_player_maps_async(dir.path());
  EXPECT_TRUE(catalog.maps().isEmpty());
  loop.exec();
  EXPECT_FALSE(catalog.isLoading());
  EXPECT_TRUE(catalog.maps().isEmpty());
}
