#pragma once

#include <QMainWindow>
#include <QString>

namespace Game::Session {
class SessionContext;
}

class ArenaViewport;
class TerrainPanel;
class UnitPanel;
class BuildingPanel;
class PropPanel;
class QLabel;

class ArenaWindow : public QMainWindow {
  Q_OBJECT

public:
  explicit ArenaWindow(Game::Session::SessionContext& session,
                       QWidget* parent = nullptr);
  [[nodiscard]] auto viewport() const noexcept -> ArenaViewport* { return m_viewport; }

private:
  void set_status(const QString& text, const QString& status = {});

  ArenaViewport* m_viewport = nullptr;
  TerrainPanel* m_terrain_panel = nullptr;
  UnitPanel* m_unit_panel = nullptr;
  BuildingPanel* m_building_panel = nullptr;
  PropPanel* m_prop_panel = nullptr;
  QLabel* m_status_label = nullptr;
};
