#pragma once

#include <QMatrix4x4>
#include <QSize>
#include <QString>
#include <QVector2D>
#include <QVector3D>

#include <cstdint>
#include <memory>

#include "game/core/entity_id.h"

namespace Engine::Core {
class World;
}

namespace Render::GL {
class Camera;
class Renderer;
} // namespace Render::GL

namespace UI {

// What the commander's face is doing this instant. Everything is 0..1 and
// eased, so a frame can be drawn from it without knowing how it got there.
struct CommanderPortraitExpression {
  float mouth_open = 0.0F;
  float mouth_round = 0.0F;
  float lid_close = 0.0F;
  float brow_lift = 0.0F;
  QVector2D gaze{};
};

// Drives a commander's face over time: speech-shaped mouth movement while he
// talks, blinks, glances and brows. Deterministic for a given sequence of
// advance() calls, so the preview tool and the tests see what the game sees.
class CommanderPortraitActor {
public:
  void reset();
  void advance(float delta, bool talking);

  [[nodiscard]] auto expression() const noexcept -> const CommanderPortraitExpression& {
    return m_expression;
  }

private:
  void advance_blink();
  void advance_gaze(float delta);
  void advance_speech(float delta, bool talking);

  CommanderPortraitExpression m_expression;
  float m_time = 0.0F;
  float m_next_blink_at = 1.6F;
  float m_blink_started_at = -1.0F;
  bool m_double_blink = false;
  std::uint32_t m_blink_index = 0;
  float m_next_gaze_at = 1.1F;
  std::uint32_t m_gaze_index = 0;
  QVector2D m_gaze_target{};
  float m_speech_time = 0.0F;
  float m_round_target = 0.0F;
  std::uint32_t m_syllable_index = 0;
};

// Draws one frame of a commander's talking head into the bound framebuffer:
// the unit the game fields for that commander, lit and framed as a bust, with
// his face animated on the head he already has. The QML view and the preview
// tool both draw through this, so what is reviewed offline is what ships.
class CommanderPortraitStage {
public:
  struct Frame {
    QString troop_type;
    QString nation;
    QString pose;
    QSize target;
    float delta = 0.0F;
    bool talking = false;
  };

  CommanderPortraitStage();
  ~CommanderPortraitStage();

  CommanderPortraitStage(const CommanderPortraitStage&) = delete;
  auto operator=(const CommanderPortraitStage&) -> CommanderPortraitStage& = delete;
  CommanderPortraitStage(CommanderPortraitStage&&) = delete;
  auto operator=(CommanderPortraitStage&&) -> CommanderPortraitStage& = delete;

  // The commander stopped speaking: the next line starts from a rested face.
  void rest();

  // Returns false when nothing could be drawn (unknown commander, no renderer).
  auto render(const Frame& frame) -> bool;

private:
  struct FaceMeshes;

  auto ensure_scene(const Frame& frame) -> bool;
  void apply_pose(bool talking);
  [[nodiscard]] auto resolve_skin() const -> QVector3D;
  [[nodiscard]] auto advance_focus(float delta) -> QVector3D;
  void submit_face(const QMatrix4x4& head_world);

  QVector3D m_focus;
  QVector3D m_focus_target;
  bool m_focus_settled = false;
  bool m_focus_locked = false;
  QString m_troop_type;
  QString m_pose;
  QVector3D m_skin;
  bool m_pose_dirty = true;
  bool m_gesturing = false;

  CommanderPortraitActor m_actor;
  std::unique_ptr<FaceMeshes> m_face;

  Render::GL::Renderer* m_renderer = nullptr;
  Render::GL::Camera* m_camera = nullptr;
  Engine::Core::World* m_world = nullptr;
  Engine::Core::EntityID m_entity = 0;
  bool m_renderer_failed = false;
};

} // namespace UI
