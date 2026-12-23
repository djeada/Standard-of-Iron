#pragma once

#include <QVector3D>

#include <cstdint>
#include <functional>
#include <optional>
#include <unordered_map>

#include "game/core/event_manager.h"

class MinimapManager;

namespace Engine::Core {
class World;
}

namespace Game::Session {
class SessionContext;
}

namespace App::ViewModels {
class MinimapViewModel;
}

namespace App::World {

class TroopsUnderAttackAlarm {
public:
  static constexpr float k_cell_metres = 24.0F;
  static constexpr double k_quiet_seconds = 20.0;
  static constexpr double k_cooldown_seconds = 30.0;

  [[nodiscard]] auto note_hit(float world_x, float world_z, double now_seconds) -> bool;
  void reset();

private:
  std::unordered_map<std::int64_t, double> m_last_hit_by_cell;
  double m_last_alarm_seconds = -1.0e9;
};

// The commander's death ends many missions, and in the army view nothing on the
// field says the one soldier who matters is the one being cut down.
class CommanderDangerAlarm {
public:
  enum class Level : std::uint8_t {
    None,
    Attacked,
    Wounded,
    Dying
  };

  static constexpr double k_repeat_seconds = 20.0;
  static constexpr float k_wounded_fraction = 0.5F;
  static constexpr float k_dying_fraction = 0.25F;

  // What to say about this blow, or None. A worse state is said at once; the
  // same one again only after a while. A commander in hand is not told they are
  // being attacked, only that they are badly hurt.
  [[nodiscard]] auto
  note_hit(float health_fraction, bool in_hand, double now_seconds) -> Level;
  void reset();

private:
  Level m_said = Level::None;
  double m_said_at = -1.0e9;
};

struct MinimapEventSources {
  MinimapManager* manager = nullptr;
  App::ViewModels::MinimapViewModel* view_model = nullptr;
  Engine::Core::World* world = nullptr;
  Game::Session::SessionContext* session = nullptr;
  const int* local_owner_id = nullptr;
  // Where the mission sends the player next, if it names a place.
  std::function<std::optional<QVector3D>()> objective;
};

class MinimapEvents {
public:
  explicit MinimapEvents(const MinimapEventSources& sources);

  void note_combat_hit(const Engine::Core::CombatHitEvent& event);

  void publish_overlays(float dt);

  void reset();

private:
  void note_unit_died(const Engine::Core::UnitDiedEvent& event);
  void note_shrine_stirred(const Engine::Core::UndeadZoneAwakenedEvent& event);
  void note_barrack_captured(const Engine::Core::BarrackCapturedEvent& event);
  [[nodiscard]] auto minimap_ready() const -> bool;
  void publish_landmarks();
  void publish_objective();

  void sound_troops_under_attack(const Engine::Core::CombatHitEvent& event,
                                 float world_x,
                                 float world_z);
  void warn_if_commander(const Engine::Core::CombatHitEvent& event,
                         float world_x,
                         float world_z);
  [[nodiscard]] auto beside_the_commander_in_hand(float world_x,
                                                  float world_z) const -> bool;
  [[nodiscard]] auto
  attacked_by_an_enemy(const Engine::Core::CombatHitEvent& event) const -> bool;

  MinimapEventSources m_sources;
  float m_landmark_poll_accumulator = 0.0F;
  double m_elapsed_seconds = 0.0;
  TroopsUnderAttackAlarm m_troops_alarm;
  CommanderDangerAlarm m_commander_alarm;
  Engine::Core::ScopedEventSubscription<Engine::Core::UnitDiedEvent>
      m_unit_died_subscription;
  Engine::Core::ScopedEventSubscription<Engine::Core::UndeadZoneAwakenedEvent>
      m_undead_zone_awakened_subscription;
  Engine::Core::ScopedEventSubscription<Engine::Core::BarrackCapturedEvent>
      m_barrack_captured_subscription;
};

} // namespace App::World
