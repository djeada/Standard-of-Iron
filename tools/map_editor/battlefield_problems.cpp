#include "battlefield_problems.h"

#include <QJsonDocument>
#include <QLineF>

#include <algorithm>
#include <cmath>
#include <limits>

#include "game/units/commander_catalog.h"
#include "game/units/spawn_type.h"
#include "map_data.h"
#include "mission_data.h"
#include "playtest_launcher.h"
#include "road_network.h"

namespace MapEditor {

namespace {

// A terrain finding sits on a road or river end; the element is the one
// whose line passes within this many cells of it.
constexpr double k_finding_reach_cells = 3.0;

auto severity_for(const QString& check_id) -> ProblemSeverity {
  // Things the game refuses or silently drops are errors; the realism rules
  // the map tests enforce on the shipped maps are warnings while authoring.
  if (check_id.startsWith(QLatin1String("load.")) ||
      check_id == QLatin1String("spawns.unknown_type") ||
      check_id.startsWith(QLatin1String("bounds.")) ||
      check_id.startsWith(QLatin1String("mission."))) {
    return ProblemSeverity::Error;
  }
  if (check_id == QLatin1String("players.too_few")) {
    return ProblemSeverity::Info;
  }
  return ProblemSeverity::Warning;
}

auto make_problem(const QString& check_id,
                  const QString& message,
                  std::optional<QPointF> at = std::nullopt,
                  ElementRef element = {}) -> BattlefieldProblem {
  return {severity_for(check_id), check_id, message, at, element};
}

auto line_type_for(const QString& check_id) -> QString {
  if (check_id.startsWith(QLatin1String("roads."))) {
    return QStringLiteral("road");
  }
  if (check_id.startsWith(QLatin1String("rivers."))) {
    return QStringLiteral("river");
  }
  return {};
}

auto distance_to_polyline(const QVector<QPointF>& line, const QPointF& at) -> double {
  double best = std::numeric_limits<double>::max();
  for (qsizetype i = 0; i + 1 < line.size(); ++i) {
    const QPointF a = line[i];
    const QPointF b = line[i + 1];
    const QPointF ab = b - a;
    const double length2 = QPointF::dotProduct(ab, ab);
    const double t =
        length2 > 0.0 ? std::clamp(QPointF::dotProduct(at - a, ab) / length2, 0.0, 1.0)
                      : 0.0;
    best = std::min(best, QLineF(at, a + ab * t).length());
  }
  if (line.size() == 1) {
    best = QLineF(at, line.first()).length();
  }
  return best;
}

auto element_near(const MapData& map,
                  const QString& type,
                  const QPointF& at) -> ElementRef {
  if (type.isEmpty()) {
    return {};
  }
  const double reach =
      map.uses_world_coordinates()
          ? k_finding_reach_cells * std::max(0.0001F, map.grid().tile_size)
          : k_finding_reach_cells;
  ElementRef best;
  double best_distance = reach;
  const auto& lines = map.linear_elements();
  for (qsizetype i = 0; i < lines.size(); ++i) {
    if (lines[i].type.compare(type, Qt::CaseInsensitive) != 0) {
      continue;
    }
    const double distance = distance_to_polyline(linear_polyline(lines[i]), at);
    if (distance <= best_distance) {
      best_distance = distance;
      best = {static_cast<int>(ElementKind::Linear), static_cast<int>(i)};
    }
  }
  return best;
}

struct Bounds {
  double min_x;
  double min_z;
  double max_x;
  double max_z;

