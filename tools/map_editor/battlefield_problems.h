#pragma once

#include <QPointF>
#include <QString>
#include <QVector>

#include <cstdint>
#include <optional>

#include "element_ops.h"

namespace MapEditor {

class MapData;
class MissionData;

// The Battlefield workspace's Problems (#1646): what is wrong with the map in
// memory, each problem tied to a place and, where there is one, the element to
// select. Nothing here is a rule of its own where the game or the CLI already
// has one:
//  - load.*    the game's MapLoader refuses the document;
//  - roads.*, rivers.*, hills.*, lakes.*  Game::Map::audit_terrain_topology,
//              the rule `map_cli audit` and the map tests apply;
//  - spawns.unknown_type  the loader's own type rule (a historical commander
//              id or try_parse_spawn_type), which skips anything else;
//  - players.too_few  the skirmish seats a side per owning player, as
//              Playtest does;
//  - bounds.*  an element placed outside the grid;
//  - mission.* MissionData::validate, as the Mission panel runs it.
enum class ProblemSeverity : std::uint8_t {
  Error,
  Warning,
  Info,
};

struct BattlefieldProblem {
  ProblemSeverity severity = ProblemSeverity::Warning;
  QString check_id;
  QString message;
  // In the document's own coordinates, as the canvas centres on them.
  std::optional<QPointF> at;
  ElementRef element;

  friend auto operator==(const BattlefieldProblem& lhs,
                         const BattlefieldProblem& rhs) -> bool {
    return lhs.severity == rhs.severity && lhs.check_id == rhs.check_id &&
           lhs.message == rhs.message && lhs.at == rhs.at && lhs.element == rhs.element;
  }
};

[[nodiscard]] auto severity_name(ProblemSeverity severity) -> QString;

// Every problem in `map` (and `mission`, when one is linked), errors first.
[[nodiscard]] auto collect_battlefield_problems(const MapData& map,
                                                const MissionData* mission = nullptr)
    -> QVector<BattlefieldProblem>;

} // namespace MapEditor
