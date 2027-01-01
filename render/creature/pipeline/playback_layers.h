#pragma once

#include <QMatrix4x4>
#include <QVector2D>
#include <QVector4D>

#include <algorithm>
#include <array>
#include <cstdint>

#include "animation/bpat/bpat_reader.h"
#include "render/creature/pipeline/creature_asset.h"
#include "render/creature/render_request.h"

namespace Render::Creature::Pipeline {

namespace creature_pipeline_detail {

struct ResolvedRequestPlayback {
  const CreatureRenderAssetHandle* handle{nullptr};
  const Render::Creature::Bpat::BpatBlob* blob{nullptr};
  ArchetypeId archetype{k_invalid_archetype};
  AnimationStateId state{AnimationStateId::Idle};
  std::uint16_t clip_id{k_invalid_bpat_clip};
  std::uint8_t clip_variant{0U};
  std::uint32_t global_frame{0U};
  std::uint32_t frame_in_clip{0U};
  std::uint32_t next_global_frame{0U};
  std::uint32_t next_frame_in_clip{0U};
  float frame_lerp{0.0F};
  PlaybackLayerMode overlay_mode{PlaybackLayerMode::None};
  StrideBlend stride_blend{};

  [[nodiscard]] auto valid() const noexcept -> bool {
    return handle != nullptr && blob != nullptr && clip_id != k_invalid_bpat_clip;
  }
};

struct ResolvedTransition {
  std::array<ResolvedRequestPlayback, Render::Creature::k_transition_source_count>
      sources{};
  std::array<float, Render::Creature::k_transition_source_count> upper_shares{};
  std::array<float, Render::Creature::k_transition_source_count> lower_shares{};
  float upper_body_weight{0.0F};
  float lower_body_weight{0.0F};
  float stride_weight{0.0F};
  float stride_ground_delta{0.0F};

  [[nodiscard]] auto active() const noexcept -> bool {
    return sources[0].valid() && std::max(upper_body_weight, lower_body_weight) > 0.0F;
  }
};

// Everything that plays on one creature at once.
struct PlaybackLayers {
  ResolvedRequestPlayback primary{};
  // A layer that isn't playing has weight 0.
  float full_body_weight{0.0F};
  float overlay_weight{0.0F};
  ResolvedRequestPlayback full_body{};
  ResolvedRequestPlayback overlay{};
  ResolvedTransition transition{};
  QVector2D trunk_give_degrees{};
  float trunk_turn_degrees{0.0F};
  QVector4D floor{};
  // The floor slopes enough to be seen under a stride. Otherwise one that is not
  // blended with anything keeps the sole height it was baked with.
  bool floor_slopes{false};

  // Something carries this body, and its hips and legs are the seat's.
  [[nodiscard]] auto seated() const noexcept -> bool {
    return overlay_weight > 0.0F &&
           overlay.overlay_mode == Render::Creature::PlaybackLayerMode::SeatOverlay;
  }

  // Otherwise the primary clip is drawn as it was baked.
  [[nodiscard]] auto overlap() const noexcept -> bool {
    return full_body_weight > 0.0F || overlay_weight > 0.0F || transition.active() ||
           !trunk_give_degrees.isNull() || trunk_turn_degrees != 0.0F;
  }
};

} // namespace creature_pipeline_detail

// A creature whose clips are looked up and whose feet stand on the ground.
struct PlacedRequest {
  // None for one that is not to be drawn.
  const CreatureRenderAssetHandle* handle{nullptr};
  creature_pipeline_detail::PlaybackLayers layers{};
  QMatrix4x4 world{};
};

} // namespace Render::Creature::Pipeline
