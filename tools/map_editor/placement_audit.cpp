#include "placement_audit.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineF>

#include <algorithm>
#include <limits>

#include "element_ops.h"
#include "map_data.h"

namespace MapEditor::PlacementAudit {

namespace {

// The script places a finding on the object's authored position; anything
// further than this is a different element.
constexpr double k_element_reach = 4.0;

auto distance_to_polyline(const QVector<QPointF>& line, const QPointF& at) -> double {
  double best = std::numeric_limits<double>::max();
  for (qsizetype i = 0; i + 1 < line.size(); ++i) {
    const QPointF along = line[i + 1] - line[i];
    const double length2 = QPointF::dotProduct(along, along);
    const double t =
        length2 > 0.0
            ? std::clamp(QPointF::dotProduct(at - line[i], along) / length2, 0.0, 1.0)
            : 0.0;
    best = std::min(best, QLineF(at, line[i] + along * t).length());
  }
  return best;
}

auto point_element(const MapData& map,
                   ElementKind kind,
                   const QPointF& at) -> ElementRef {
  ElementRef best;
  double best_distance = k_element_reach;
  const int kind_index = static_cast<int>(kind);
  for (int i = 0; i < ElementOps::count(map, kind_index); ++i) {
    const auto position =
        ElementOps::position(ElementOps::snapshot(map, kind_index, i));
    if (!position.has_value()) {
      continue;
    }
    const double distance = QLineF(at, *position).length();
    if (distance <= best_distance) {
      best_distance = distance;
      best = {kind_index, i};
    }
  }
  return best;
}

auto line_element(const MapData& map,
                  const QString& type,
                  const QPointF& at) -> ElementRef {
  ElementRef best;
  double best_distance = k_element_reach;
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

auto element_for(const MapData& map,
                 const QString& object,
                 const QString& type,
                 const QPointF& at) -> ElementRef {
  if (object.startsWith(QLatin1String("roads["))) {
    return line_element(map, QStringLiteral("road"), at);
  }
  if (type == QLatin1String("wall_segment")) {
    return line_element(map, QStringLiteral("wall"), at);
  }
  if (object.startsWith(QLatin1String("structures["))) {
    return point_element(map, ElementKind::Structure, at);
  }
  if (object.startsWith(QLatin1String("spawns["))) {
    return point_element(map, ElementKind::TroopSpawn, at);
  }
  return point_element(map, ElementKind::WorldProp, at);
}

} // namespace

auto script_path(const QString& repository_root) -> QString {
  if (repository_root.isEmpty()) {
    return {};
  }
  const QString path =
      QDir(repository_root)
          .filePath(QStringLiteral("scripts/fix-map-prop-overlaps.py"));
  return QFileInfo::exists(path) ? path : QString();
}

auto build_arguments(const Invocation& invocation) -> QStringList {
  QStringList arguments = {invocation.script,
                           QStringLiteral("--check"),
                           QStringLiteral("--quiet"),
                           QStringLiteral("--json"),
                           invocation.findings_path,
                           QStringLiteral("--surface-cache"),
                           invocation.cache_dir};
  if (!invocation.terrain_probe.isEmpty()) {
    arguments << QStringLiteral("--terrain-probe") << invocation.terrain_probe;
  }
  arguments << invocation.map_path;
  return arguments;
}

auto parse_findings(const QByteArray& json,
                    const MapData& map,
                    QString* error) -> std::optional<QVector<BattlefieldProblem>> {
  QJsonParseError parse_error{};
  const QJsonDocument document = QJsonDocument::fromJson(json, &parse_error);
  if (!document.isArray()) {
    if (error != nullptr) {
      *error = QStringLiteral("The placement audit wrote no findings list: %1")
                   .arg(parse_error.errorString());
    }
    return std::nullopt;
  }

  QVector<BattlefieldProblem> problems;
  for (const auto value : document.array()) {
    const QJsonObject finding = value.toObject();
    const QPointF at(finding.value(QStringLiteral("x")).toDouble(),
                     finding.value(QStringLiteral("z")).toDouble());
    problems.append({ProblemSeverity::Warning,
                     QStringLiteral("placement.%1")
                         .arg(finding.value(QStringLiteral("category")).toString()),
                     finding.value(QStringLiteral("message")).toString(),
                     at,
                     element_for(map,
                                 finding.value(QStringLiteral("object")).toString(),
                                 finding.value(QStringLiteral("type")).toString(),
                                 at)});
  }
  return problems;
}

} // namespace MapEditor::PlacementAudit
