#pragma once

#include <QMatrix4x4>
#include <QVector2D>
#include <QVector3D>
#include <QVector4D>

#include <array>
#include <cstdint>
#include <memory>
#include <span>

#include "animation/bpat/bpat_playback.h"
#include "animation/clip_manifest.h"
#include "render/creature/pipeline/render_pass_intent.h"
#include "render/creature/spec.h"
#include "render/frame/character_motion.h"
#include "render/frame/role_color_palette.h"

namespace Render::Creature {

using AnimationStateId = Animation::StateId;

[[nodiscard]] constexpr auto animation_state_count() noexcept -> std::size_t {
  return Animation::state_count();
}

using ArchetypeId = std::uint16_t;
inline constexpr ArchetypeId k_invalid_archetype = static_cast<ArchetypeId>(0xFFFFu);

using VariantId = std::uint16_t;
inline constexpr VariantId k_canonical_variant = static_cast<VariantId>(0u);
using WorldKey = std::uint64_t;
using CreatureRenderAssetHandleId = std::uint16_t;
inline constexpr CreatureRenderAssetHandleId k_invalid_creature_render_asset_handle =
    static_cast<CreatureRenderAssetHandleId>(0xFFFFu);

enum class PlaybackLayerMode : std::uint8_t {
  None = 0,
  FullBodyBlend,
  UpperBodyOverlay,
  // Shoulders to hands only: the weapon held ready over a walk, whose spine and
  // chest keep the gait's counter-rotation of the pelvis.
  ArmsOverlay,
  // Both leg chains below the pelvis. The action retains the entire hand path.
  LegsOverlay,
  // The torso and leg chains follow the attack with the pelvis held by the stance.
  UpperBodyAndLegsOverlay,
  // Hips and legs, for a body that something else carries: the saddle has them,
  // and the primary clip keeps the trunk and the arms.
  SeatOverlay,
};

struct StrideClip {
  AnimationStateId state{AnimationStateId::Idle};
  std::uint16_t clip_id{Animation::k_unmapped_clip};
};

// All four corners use the primary stride's phase. A straight walk or
// run needs no extra samples, a change on one axis needs just one.
struct StrideBlend {
  StrideClip direction{};
  StrideClip pace{};
  StrideClip pace_direction{};
  float direction_weight{0.0F};
  float pace_weight{0.0F};
};

struct PlaybackLayerRequest {
  ArchetypeId archetype{k_invalid_archetype};
  AnimationStateId state{AnimationStateId::Idle};
  float phase{0.0F};
  float weight{0.0F};
  std::uint8_t clip_variant{0U};
  std::uint16_t clip_id{Animation::k_unmapped_clip};
  PlaybackLayerMode mode{PlaybackLayerMode::None};
  StrideBlend stride_blend{};

  [[nodiscard]] auto active() const noexcept -> bool {
    return mode != PlaybackLayerMode::None && archetype != k_invalid_archetype &&
           weight > 0.0F;
  }
};

struct TransitionSource {
  AnimationStateId state{AnimationStateId::Idle};
  std::uint16_t clip_id{Animation::k_unmapped_clip};
  std::uint8_t clip_variant{0U};
  float phase{0.0F};
  float upper_body_share{0.0F};
  float lower_body_share{0.0F};
};

inline constexpr std::size_t k_transition_source_count = 3U;

struct TransitionLayerRequest {
  ArchetypeId archetype{k_invalid_archetype};
  std::array<TransitionSource, k_transition_source_count> sources{};
  float upper_body_weight{0.0F};
  float lower_body_weight{0.0F};
  // Share of the outgoing leg pose already following the incoming gait.
  float stride_weight{0.0F};

  [[nodiscard]] auto active() const noexcept -> bool {
    return archetype != k_invalid_archetype &&
           sources[0].clip_id != Animation::k_unmapped_clip &&
           (upper_body_weight > 0.0F || lower_body_weight > 0.0F);
  }
};

struct CreatureRenderRequest {
  ArchetypeId archetype{k_invalid_archetype};
  VariantId variant{k_canonical_variant};
  AnimationStateId state{AnimationStateId::Idle};

  float phase{0.0F};

  QMatrix4x4 world{};

  std::uint32_t entity_id{0};
  std::uint16_t instance_index{0U};
  std::uint32_t seed{0};
  std::uint16_t creature_asset_id{0xFFFFu};
  CreatureRenderAssetHandleId render_asset_handle{
      k_invalid_creature_render_asset_handle};
  WorldKey world_key{0};

  Render::Creature::CreatureLOD lod{Render::Creature::CreatureLOD::Full};
  Render::Creature::Pipeline::RenderPassIntent pass{
      Render::Creature::Pipeline::RenderPassIntent::Main};
  bool world_already_grounded{false};
  // World-space normal at the feet. Zero leaves contact to the authored pose.
  QVector3D floor_normal{};
  // A separately drawn attachment follows both clips, even on a distant model.
  bool has_animated_attachment{false};

  std::shared_ptr<const Render::RoleColorPalette> role_colors{};
  std::uint8_t clip_variant{0};
  std::uint16_t clip_id{Animation::k_unmapped_clip};
  std::uint8_t role_color_count{0};
  QVector3D base_color{0.5F, 0.5F, 0.5F};
  QVector4D wear_params{0.0F, 0.0F, 0.0F, 0.0F};
  // Where a lone fighter has been cut (cut_marks.h).
  QVector4D cuts{0.0F, 0.0F, 0.0F, 0.0F};
  float alpha{1.0F};
  CharacterMotion character_motion{};
  float eyelid_closure{0.0F};
  PlaybackLayerRequest full_body_blend{};
  PlaybackLayerRequest upper_body_overlay{};
  TransitionLayerRequest transition{};
  // How far a blow bends the trunk over the hips, on top of every clip: x to the
  // creature's side, y ahead.
  QVector2D trunk_give_degrees{};
  // How far the trunk is turned at the waist, as a yaw: a rider looks where he
  // likes while his hips stay with the saddle.
  float trunk_turn_degrees{0.0F};
};

} // namespace Render::Creature
