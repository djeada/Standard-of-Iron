#pragma once

#include <QJsonArray>

#include <cstdint>
#include <map>
#include <utility>

#include "core/entity_id.h"

namespace Engine::Core {
class World;
}

namespace Game::Systems {

enum class ResearchTopic : std::uint8_t {
  Housing,
  Masonry
};

// Knowledge belongs to the player. Losing the scholar pauses a project, and a
// replacement can resume it without spending the time already invested.
class BuildingResearch {
public:
  static constexpr int k_upgraded_home_civilians = 9;
  static constexpr int k_masonry_health_percent = 25;
  static constexpr float k_study_seconds = 30.0F;

  struct Project {
    Engine::Core::EntityID philosopher = Engine::Core::NULL_ENTITY;
    float elapsed = 0.0F;

    [[nodiscard]] auto completed() const -> bool { return elapsed >= k_study_seconds; }
    [[nodiscard]] auto active() const -> bool {
      return philosopher != Engine::Core::NULL_ENTITY;
    }
  };

  [[nodiscard]] auto project(int owner, ResearchTopic topic) const -> Project;
  [[nodiscard]] auto busy(Engine::Core::EntityID philosopher) const -> bool;
  [[nodiscard]] auto can_start(const Engine::Core::World& world,
                               int owner,
                               Engine::Core::EntityID philosopher,
                               ResearchTopic topic) const -> bool;
  auto start(const Engine::Core::World& world,
             int owner,
             Engine::Core::EntityID philosopher,
             ResearchTopic topic) -> bool;

  void update(Engine::Core::World& world, float seconds, bool check_new_buildings);
  [[nodiscard]] auto serialize() const -> QJsonArray;
  void restore(const QJsonArray& projects);

private:
  void apply_upgrades(Engine::Core::World& world) const;
  std::map<std::pair<int, ResearchTopic>, Project> m_projects;
};

} // namespace Game::Systems
