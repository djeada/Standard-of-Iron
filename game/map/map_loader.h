#pragma once

#include <QByteArray>
#include <QString>

#include "map_definition.h"

namespace Game::Map {

class MapLoader {
public:
  static auto load_from_json_file(const QString& path,
                                  MapDefinition& out_map,
                                  QString* out_error = nullptr) -> bool;
  // The same, from a map document already in memory - an editor's unsaved
  // map - so tools check exactly what the game would load.
  static auto load_from_json_bytes(const QByteArray& data,
                                   MapDefinition& out_map,
                                   QString* out_error = nullptr) -> bool;
};

} // namespace Game::Map
