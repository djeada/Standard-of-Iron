#pragma once

#include <QVector3D>

#include <cstdint>

#include "../../core/component_combat.h"
#include "../../core/entity.h"
#include "combat_action_definition.h"
#include "weapon_trace_segment.h"

namespace Game::Systems::CombatActions {

// A fighter as he is drawn: where he stands, which way he faces, how large,
// and what is in his hand. Poses and weapons are authored for a 1.8 m figure
// and drawn smaller; every blow is traced with the body and the weapon that
// are on screen, and this is the only place their size comes from.
struct AttackerFrame {
  bool valid{false};
  QVector3D origin{0.0F, 0.0F, 0.0F};
  QVector3D forward{0.0F, 0.0F, 1.0F};
  QVector3D right{-1.0F, 0.0F, 0.0F};
  // Drawn size against the authored figure.
  float scale{1.0F};
  // How much longer than the issue weapon the one in his hand is, on the
  // authored figure.
  float weapon_longer{0.0F};
};

[[nodiscard]] auto
attacker_frame(const Engine::Core::Entity& attacker) -> AttackerFrame;

// The same while he strikes this blow. One struck from a saddle is authored on the back
// of a horse, and its clip is drawn from there.
[[nodiscard]] auto attacker_frame(const Engine::Core::Entity& attacker,
                                  const CombatActionDefinition& blow) -> AttackerFrame;

// How much longer than the issue weapon the one in his hand is.
[[nodiscard]] auto
weapon_longer_than_issue(const Engine::Core::Entity& fighter) -> float;

[[nodiscard]] auto to_world(const AttackerFrame& frame,
                            const QVector3D& local) -> QVector3D;

// The weapon in the hand, from the grip to its point, on the authored 1.8 m
// figure: the length the weapon is drawn at. An action does not make a weapon
// any longer; only a longer weapon does.
[[nodiscard]] auto weapon_in_hand(const AttackerFrame& fighter,
                                  WeaponFamily family) -> float;

// How far in front of him a blow carries a fighter's point, at the size he is
// drawn: read off the clip the blow is drawn with, with the weapon he holds.
// Whatever has to stand a fighter where his blow will land (a lunge, a duel's
// distance, the arc drawn for a swing) measures from this, never from a number
// of its own.
[[nodiscard]] auto drawn_reach(const AttackerFrame& fighter,
                               const CombatActionDefinition& definition) -> float;

// The same for the blow a fighter opens with.
[[nodiscard]] auto drawn_reach(const Engine::Core::Entity& fighter) -> float;

// The weapon in a fighter's hand at one instant, on the authored figure and in
// the fighter's own frame: where his hand is and which way the weapon points.
struct HeldWeapon {
  QVector3D grip{0.0F, 0.0F, 0.0F};
  QVector3D along{0.0F, 0.0F, 1.0F};
};

// A weapon carried from one instant to the next. Every way of knowing where a
// weapon is (a baked clip, or the pose it was baked from when no clip is
// loaded) answers with one of these and nothing else. None of them is told how large
// the fighter is drawn or how long his weapon is, so none of them can disagree
// with the picture about either: `segment_as_drawn` is the only way from here
// into the world.
struct WeaponSweep {
  bool valid{false};
  WeaponTraceSegmentSource source{WeaponTraceSegmentSource::None};
  HeldWeapon previous{};
  HeldWeapon current{};
};

[[nodiscard]] auto segment_as_drawn(const AttackerFrame& fighter,
                                    const CombatActionDefinition& definition,
                                    const WeaponSweep& sweep) -> WeaponTraceSegment;

[[nodiscard]] auto normalized_or(QVector3D value,
                                 const QVector3D& fallback) -> QVector3D;

[[nodiscard]] auto anchor_intent_for(const CombatActionDefinition& definition)
    -> Engine::Core::MeleeIntent;

[[nodiscard]] auto
live_intent_of(const Engine::Core::Entity& attacker,
               const CombatActionDefinition& definition) -> Engine::Core::MeleeIntent;

[[nodiscard]] auto
sample_segment_in_frame(const AttackerFrame& frame,
                        const CombatActionDefinition& definition,
                        const Engine::Core::MeleeIntent& intent,
                        WeaponTraceTimeSpan time_span) -> WeaponTraceSegment;

// The weapon at one instant of an action, also while it cannot wound anybody yet.
[[nodiscard]] auto sample_held_weapon(const AttackerFrame& frame,
                                      const CombatActionDefinition& definition,
                                      const Engine::Core::MeleeIntent& intent,
                                      float normalized_time) -> WeaponTraceSegment;

} // namespace Game::Systems::CombatActions
