#pragma once

#include <QVector3D>

#include <atomic>
#include <cstdint>
#include <optional>

namespace App::Core {

struct CommanderFinalePose {
  QVector3D eye{};
  QVector3D target{};
};

class CommanderFinale {
public:
  enum class Kind : std::uint8_t {
    None,

    Fallen,

    Victory,

    Defeat
  };

  static constexpr float k_duration_seconds = 3.4F;

  static constexpr float k_time_scale = 0.35F;

  // When it is not over with his fall, the shot goes on for so long.
  static constexpr float k_aftermath_seconds = 9.0F;

  // The frame clock owns this curve, independent of the slowed simulation.
  [[nodiscard]] static auto fallen_time_scale(float progress) -> float;
  [[nodiscard]] auto time_scale() const -> float;

  // The shot is laid out in his own metres: `scale` is how large he is drawn.
  void begin(Kind kind,
             const QVector3D& ground,
             float scale,
             const QVector3D& eye,
             const QVector3D& target);
  void advance(float real_seconds);
  // From the fallen man over to what his enemies do next, wherever it leads them.
  void look_over_to(const CommanderFinalePose& scene, float real_seconds);
  void end();

  [[nodiscard]] auto active() const -> bool { return kind() != Kind::None; }
  [[nodiscard]] auto kind() const -> Kind {
    return m_kind.load(std::memory_order_acquire);
  }
  [[nodiscard]] auto elapsed() const -> float { return m_elapsed; }
  [[nodiscard]] auto progress() const -> float;
  [[nodiscard]] auto expired() const -> bool {
    return active() && m_elapsed >= duration();
  }
  [[nodiscard]] auto pose() const -> CommanderFinalePose;

  [[nodiscard]] auto take_hand_back() -> bool;

private:
  [[nodiscard]] auto duration() const -> float {
    return k_duration_seconds + (m_aftermath ? k_aftermath_seconds : 0.0F);
  }

  // QML reads the kind without the frame lock. Pose and timing stay
  // exclusively on the frame thread.
  std::atomic<Kind> m_kind{Kind::None};
  float m_elapsed{0.0F};
  bool m_handed_back{false};
  float m_scale{1.0F};
  QVector3D m_focus{};
  QVector3D m_start_target{};
  float m_start_angle{0.0F};
  float m_start_radius{0.0F};
  float m_start_height{0.0F};
  std::optional<CommanderFinalePose> m_aftermath;
};

struct CommanderEntryShot {
  QVector3D eye{};
  QVector3D target{};
  float fov{0.0F};
};

class CommanderEntryDive {
public:
  static constexpr float k_duration_seconds = 0.55F;

  void begin(const CommanderEntryShot& army_view);
  void advance(float real_seconds);
  void end() { m_elapsed = k_duration_seconds; }

  [[nodiscard]] auto active() const -> bool { return m_elapsed < k_duration_seconds; }

  [[nodiscard]] auto blend(const CommanderEntryShot& chase) const -> CommanderEntryShot;

private:
  float m_elapsed{k_duration_seconds};
  CommanderEntryShot m_army_view{};
};

} // namespace App::Core
