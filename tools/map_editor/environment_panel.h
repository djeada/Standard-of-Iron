#pragma once

class QWidget;

namespace MapEditor {

class MapData;

[[nodiscard]] auto create_environment_panel(MapData* map_data,
                                            QWidget* parent) -> QWidget*;

} // namespace MapEditor
