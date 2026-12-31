#pragma once

#include <array>
#include <cstdint>

#include "clip_manifest.h"

namespace Animation {

enum class TransitionFamily : std::uint8_t {
  Locomotion,
  Stance,
  Attack,
  HitReaction,
  Death,
  Work,
  Riding,
};

struct HumanoidTransitionInputs {
  StateId from_state{StateId::Idle};
  StateId to_state{StateId::Idle};
  bool to_hit_reaction{false};
  // How hard the blow he reacts to shakes him.
  float hit_strength{0.0F};
  bool to_dying{false};
  bool to_working{false};
  TraversalMove from_move{TraversalMove::None};
  TraversalMove to_move{TraversalMove::None};
};

inline constexpr float k_humanoid_transition_min_seconds = 0.06F;
inline constexpr float k_humanoid_transition_max_seconds = 0.30F;

inline constexpr float k_transition_phase_break = 0.30F;

[[nodiscard]] auto transition_family(StateId state,
                                     bool hit_reaction,
                                     bool dying,
                                     bool working) noexcept -> TransitionFamily;

struct HumanoidTransitionTiming {
  float upper_body_seconds{0.0F};
  float lower_body_seconds{0.0F};
};

[[nodiscard]] auto humanoid_transition_timing(
    const HumanoidTransitionInputs& inputs) noexcept -> HumanoidTransitionTiming;

// Up a wall one move ends in the pose the next begins with. The hands and feet
// that hold the stone stay where they are, so there is nothing to blend.
[[nodiscard]] auto traversal_flows_on(TraversalMove from,
                                      TraversalMove to) noexcept -> bool;

// Timing for a pair of poses. The caller chooses the clips and their clocks.
class ClipFade {
public:
  void advance(float delta_seconds) noexcept;
  void start(float duration_seconds, bool reverse = false) noexcept;

  [[nodiscard]] auto active() const noexcept -> bool { return m_remaining > 0.0F; }
  [[nodiscard]] auto outgoing_weight() const noexcept -> float;

private:
  float m_duration{0.0F};
  float m_remaining{0.0F};
};

struct ClipMixEntry {
  std::uint16_t clip{k_unmapped_clip};
  float phase{0.0F};
  float weight{0.0F};
  bool loops{true};
};

inline constexpr float k_transition_phase_rewind = 0.06F;

[[nodiscard]] auto clip_phase_continues(float before,
                                        float after,
                                        bool loops,
                                        float tolerance,
                                        float delta_seconds = 0.0F) noexcept -> bool;

[[nodiscard]] auto same_clip_instance(const ClipMixEntry& before,
                                      const ClipMixEntry& after,
                                      float delta_seconds = 0.0F) noexcept -> bool;

using ClipMix = std::array<ClipMixEntry, 3>;

[[nodiscard]] auto clip_mix_discontinuity(const ClipMix& before,
                                          const ClipMix& after,
                                          float delta_seconds = 0.0F) noexcept -> float;

[[nodiscard]] auto
humanoid_transition_snap_threshold(float delta_seconds) noexcept -> float;

[[nodiscard]] auto
humanoid_transition_link_weight(float elapsed_seconds,
                                float duration_seconds) noexcept -> float;

} // namespace Animation
