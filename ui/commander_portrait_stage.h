#pragma once

#include <QSize>
#include <QString>
#include <QVector3D>

#include "game/core/entity_id.h"

namespace Engine::Core {
class ShowcaseRoutineComponent;
class World;
} // namespace Engine::Core

namespace Render::GL {
class Camera;
class Renderer;
} // namespace Render::GL

namespace UI {

// How far a commander opens his mouth while his line is spoken, from 0 to 1. The same
// steps give the same mouth, so the preview tool shows what the game does.
class CommanderSpeech {
public:
  auto advance(float delta, bool talking) -> float;

private:
  float m_seconds = 0.0F;
  float m_open = 0.0F;
};

// Draws one frame of a commander's talking head into the bound framebuffer:
// the unit the game fields for that commander, lit and framed as a bust. He has the
// face he has on the battlefield, and speaks with it. The QML view and the preview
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
  auto ensure_scene(const Frame& frame) -> bool;
  void apply_pose(Engine::Core::ShowcaseRoutineComponent& routine, bool talking);
  [[nodiscard]] auto advance_focus(float delta) -> QVector3D;

  QVector3D m_focus;
  QVector3D m_focus_target;
  bool m_focus_settled = false;
  bool m_focus_locked = false;
  QString m_troop_type;
  QString m_pose;
  bool m_pose_dirty = true;
  bool m_gesturing = false;

  CommanderSpeech m_speech;

  Render::GL::Renderer* m_renderer = nullptr;
  Render::GL::Camera* m_camera = nullptr;
  Engine::Core::World* m_world = nullptr;
  Engine::Core::EntityID m_entity = 0;
  bool m_renderer_failed = false;
};

} // namespace UI
