#pragma once

#include <QObject>
#include <QString>
#include <QVector3D>

#include <memory>
#include <vector>

#include "game/systems/nation_id.h"
#include "game/systems/wall_plan_service.h"

namespace Engine::Core {
class World;
} // namespace Engine::Core

namespace App::Economy {

struct PreviewOwner {
  int owner_id = 0;
  Game::Systems::NationID nation_id{Game::Systems::NationID::RomanRepublic};
};

class ConstructionPreview : public QObject {
  Q_OBJECT

public:
  explicit ConstructionPreview(Engine::Core::World* world, QObject* parent = nullptr);

  void clear_entities();
  void show_structure(const QString& item_type,
                      const QVector3D& world_position,
                      float rotation_y,
                      const PreviewOwner& owner);
  void show_wall_plan(const std::vector<Game::Systems::PlannedWallSegment>& segments,
                      bool gate,
                      const PreviewOwner& owner,
                      bool ladder = false,
                      bool tower = false,
                      std::span<const Engine::Core::EntityID> replaced = {});

  void set_active(bool active);
  void set_valid(bool valid);
  void set_ruling(bool valid, const QString& reason);
  void set_summary(int segment_count,
                   int valid_segment_count,
                   int total_cost,
                   const QString& replacement = {});
  void clear_summary() { set_summary(0, 0, 0); }

  [[nodiscard]] auto active() const -> bool { return m_active; }
  [[nodiscard]] auto valid() const -> bool { return m_valid; }
  [[nodiscard]] auto reason() const -> const QString& { return m_reason; }
  [[nodiscard]] auto segment_count() const -> int { return m_segment_count; }
  [[nodiscard]] auto valid_segment_count() const -> int {
    return m_valid_segment_count;
  }
  [[nodiscard]] auto replacement() const -> const QString& { return m_replacement; }
  [[nodiscard]] auto total_cost() const -> int { return m_total_cost; }
  [[nodiscard]] auto render_world() const -> std::shared_ptr<Engine::Core::World> {
    return m_render_world;
  }

signals:
  void active_changed();
  void valid_changed();
  void reason_changed();
  void summary_changed();

private:
  void set_reason(const QString& reason);

  Engine::Core::World* m_world;
  std::shared_ptr<Engine::Core::World> m_render_world;
  bool m_active = false;
  bool m_valid = false;
  QString m_reason;
  int m_segment_count = 0;
  int m_valid_segment_count = 0;
  int m_total_cost = 0;
  QString m_replacement;
};

} // namespace App::Economy
