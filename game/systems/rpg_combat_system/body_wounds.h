#pragma once

#include <QVector3D>

#include <optional>

#include "../../core/component.h"

namespace Game::Systems::RpgCombat {

// Which part of a standing body a blow struck.
//
// How high it lands follows from how it was swung: a chop comes down on the
// head and a slash crosses the body. Only a thrust or a missile is placed by
// the height its point arrived at. The weapon trace sweeps the ground plane, so
// the height of a swung blade when it first overlaps a body says nothing.
//
// A blow at body height that lands away from the centre line takes an arm. One
// with no known contact point, or not swung at all, is taken on the torso.
[[nodiscard]] auto
struck_region(const QVector3D& body_position,
              float body_yaw_degrees,
              std::optional<QVector3D> contact_point,
              std::optional<Engine::Core::AttackDirection> swing = std::nullopt,
              float body_scale = 1.0F) -> Engine::Core::BodyRegion;

// Direction a blow arrived from, relative to the way the body faces:
// 0 ahead, +90 from its right hand, +-180 behind.
[[nodiscard]] auto blow_bearing_degrees(const Engine::Core::TransformComponent& body,
                                        float from_x,
                                        float from_z) -> float;

// How much of a blow a region lets through: a head pays more, a limb less.
[[nodiscard]] auto region_damage_scale(Engine::Core::BodyRegion region) -> float;

// A region is wounded, and its penalty applies, once this share of full health
// is missing through blows that landed there.
inline constexpr float k_wound_threshold = 0.16F;

// Share of full health a fighter is missing through one region, 0..1. Zero
// for anything that does not fight under RPG rules.
[[nodiscard]] auto wound_share(const Engine::Core::Entity& fighter,
                               Engine::Core::BodyRegion region) -> float;

// What a wounded region costs. Legs slow the stride, arms weaken blows, a
// torso wound starves stamina and a head wound slows posture recovery. Each
// answer is a multiplier, 1 while the region is sound.
[[nodiscard]] auto wound_penalty(const Engine::Core::Entity& fighter,
                                 Engine::Core::BodyRegion region) -> float;

} // namespace Game::Systems::RpgCombat