  [[nodiscard]] auto contains(double x, double z) const -> bool {
    return x >= min_x && x <= max_x && z >= min_z && z <= max_z;
  }
};

auto bounds_of(const MapData& map) -> Bounds {
  const GridSettings& grid = map.grid();
  if (map.uses_world_coordinates()) {
    const double half_w = grid.width * static_cast<double>(grid.tile_size) * 0.5;
    const double half_h = grid.height * static_cast<double>(grid.tile_size) * 0.5;
    return {-half_w, -half_h, half_w, half_h};
  }
  return {-0.5, -0.5, grid.width - 0.5, grid.height - 0.5};
}

template <typename Element>
auto label_of(const Element& element) -> QString {
  if constexpr (requires { element.type; }) {
    return element.type;
  } else {
    return element.id;
  }
}

template <typename Element>
void check_bounds(const QVector<Element>& elements,
                  ElementKind kind,
                  const QString& noun,
                  const Bounds& bounds,
                  QVector<BattlefieldProblem>& out) {
  for (qsizetype i = 0; i < elements.size(); ++i) {
    const auto& element = elements[i];
    if (bounds.contains(element.x, element.z)) {
      continue;
    }
    out.append(make_problem(
        QStringLiteral("bounds.outside"),
        QStringLiteral(
            "%1 \"%2\" is outside the map at %3, %4; the game cannot reach it.")
            .arg(noun, label_of(element))
            .arg(element.x, 0, 'f', 1)
            .arg(element.z, 0, 'f', 1),
        QPointF(std::clamp<double>(element.x, bounds.min_x, bounds.max_x),
                std::clamp<double>(element.z, bounds.min_z, bounds.max_z)),
        {static_cast<int>(kind), static_cast<int>(i)}));
  }
}

auto game_knows_troop(const QString& type) -> bool {
  if (Game::Units::historical_commander_definition(
          type.trimmed().toLower().toStdString()) != nullptr) {
    return true;
  }
  Game::Units::SpawnType parsed{};
  return Game::Units::try_parse_spawn_type(type, parsed);
}

} // namespace

auto severity_name(ProblemSeverity severity) -> QString {
  switch (severity) {
  case ProblemSeverity::Error:
    return QStringLiteral("Error");
  case ProblemSeverity::Info:
    return QStringLiteral("Info");
  case ProblemSeverity::Warning:
    break;
  }
  return QStringLiteral("Warning");
}

auto collect_battlefield_problems(const MapData& map, const MissionData* mission)
    -> QVector<BattlefieldProblem> {
  QVector<BattlefieldProblem> problems;

  const TerrainCheckReport terrain = check_terrain_topology(map);
  if (!terrain.loaded) {
    problems.append(make_problem(
        QStringLiteral("load.refused"),
        QStringLiteral("The game would refuse this map: %1").arg(terrain.load_error)));
  }
  for (const TerrainCheckFinding& finding : terrain.findings) {
    problems.append(
        make_problem(finding.check_id,
                     finding.text,
                     finding.at,
                     element_near(map, line_type_for(finding.check_id), finding.at)));
  }

  const auto& spawns = map.troop_spawns();
  for (qsizetype i = 0; i < spawns.size(); ++i) {
    if (game_knows_troop(spawns[i].type)) {
      continue;
    }
    problems.append(make_problem(
        QStringLiteral("spawns.unknown_type"),
        QStringLiteral("The game does not know the troop type \"%1\" and skips this "
                       "spawn.")
            .arg(spawns[i].type),
        QPointF(spawns[i].x, spawns[i].z),
        {static_cast<int>(ElementKind::TroopSpawn), static_cast<int>(i)}));
  }

  const Bounds bounds = bounds_of(map);
  check_bounds(
      spawns, ElementKind::TroopSpawn, QStringLiteral("Troops"), bounds, problems);
  check_bounds(map.structures(),
               ElementKind::Structure,
               QStringLiteral("Building"),
               bounds,
               problems);
  check_bounds(map.world_props(),
               ElementKind::WorldProp,
               QStringLiteral("Prop"),
               bounds,
               problems);
  check_bounds(map.terrain_elements(),
               ElementKind::Terrain,
               QStringLiteral("Terrain"),
               bounds,
               problems);
  check_bounds(
      map.forests(), ElementKind::Forest, QStringLiteral("Forest"), bounds, problems);

  if (mission != nullptr) {
    for (const QString& error : mission->validate()) {
      problems.append(make_problem(QStringLiteral("mission.invalid"), error));
    }
  } else {
    const int sides = static_cast<int>(
        Playtest::player_slots(QJsonDocument::fromJson(map.to_json_bytes()).object())
            .size());
    if (sides < 2) {
      problems.append(make_problem(
          QStringLiteral("players.too_few"),
          QStringLiteral("%1 player%2 own troops or buildings; a skirmish on this map "
                         "needs at least two sides.")
              .arg(sides)
              .arg(sides == 1 ? QString() : QStringLiteral("s"))));
    }
  }

  std::stable_sort(problems.begin(),
                   problems.end(),
                   [](const BattlefieldProblem& a, const BattlefieldProblem& b) {
                     return static_cast<int>(a.severity) < static_cast<int>(b.severity);
                   });
  return problems;
}

} // namespace MapEditor
