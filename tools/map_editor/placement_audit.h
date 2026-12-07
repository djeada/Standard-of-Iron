#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QVector>

#include <optional>

#include "battlefield_problems.h"

namespace MapEditor {

class MapData;

// The placement audit of scripts/fix-map-prop-overlaps.py, run on the document
// being edited. The script stays the only statement of the rules: the editor
// runs it and reads back its --json findings.
namespace PlacementAudit {

struct Invocation {
  QString script;
  QString map_path;
  QString findings_path;
  QString cache_dir;
  // Empty leaves the script to look for one under the build directories.
  QString terrain_probe;
};

[[nodiscard]] auto script_path(const QString& repository_root) -> QString;
[[nodiscard]] auto build_arguments(const Invocation& invocation) -> QStringList;

// Each finding as a problem placed on the map and tied to the element of `map`
// nearest to it. Empty with `error` set when `json` is not a findings list.
[[nodiscard]] auto
parse_findings(const QByteArray& json,
               const MapData& map,
               QString* error = nullptr) -> std::optional<QVector<BattlefieldProblem>>;

} // namespace PlacementAudit
} // namespace MapEditor
