#include "app/commander/commander_finishing_blow.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "app/commander/champion_foe.h"
#include "game/accessibility/motion_settings.h"
#include "game/core/component_commander.h"
#include "game/core/world.h"
#include "game/systems/rpg_combat_system/rpg_targeting.h"
#include "scene/camera.h"

namespace App::Core {

namespace {

// The same close quarters as the crowd around the commander's shoulders.
constexpr float k_close_range = 3.5F;

// Shares of the moment: push in, pass round the pair and let the view go.
constexpr float k_lean_in_until = 0.12F;
constexpr float k_release_from = 0.38F;
constexpr float k_lean_out_from = 0.55F;

auto smooth(float t) -> float {
  t = std::clamp(t, 0.0F, 1.0F);
  return t * t * (3.0F - 2.0F * t);
}

} // namespace

void CommanderFinishingBlow::follow(const Engine::Core::World& world,
                                    Engine::Core::EntityID commander_id,
                                    const Render::GL::Camera& camera,
                                    float real_seconds) {
  namespace Motion = Game::Accessibility::MotionSettings;
  auto const* struck =
      world.try_get<Engine::Core::RpgCommanderTargetComponent>(commander_id);
  if (struck == nullptr || Motion::reduced_motion() ||
      Motion::camera_motion_scale() <= 0.0F) {
    reset();
    return;
  }

  m_remaining = std::max(0.0F, m_remaining - std::max(real_seconds, 0.0F));
  // Consume the hit even when we decline it. An arrow can land long after a
  // weapon switch, and walking up to the body must not replay the kill.
  auto const previous = std::exchange(m_seen_sequence, struck->hit_confirm_sequence);
  bool const fresh = previous && *previous != struck->hit_confirm_sequence;
  if (!active() && !fresh) {
    return;
  }

  auto const* aim =
      world.try_get<Engine::Core::RpgCommanderAimComponent>(commander_id);
  auto const* own = world.try_get<Engine::Core::TransformComponent>(commander_id);
  if (own == nullptr ||
      (aim != nullptr && aim->stance == Engine::Core::FpvWeaponStance::Bow)) {
    m_remaining = 0.0F;
    return;
  }
  if (active() && !camera.is_in_frustum(m_focus, 0.0F)) {
    m_remaining = 0.0F;
  }
  if (!fresh || !struck->recent_hit_killed ||
      !is_champion(world, struck->recent_hit_target_id)) {
    return;
  }
  auto const* foe =
      world.try_get<Engine::Core::TransformComponent>(struck->recent_hit_target_id);
  if (foe == nullptr) {
    return;
  }
  QVector3D const feet(foe->position.x, foe->position.y, foe->position.z);
  QVector3D const origin(own->position.x, own->position.y, own->position.z);
  if ((feet - origin).lengthSquared() > k_close_range * k_close_range) {
    return;
  }
  // Keep the impact point even after the lock clears or the body disappears.
  constexpr float k_chest = Game::Systems::RpgCombat::k_hurt_body_chest_height;
  auto const focus = feet + QVector3D(0.0F, k_chest * foe->scale.y, 0.0F);
  if (camera.is_in_frustum(focus, 0.0F)) {
    m_focus = focus;
    m_remaining = k_duration_seconds;
  }
}

void CommanderFinishingBlow::reset() {
  m_remaining = 0.0F;
  m_seen_sequence.reset();
}

auto CommanderFinishingBlow::time_scale() const -> float {
  if (!active()) {
    return 1.0F;
  }
  float const progress = 1.0F - (m_remaining / k_duration_seconds);
  return std::lerp(
      k_slowest, 1.0F, smooth((progress - k_release_from) / (1.0F - k_release_from)));
}

auto CommanderFinishingBlow::shot() const -> FinishingShot {
  if (!active()) {
    return {};
  }
  float const progress = 1.0F - (m_remaining / k_duration_seconds);
  float const in = smooth(progress / k_lean_in_until);
  float const out = smooth((progress - k_lean_out_from) / (1.0F - k_lean_out_from));
  return {.focus = m_focus,
          .presence = in * (1.0F - out),
          .sweep = smooth(progress / k_lean_out_from)};
}

} // namespace App::Core
