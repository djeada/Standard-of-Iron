#pragma once

#include <QVector3D>

#include <cstdint>

#include "app/commander/commander_camera_rig.h"
#include "game/core/component.h"

namespace Engine::Core {
enum class MountKind : std::uint8_t;
class World;
class Entity;
class TransformComponent;
using EntityID = std::uint64_t;
} // namespace Engine::Core

namespace App::Core {

class CommanderPresentation {
public:
  void publish_sample(Engine::Core::Entity& commander,
                      const Engine::Core::TransformComponent& transform,
                      float dt);

  [[nodiscard]] auto advance_pose(Engine::Core::Entity& commander,
                                  const Engine::Core::TransformComponent& transform,
                                  float dt) -> Engine::Core::PresentationPose;

  void snap();

  [[nodiscard]] auto pose() const -> const Engine::Core::PresentationPose& {
    return m_pose;
  }
  [[nodiscard]] auto pose_valid() const -> bool { return m_pose_valid; }

private:
  Engine::Core::PresentationPose m_pose;
  bool m_pose_valid = false;
  bool m_snap_requested = true;
  Engine::Core::PresentationClock m_clock;
};

// Adds what the world around him knows to inputs that already carry the view,
// his legs and his lock.
void complete_camera_inputs(Engine::Core::World& world,
                            Engine::Core::Entity& commander,
                            const Engine::Core::PresentationPose& pose,
                            CommanderCameraInputs& inputs);

void play_footstep(const Engine::Core::World& world,
                   Engine::Core::EntityID commander_id,
                   bool running);

// A foot of the animal under him comes down.
void play_hoof(const Engine::Core::World& world,
               Engine::Core::EntityID commander_id,
               Engine::Core::MountKind kind,
               float speed);

// The blades of his boat go into the water.
void play_oars(float speed);

} // namespace App::Core
