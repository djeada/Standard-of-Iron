#pragma once

#include <QString>

namespace MapEditor {

class MapData;

namespace PlayerExport {

// Build a new copy. The source path, dirty flag, undo stack and unknown
// fields of an in-progress map are independent of its playable exports.
[[nodiscard]] auto write(const MapData& map,
                         const QString& name,
                         const QString& directory,
                         bool replace,
                         QString& error) -> bool;

[[nodiscard]] auto destination(const QString& directory,
                               const QString& name) -> QString;

} // namespace PlayerExport
} // namespace MapEditor
