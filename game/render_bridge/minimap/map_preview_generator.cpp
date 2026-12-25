#include "map_preview_generator.h"

#include <QColor>
#include <QCoreApplication>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QPen>
#include <QRegularExpression>
#include <QStringList>
#include <QVariantMap>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <unordered_set>
#include <variant>
#include <vector>

#include "../../map/base_options.h"
#include "../../map/map_loader.h"
#include "../../util/compass.h"
#include "minimap_generator.h"
#include "minimap_marks.h"
#include "minimap_palette.h"
#include "minimap_projection.h"
#include "minimap_utils.h"

namespace Game::Map::Minimap {

namespace {

// The start of a side is what the preview is for, so its mark is larger than in play.
constexpr float k_seat_size = 1.4F;
constexpr float CENTRE_BAND = 0.36F;

// Where a base lies as seen from the middle of the map.
auto bearing_name(const QVector3D& place, const MapDefinition& map) -> QString {
  static constexpr Game::Util::CompassNames k_names{
      QT_TRANSLATE_NOOP("MapBases", "East"),
      QT_TRANSLATE_NOOP("MapBases", "North-East"),
      QT_TRANSLATE_NOOP("MapBases", "North"),
      QT_TRANSLATE_NOOP("MapBases", "North-West"),
      QT_TRANSLATE_NOOP("MapBases", "West"),
      QT_TRANSLATE_NOOP("MapBases", "South-West"),
      QT_TRANSLATE_NOOP("MapBases", "South"),
      QT_TRANSLATE_NOOP("MapBases", "South-East")};
  const float half_map = 0.5F * map.grid.tile_size *
                         static_cast<float>(std::min(map.grid.width, map.grid.height));
  const bool central = std::hypot(place.x(), place.z()) < CENTRE_BAND * half_map;
  return QCoreApplication::translate(
      "MapBases",
      central ? QT_TRANSLATE_NOOP("MapBases", "Centre")
              : Game::Util::compass_name(k_names, place.x(), place.z()));
}

auto place_name_from_key(const QString& key) -> QString {
  static const QRegularExpression slot_key(QStringLiteral("^p\\d+_barracks$"));
  static const QRegularExpression index_key(QStringLiteral("^structure_\\d+$"));
  if (key.isEmpty() || slot_key.match(key).hasMatch() ||
      index_key.match(key).hasMatch()) {
    return {};
  }

  static const QString suffix = QStringLiteral("_barracks");
  QString trimmed = key;
  if (trimmed.endsWith(suffix)) {
    trimmed.chop(suffix.size());
  }
  const QStringList words = trimmed.split('_', Qt::SkipEmptyParts);
  QStringList titled;
  titled.reserve(words.size());
  for (const QString& word : words) {
    titled.append(word.left(1).toUpper() + word.mid(1));
  }
  return titled.join(' ');
}

} // namespace

namespace {

auto preview_config() -> MinimapGenerator::Config {
  MinimapGenerator::Config config;
  config.pixels_per_tile = 4.0F;
  config.supersampling = 1;
  return config;
}

struct CachedMap {
  QString path;
  qint64 size = -1;
  QDateTime modified;
  std::shared_ptr<const MapDefinition> definition;
  QImage terrain;
};

constexpr std::size_t k_cached_maps = 16;

auto cache_mutex() -> std::mutex& {
  static std::mutex mutex;
  return mutex;
}

auto cached_maps() -> std::vector<CachedMap>& {
  static std::vector<CachedMap> maps;
  return maps;
}

class ScopedMinimapYaw {
public:
  explicit ScopedMinimapYaw(float yaw_deg)
      : m_previous(MinimapOrientation::instance().yaw_degrees()) {
    MinimapOrientation::instance().set_yaw_degrees(yaw_deg);
  }
  ~ScopedMinimapYaw() { MinimapOrientation::instance().set_yaw_degrees(m_previous); }
  ScopedMinimapYaw(const ScopedMinimapYaw&) = delete;
  auto operator=(const ScopedMinimapYaw&) -> ScopedMinimapYaw& = delete;
  ScopedMinimapYaw(ScopedMinimapYaw&&) = delete;
  auto operator=(ScopedMinimapYaw&&) -> ScopedMinimapYaw& = delete;

private:
  float m_previous;
};

auto acquire_cached_map(const QString& map_path,
                        MinimapGenerator* terrain_painter) -> CachedMap {
  const QFileInfo info(map_path);
  const qint64 size = info.exists() ? info.size() : -1;
  const QDateTime modified = info.exists() ? info.lastModified() : QDateTime();

  std::lock_guard<std::mutex> const lock(cache_mutex());
  auto& maps = cached_maps();
  auto found = std::find_if(maps.begin(), maps.end(), [&](const CachedMap& entry) {
    return entry.path == map_path;
  });
  if (found != maps.end() && (found->size != size || found->modified != modified ||
                              found->definition == nullptr)) {
    maps.erase(found);
    found = maps.end();
  }
  if (found == maps.end()) {
    auto definition = std::make_shared<MapDefinition>();
    QString error;
    if (!MapLoader::load_from_json_file(map_path, *definition, &error)) {
      return {};
    }
    if (maps.size() >= k_cached_maps) {
      maps.erase(maps.begin());
    }
    maps.push_back(CachedMap{.path = map_path,
                             .size = size,
                             .modified = modified,
                             .definition = std::move(definition),
                             .terrain = {}});
    found = std::prev(maps.end());
  } else if (std::next(found) != maps.end()) {
    std::rotate(found, std::next(found), maps.end());
    found = std::prev(maps.end());
  }

  if (terrain_painter != nullptr && found->terrain.isNull()) {
    const ScopedMinimapYaw yaw(found->definition->camera.yaw_deg);
    found->terrain = terrain_painter->generate(*found->definition);
  }
  return *found;
}

} // namespace

MapPreviewGenerator::MapPreviewGenerator()
    : m_minimap_generator(std::make_unique<MinimapGenerator>(preview_config())) {
}

MapPreviewGenerator::~MapPreviewGenerator() = default;

auto MapPreviewGenerator::generate_preview(
    const QString& map_path, const QVariantList& player_configs) -> QImage {

  const CachedMap cached = acquire_cached_map(map_path, m_minimap_generator.get());
  if (cached.definition == nullptr || cached.terrain.isNull()) {
    QImage error_image(200, 200, QImage::Format_ARGB32);
    error_image.fill(QColor(40, 40, 40));
    return error_image;
  }
  const MapDefinition& map_def = *cached.definition;
  const ScopedMinimapYaw yaw(map_def.camera.yaw_deg);

  QImage preview = cached.terrain;

  std::vector<PlayerConfig> parsed_configs = parse_player_configs(player_configs);
  draw_player_bases(preview, map_def, parsed_configs);

  return preview;
}

void MapPreviewGenerator::clear_cache() {
  std::lock_guard<std::mutex> const lock(cache_mutex());
  cached_maps().clear();
}

auto MapPreviewGenerator::parse_player_configs(const QVariantList& configs) const
    -> std::vector<PlayerConfig> {
  std::vector<PlayerConfig> result;

  for (const QVariant& var : configs) {
    if (!var.canConvert<QVariantMap>()) {
      continue;
    }

    QVariantMap config = var.toMap();
    PlayerConfig player_config;

    if (config.contains("player_id")) {
      player_config.player_id = config["player_id"].toInt();
    }

    if (config.contains("colorHex")) {
      QString color_hex = config["colorHex"].toString();
      player_config.color = QColor(color_hex);
    }

    player_config.base_key = config.value("baseKey").toString();

    if (player_config.player_id > 0 && player_config.color.isValid()) {
      result.push_back(player_config);
    }
  }

  return result;
}

void MapPreviewGenerator::draw_player_bases(
    QImage& image,
    const MapDefinition& map_def,
    const std::vector<PlayerConfig>& player_configs) {

  if (player_configs.empty()) {
    return;
  }

  if (map_def.grid.width <= 0 || image.width() <= 0) {
    return;
  }

  QPainter painter(&image);
  painter.setRenderHint(QPainter::Antialiasing, true);

  const MinimapProjection projection(map_def.grid, image.size());

  std::unordered_map<QString, QColor> color_by_base_key;
  std::unordered_map<int, QColor> color_by_authored_owner;
  bool any_base_seated = false;
  for (const auto& config : player_configs) {
    if (!config.color.isValid()) {
      continue;
    }
    if (config.base_key.isEmpty()) {
      color_by_authored_owner.emplace(config.player_id, config.color);
      continue;
    }
    any_base_seated = true;
    color_by_base_key.emplace(config.base_key, config.color);
  }

  struct Seat {
    QPointF place;
    QColor color;
  };
  std::vector<QPointF> free_bases;
  std::vector<Seat> seats;
  std::unordered_set<std::size_t> base_structures;
  std::unordered_set<int> owners_with_base;

  for (const auto& option : collect_base_options(map_def)) {
    base_structures.insert(option.structure_index);
    const auto [px, py] =
        projection.to_pixel(option.position.x(), option.position.z());
    const QPointF place(px, py);

    const auto seated = color_by_base_key.find(option.key);
    const auto authored = any_base_seated
                              ? color_by_authored_owner.end()
                              : color_by_authored_owner.find(option.default_player_id);
    if (seated != color_by_base_key.end()) {
      seats.push_back({place, seated->second});
    } else if (authored != color_by_authored_owner.end()) {
      seats.push_back({place, authored->second});
      owners_with_base.insert(option.default_player_id);
    } else {
      free_bases.push_back(place);
    }
  }

  // A side without a base is marked at its first building.
  for (std::size_t index = 0; index < map_def.structures.size(); ++index) {
    const auto& structure = map_def.structures[index];
    const auto* point = std::get_if<PointStructureGeometry>(&structure.geometry);
    const auto color = color_by_authored_owner.find(structure.player_id);
    if (point == nullptr || color == color_by_authored_owner.end() ||
        base_structures.contains(index) ||
        !owners_with_base.insert(structure.player_id).second) {
      continue;
    }
    const auto [px, py] = projection.to_pixel(point->position.x(), point->position.z());
    seats.push_back({QPointF(px, py), color->second});
  }

  // The bases that are taken lie over the free ones.
  const float unit = stroke_unit(image.width());
  for (const QPointF& place : free_bases) {
    draw_place(painter, place, unit, MarkSide::Neutral, Palette::NEUTRAL);
  }
  for (const Seat& seat : seats) {
    draw_place(painter,
               seat.place,
               unit * k_seat_size,
               MarkSide::Own,
               Pigment{static_cast<float>(seat.color.red()),
                       static_cast<float>(seat.color.green()),
                       static_cast<float>(seat.color.blue())});
  }
}

auto MapPreviewGenerator::base_markers(const QString& map_path) -> QVariantList {
  QVariantList markers;

  const CachedMap cached = acquire_cached_map(map_path, nullptr);
  if (cached.definition == nullptr) {
    return markers;
  }
  const MapDefinition& map_def = *cached.definition;
  if (map_def.grid.width <= 0 || map_def.grid.height <= 0) {
    return markers;
  }

  const ScopedMinimapYaw yaw(map_def.camera.yaw_deg);

  const auto [world_width, world_height] = rotated_world_bounds(
      static_cast<float>(map_def.grid.width) * map_def.grid.tile_size,
      static_cast<float>(map_def.grid.height) * map_def.grid.tile_size);

  QHash<QString, int> name_uses;
  const std::vector<BaseOption> options = collect_base_options(map_def);
  markers.reserve(static_cast<qsizetype>(options.size()));

  for (const auto& option : options) {
    const auto [nx, ny] = Minimap::world_to_pixel(option.position.x(),
                                                  option.position.z(),
                                                  world_width,
                                                  world_height,
                                                  1.0F,
                                                  1.0F);

    QString name = place_name_from_key(option.key);
    if (name.isEmpty()) {
      name = bearing_name(option.position, map_def);
    }
    const int uses = ++name_uses[name];
    if (uses > 1) {
      name = QStringLiteral("%1 %2").arg(name).arg(uses);
    }

    QVariantMap marker;
    marker["key"] = option.key;
    marker["name"] = name;
    marker["defaultPlayerId"] = option.default_player_id;
    marker["maxPopulation"] = option.max_population;
    marker["previewX"] = std::clamp(nx, 0.0F, 1.0F);
    marker["previewY"] = std::clamp(ny, 0.0F, 1.0F);
    markers.append(marker);
  }

  return markers;
}

} // namespace Game::Map::Minimap
