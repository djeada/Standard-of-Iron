#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <tuple>
#include <vector>

#include "render/creature/pipeline/creature_pipeline_internal.h"

namespace Render::Creature::Pipeline {

namespace creature_pipeline_detail {

auto frame_palette_for_global_frame(const Render::GL::RiggedMeshEntry& entry,
                                    std::uint32_t global_frame) noexcept
    -> const QMatrix4x4* {
  if (entry.skin_atlas == nullptr || entry.skin_atlas->palettes.empty() ||
      entry.skin_atlas->bone_count == 0 ||
      global_frame >= entry.skin_atlas->frame_total) {
    return nullptr;
  }
  return entry.skin_atlas->palettes.data() +
         static_cast<std::size_t>(global_frame) * entry.skin_atlas->bone_count;
}

auto frame_lerp_bucket(float weight) noexcept -> std::uint32_t {
  return static_cast<std::uint32_t>(std::lround(
      std::clamp(weight, 0.0F, 1.0F) * static_cast<float>(k_frame_lerp_buckets - 1U)));
}

auto frame_lerp_of_bucket(std::uint32_t bucket) noexcept -> float {
  return static_cast<float>(bucket) / static_cast<float>(k_frame_lerp_buckets - 1U);
}

auto blends_bone(const BoneMask* mask, std::size_t bone) noexcept -> bool {
  return mask == nullptr || mask->contains(bone);
}

auto shortest_path_flips(const LocalPose& base,
                         std::span<const Render::Creature::Bpat::LocalBonePose> layer,
                         std::uint32_t bone_count) noexcept -> std::uint64_t {
  std::uint64_t flipped = 0ULL;
  for (std::uint32_t bone = 0; bone < bone_count && bone < layer.size(); ++bone) {
    if (QQuaternion::dotProduct(base[bone].rotation, layer[bone].rotation) < 0.0F) {
      flipped |= 1ULL << bone;
    }
  }
  return flipped;
}

namespace {

// sin(share * angle) / sin(angle) for the angle whose cosine is `cosine`, from
// D. Eberly's "A Fast and Accurate Algorithm for Computing SLERP". Exact to 8e-6
// for angles up to 90 degrees, without the arc cosine and three sines that used
// to dominate a battle's pose blending.
constexpr std::size_t k_slerp_terms = 8U;

constexpr auto k_slerp_series = [] {
  constexpr float k_last_term_correction = 1.85298109240830F;
  struct {
    std::array<float, k_slerp_terms> square{};
    std::array<float, k_slerp_terms> constant{};
  } series;
  for (std::size_t term = 0; term < k_slerp_terms; ++term) {
    auto const n = static_cast<float>(term + 1U);
    float const correction = term + 1U == k_slerp_terms ? k_last_term_correction : 1.0F;
    series.square[term] = correction / (n * (2.0F * n + 1.0F));
    series.constant[term] = correction * n / (2.0F * n + 1.0F);
  }
  return series;
}();

auto slerp_share(float share, float cosine) noexcept -> float {
  float const square = share * share;
  float series = 1.0F;
  for (std::size_t term = k_slerp_terms; term-- > 0U;) {
    series =
        1.0F + (k_slerp_series.square[term] * square - k_slerp_series.constant[term]) *
                   (cosine - 1.0F) * series;
  }
  return share * series;
}

} // namespace

auto slerp_in_hemisphere(const QQuaternion& from,
                         const QQuaternion& to,
                         float weight,
                         bool flip) noexcept -> QQuaternion {

  float const sign = flip ? -1.0F : 1.0F;
  float const tw = to.scalar() * sign;
  float const tx = to.x() * sign;
  float const ty = to.y() * sign;
  float const tz = to.z() * sign;
  float const fw = from.scalar();
  float const fx = from.x();
  float const fy = from.y();
  float const fz = from.z();
  float const dot = (fw * tw) + (fx * tx) + (fy * ty) + (fz * tz);
  float a = 1.0F - weight;
  float b = weight;
  if (dot >= 0.0F) {
    float const cosine = std::min(dot, 1.0F);
    a = slerp_share(1.0F - weight, cosine);
    b = slerp_share(weight, cosine);
  } else {
    // The blend keeps its side while a joint turns past 90 degrees.
    float const angle = std::acos(std::max(dot, -1.0F));
    float const sine = std::sin(angle);
    if (sine >= 1.0e-3F) {
      a = std::sin((1.0F - weight) * angle) / sine;
      b = std::sin(weight * angle) / sine;
    }
  }
  float const w = (fw * a) + (tw * b);
  float const x = (fx * a) + (tx * b);
  float const y = (fy * a) + (ty * b);
  float const z = (fz * a) + (tz * b);
  float const length_sq = (w * w) + (x * x) + (y * y) + (z * z);
  if (length_sq <= 1.0e-8F) {
    return weight < 0.5F ? from : QQuaternion(tw, tx, ty, tz);
  }
  float const inverse = 1.0F / std::sqrt(length_sq);
  return {w * inverse, x * inverse, y * inverse, z * inverse};
}

void lerp_local_pose(LocalPose& io,
                     std::span<const Render::Creature::Bpat::LocalBonePose> layer,
                     std::uint32_t bone_count,
                     float weight,
                     const BoneMask* mask,
                     std::uint64_t flipped_bones) noexcept {
  for (std::uint32_t bone = 0; bone < bone_count && bone < layer.size(); ++bone) {
    if (!blends_bone(mask, bone)) {
      continue;
    }
    io[bone].rotation = slerp_in_hemisphere(io[bone].rotation,
                                            layer[bone].rotation,
                                            weight,
                                            ((flipped_bones >> bone) & 1ULL) != 0ULL);
    io[bone].translation =
        io[bone].translation * (1.0F - weight) + layer[bone].translation * weight;
    io[bone].scale = io[bone].scale * (1.0F - weight) + layer[bone].scale * weight;
  }
}

void lerp_local_pose_by_region(
    LocalPose& io,
    std::span<const Render::Creature::Bpat::LocalBonePose> layer,
    std::uint32_t bone_count,
    float upper_body_weight,
    float lower_body_weight,
    const Render::Creature::SkeletonBlendProfile* blend_profile,
    std::uint64_t flipped_bones) noexcept {
  for (std::uint32_t bone = 0; bone < bone_count && bone < layer.size(); ++bone) {
    bool const upper =
        blend_profile == nullptr || blend_profile->upper_body.contains(bone);
    float const weight = upper ? upper_body_weight : lower_body_weight;
    if (weight <= 0.0F) {
      continue;
    }
    io[bone].rotation = slerp_in_hemisphere(io[bone].rotation,
                                            layer[bone].rotation,
                                            weight,
                                            ((flipped_bones >> bone) & 1ULL) != 0ULL);
    io[bone].translation =
        io[bone].translation * (1.0F - weight) + layer[bone].translation * weight;
    io[bone].scale = io[bone].scale * (1.0F - weight) + layer[bone].scale * weight;
  }
}

auto sample_local_pose(const Render::Creature::Bpat::BpatBlob& blob,
                       const ResolvedRequestPlayback& playback,
                       std::uint32_t bone_count,
                       LocalPose& out) noexcept -> bool {
  const auto current = blob.frame_local_pose_view(playback.global_frame);
  if (bone_count > out.size() || current.size() < bone_count) {
    return false;
  }
  const auto bucket = frame_lerp_bucket(playback.frame_lerp);
  if (bucket == 0U || playback.next_global_frame == playback.global_frame) {
    std::copy_n(current.begin(), bone_count, out.begin());
    return true;
  }
  const auto next = blob.frame_local_pose_view(playback.next_global_frame);
  if (next.size() < bone_count) {
    std::copy_n(current.begin(), bone_count, out.begin());
    return true;
  }

  // Cache only the clip sample. Overlay masks, per-soldier rotation continuity
  // and transitions still run on the caller's independent copy.
  struct SampleKey {
    const Render::Creature::Bpat::BpatBlob* blob{};
    const Render::Creature::Bpat::LocalBonePose* current{};
    const Render::Creature::Bpat::LocalBonePose* next{};
    std::uint32_t frame{};
    std::uint32_t count{};
    std::uint32_t bucket{};
    auto operator==(const SampleKey&) const -> bool = default;
  };
  struct Sample {
    SampleKey key;
    LocalPose pose;
  };
  constexpr std::size_t k_slots = 128U;
  // SampleKey and LocalBonePose supply the defaults. With braces GCC 11
  // emits separate initialization code for every bone in all 128 slots.
  thread_local std::array<Sample, k_slots> samples;
  const SampleKey key{&blob,
                      current.data(),
                      next.data(),
                      Render::Creature::creature_frame_serial(),
                      bone_count,
                      bucket};
  const auto hash = (reinterpret_cast<std::uintptr_t>(current.data()) >> 5U) ^
                    (playback.global_frame * 0x9E3779B9U) ^ (bucket * 0x85EBCA77U);
  auto& slot = samples[hash % k_slots];
  if (slot.key != key) {
    std::copy_n(current.begin(), bone_count, slot.pose.begin());
    lerp_local_pose(slot.pose,
                    next,
                    bone_count,
                    frame_lerp_of_bucket(bucket),
                    nullptr,
                    shortest_path_flips(slot.pose, next, bone_count));
    slot.key = key;
  }
  std::copy_n(slot.pose.begin(), bone_count, out.begin());
  return true;
}

auto can_compose_palette(const Render::Creature::Bpat::BpatBlob& blob,
                         std::uint32_t global_frame,
                         std::uint32_t bone_count) noexcept -> bool {
  return bone_count <= std::tuple_size_v<LocalPose> &&
         blob.frame_local_pose_view(global_frame).size() >= bone_count &&
         blob.bone_parents().size() >= bone_count &&
         blob.inverse_bind_palette().size() >= bone_count;
}

namespace {

// A bone matrix without its constant last row. A battle multiplies a few hundred
// thousand of them each frame.
struct BoneTransform {
  std::array<std::array<float, 4>, 4> columns;
};

auto bone_transform(const Render::Creature::Bpat::LocalBonePose& pose) noexcept
    -> BoneTransform {
  float const w = pose.rotation.scalar();
  float const x = pose.rotation.x();
  float const y = pose.rotation.y();
  float const z = pose.rotation.z();
  float const sx = pose.scale.x();
  float const sy = pose.scale.y();
  float const sz = pose.scale.z();
  return {{{{(1.0F - 2.0F * (y * y + z * z)) * sx,
             2.0F * (x * y + z * w) * sx,
             2.0F * (x * z - y * w) * sx,
             0.0F},
            {2.0F * (x * y - z * w) * sy,
             (1.0F - 2.0F * (x * x + z * z)) * sy,
             2.0F * (y * z + x * w) * sy,
             0.0F},
            {2.0F * (x * z + y * w) * sz,
             2.0F * (y * z - x * w) * sz,
             (1.0F - 2.0F * (x * x + y * y)) * sz,
             0.0F},
            {pose.translation.x(), pose.translation.y(), pose.translation.z(), 1.0F}}}};
}

// `right` is column-major and ends in the row 0 0 0 1.
void multiply_affine(const BoneTransform& left,
                     const float* right,
                     float* out) noexcept {
  auto const& l = left.columns;
  for (std::size_t column = 0; column < 4U; ++column) {
    const float* const r = right + column * 4U;
    float const carry = column == 3U ? 1.0F : 0.0F;
    for (std::size_t row = 0; row < 4U; ++row) {
      out[column * 4U + row] =
          l[0][row] * r[0] + l[1][row] * r[1] + l[2][row] * r[2] + l[3][row] * carry;
    }
  }
}

} // namespace

void skin_palette_from_local_pose(const Render::Creature::Bpat::BpatBlob& blob,
                                  const LocalPose& pose,
                                  std::uint32_t bone_count,
                                  BonePaletteArray& out) noexcept {
  auto const parents = blob.bone_parents();
  auto const inverse_bind = blob.inverse_bind_palette();
  std::array<BoneTransform, std::tuple_size_v<LocalPose>> global;
  for (std::uint32_t bone = 0; bone < bone_count; ++bone) {
    BoneTransform const local = bone_transform(pose[bone]);
    std::uint8_t const parent = parents[bone];
    if (parent == Render::Creature::Bpat::k_no_parent_bone) {
      global[bone] = local;
    } else {
      multiply_affine(global[parent],
                      local.columns.front().data(),
                      global[bone].columns.front().data());
    }
    multiply_affine(global[bone], inverse_bind[bone].constData(), out[bone].data());
  }
}

auto acquire_palette() -> OwnedPalette {
  // Palettes are released with the frame that drew them, oldest first, so the
  // next one in the ring is nearly always free.
  constexpr std::size_t k_probes = 4U;
  thread_local std::vector<OwnedPalette> ring;
  thread_local std::size_t next = 0U;
  for (std::size_t probe = 0; probe < std::min(k_probes, ring.size()); ++probe) {
    next = next + 1U < ring.size() ? next + 1U : 0U;
    if (ring[next].use_count() == 1) {
      return ring[next];
    }
  }
  ring.push_back(std::make_shared<BonePaletteArray>());
  return ring.back();
}

auto blend_cache() -> PaletteBlendCache& {
  thread_local PaletteBlendCache cache;
  return cache;
}

auto blend_hemispheres() -> BlendHemisphereTable& {
  static BlendHemisphereTable table;
  return table;
}

auto contact_y_for_playback(const ResolvedRequestPlayback& playback) noexcept -> float {
  if (playback.blob == nullptr ||
      !playback.blob->clip_supplies_ground_contact(playback.clip_id)) {
    return 0.0F;
  }
  auto const contacts = playback.blob->frame_contacts();
  if (playback.global_frame >= contacts.size()) {
    return 0.0F;
  }
  // In flight the lowest sole is deliberately above the ground. Correct
  // penetration, but don't pull the runner down to meet the terrain.
  bool const running = playback.handle->asset->kind == CreatureKind::Humanoid &&
                       (playback.state == AnimationStateId::Run ||
                        playback.state == AnimationStateId::RunStrafeLeft ||
                        playback.state == AnimationStateId::RunStrafeRight);
  auto const contact = [&](std::uint32_t frame) {
    float const sole = contacts[frame].sole_y;
    return running ? std::min(0.0F, sole) : sole;
  };
  float const current = contact(playback.global_frame);
  float const frame_lerp = std::clamp(playback.frame_lerp, 0.0F, 1.0F);
  if (frame_lerp <= 1.0e-4F || playback.next_global_frame == playback.global_frame ||
      playback.next_global_frame >= contacts.size()) {
    return current;
  }
  float const next = contact(playback.next_global_frame);
  return current * (1.0F - frame_lerp) + next * frame_lerp;
}

auto bone_global_at(const ResolvedRequestPlayback& playback,
                    std::uint16_t bone_index) -> QMatrix4x4 {
  QMatrix4x4 const current =
      playback.blob->bone_global_matrix(playback.global_frame, bone_index);
  float const frame_lerp = std::clamp(playback.frame_lerp, 0.0F, 1.0F);
  if (frame_lerp <= 1.0e-4F || playback.next_global_frame == playback.global_frame) {
    return current;
  }
  QMatrix4x4 const next =
      playback.blob->bone_global_matrix(playback.next_global_frame, bone_index);

  QMatrix4x4 blended;
  const float* a = current.constData();
  const float* b = next.constData();
  float* out = blended.data();
  for (int i = 0; i < 16; ++i) {
    out[i] = a[i] * (1.0F - frame_lerp) + b[i] * frame_lerp;
  }
  return blended;
}

void resolve_bone_probe(const Render::Creature::CreatureRenderRequest& req,
                        const QMatrix4x4& draw_world,
                        const ResolvedRequestPlayback& playback) {
  auto* probe = active_bone_probe();
  if (probe == nullptr || probe->resolved) {
    return;
  }
  if (probe->entity_id != req.entity_id ||
      probe->instance_index != req.instance_index) {
    return;
  }
  if (!playback.valid() || probe->bone_index >= playback.blob->bone_count()) {
    return;
  }
  probe->world = draw_world * bone_global_at(playback, probe->bone_index);
  probe->resolved = true;
}

void attach_packed_pose(Render::GL::RiggedCreatureCmd& cmd,
                        const DeferredPoses::Drawn& pose,
                        std::uint32_t bone_count) {
  cmd.packed_pose = pose.packed;
  cmd.packed_pose_id = pose.id;
  cmd.bone_palette = nullptr;
  cmd.bone_count = bone_count;
  cmd.palette_block = nullptr;
  cmd.palette_offset = 0U;
}

void attach_owned_palette(
    Render::GL::RiggedCreatureCmd& cmd,
    std::shared_ptr<
        std::array<QMatrix4x4, Render::GL::RiggedCreatureCmd::k_max_owned_bones>>
        owned_palette,
    std::uint32_t bone_count) {
  if (!owned_palette) {
    return;
  }
  cmd.owned_bone_palette = std::move(owned_palette);
  cmd.bone_palette = cmd.owned_bone_palette->data();
  cmd.bone_count = std::min<std::uint32_t>(
      bone_count, Render::GL::RiggedCreatureCmd::k_max_owned_bones);
  cmd.palette_block = nullptr;
  cmd.palette_offset = 0U;
}

auto sample_transition_pose(LocalPose& outgoing,
                            const Render::Creature::Bpat::BpatBlob& blob,
                            const ResolvedTransition& transition,
                            std::uint32_t bone_count,
                            const Render::Creature::SkeletonBlendProfile* blend_profile)
    -> bool {
  float upper_total = 0.0F;
  float lower_total = 0.0F;
  bool seeded = false;
  for (std::size_t index = 0; index < transition.sources.size(); ++index) {
    auto const& source = transition.sources[index];
    float const upper = transition.upper_shares[index];
    float const lower = transition.lower_shares[index];
    if (!source.valid() || std::max(upper, lower) <= 0.0F) {
      continue;
    }
    if (!seeded) {
      if (!sample_local_pose(blob, source, bone_count, outgoing)) {
        return false;
      }
      seeded = true;
    } else {
      LocalPose layer{};
      if (!sample_local_pose(blob, source, bone_count, layer)) {
        continue;
      }
      float const upper_mix = upper > 0.0F ? upper / (upper_total + upper) : 0.0F;
      float const lower_mix = lower > 0.0F ? lower / (lower_total + lower) : 0.0F;
      lerp_local_pose_by_region(outgoing,
                                layer,
                                bone_count,
                                upper_mix,
                                lower_mix,
                                blend_profile,
                                shortest_path_flips(outgoing, layer, bone_count));
    }
    upper_total += upper;
    lower_total += lower;
  }
  return seeded;
}

namespace {

// Gait clips share a looping frame grid. Sample every contributing direction
// and pace at the same instant, including the floor under the planted foot.
auto sample_stride_clip(const ResolvedRequestPlayback& primary,
                        StrideClip other,
                        std::uint32_t bone_count,
                        LocalPose& pose,
                        float& ground) -> bool {
  if (other.clip_id >= primary.blob->clip_count()) {
    return false;
  }
  auto const clip = primary.blob->clip(other.clip_id);
  if (!clip.loops ||
      clip.frame_count != primary.blob->clip(primary.clip_id).frame_count) {
    return false;
  }
  auto alternate = primary;
  alternate.state = other.state;
  alternate.clip_id = other.clip_id;
  alternate.global_frame = clip.frame_offset + primary.frame_in_clip;
  alternate.next_global_frame = clip.frame_offset + primary.next_frame_in_clip;
  if (!sample_local_pose(*primary.blob, alternate, bone_count, pose)) {
    return false;
  }
  ground = contact_y_for_playback(alternate);
  return true;
}

auto blend_stride(LocalPose& stride,
                  const ResolvedRequestPlayback& primary,
                  std::uint32_t bone_count) -> float {
  auto const& mix = primary.stride_blend;
  float const turn = std::clamp(mix.direction_weight, 0.0F, 1.0F);
  float const pace = std::clamp(mix.pace_weight, 0.0F, 1.0F);
  auto const blend =
      [bone_count](LocalPose& into, const LocalPose& from, float weight) {
        lerp_local_pose(into,
                        from,
                        bone_count,
                        weight,
                        nullptr,
                        shortest_path_flips(into, from, bone_count));
      };
  auto const turn_stride = [&](LocalPose& pose, float ground, StrideClip other) {
    if (turn <= 0.0F) {
      return ground;
    }
    LocalPose side{};
    float side_ground{};
    if (!sample_stride_clip(primary, other, bone_count, side, side_ground)) {
      return ground;
    }
    blend(pose, side, turn);
    return std::lerp(ground, side_ground, turn);
  };
  float const ground =
      turn_stride(stride, contact_y_for_playback(primary), mix.direction);
  if (pace <= 0.0F) {
    return ground;
  }
  LocalPose other{};
  float other_ground{};
  if (!sample_stride_clip(primary, mix.pace, bone_count, other, other_ground)) {
    return ground;
  }
  other_ground = turn_stride(other, other_ground, mix.pace_direction);
  blend(stride, other, pace);
  return std::lerp(ground, other_ground, pace);
}

enum class LayerSlot : std::uint8_t {
  FullBody = 0U,
  Overlay = 1U,
  Transition = 2U
};

auto layer_flips(const LayeredPose& request,
                 LayerSlot slot,
                 std::uint16_t clip_id,
                 const LocalPose& base,
                 const LocalPose& layer) -> std::uint64_t {
  if (request.owner.entity_id == 0U) {
    return shortest_path_flips(base, layer, request.bone_count);
  }
  std::uint64_t const key =
      (request.owner.key() << 2U) | static_cast<std::uint64_t>(slot);
  return blend_hemispheres().flipped_bones(
      key, clip_id, base, layer, request.bone_count);
}

void blend_full_body(const LayeredPose& request, LocalPose& pose) {
  auto const& layers = request.layers;
  LocalPose layer{};
  if (!sample_local_pose(*request.blob, layers.full_body, request.bone_count, layer)) {
    return;
  }
  auto const flips =
      layer_flips(request, LayerSlot::FullBody, layers.full_body.clip_id, pose, layer);
  lerp_local_pose(
      pose, layer, request.bone_count, layers.full_body_weight, nullptr, flips);
}

void blend_transition(const LayeredPose& request, LocalPose& pose) {
  auto const& transition = request.layers.transition;
  auto const* const profile = request.blend_profile;
  auto const bone_count = request.bone_count;
  LocalPose outgoing{};
  if (!sample_transition_pose(
          outgoing, *request.blob, transition, bone_count, profile)) {
    return;
  }
  if (transition.stride_weight > 0.0F && profile != nullptr &&
      profile->fit_stride != nullptr) {
    // Recover from the pose that was drawn. Keep the outgoing hips
    // and weapon, with the feet advancing on the incoming step.
    LocalPose stride = pose;
    profile->fit_stride(std::span(outgoing).first(bone_count),
                        std::span(stride).first(bone_count),
                        transition.stride_ground_delta);
    lerp_local_pose(outgoing,
                    stride,
                    bone_count,
                    std::min(transition.stride_weight, 1.0F),
                    &profile->legs,
                    shortest_path_flips(outgoing, stride, bone_count));
  }
  // A whole-body turn can pass 180 degrees during the crossfade.
  // Keep the same rotation path across frames, as for the other layers.
  auto const flips = layer_flips(
      request, LayerSlot::Transition, request.layers.primary.clip_id, pose, outgoing);
  lerp_local_pose_by_region(pose,
                            outgoing,
                            bone_count,
                            std::clamp(transition.upper_body_weight, 0.0F, 1.0F),
                            std::clamp(transition.lower_body_weight, 0.0F, 1.0F),
                            profile,
                            flips);
}

void blend_overlay(const LayeredPose& request, LocalPose& pose) {
  auto const& overlay = request.layers.overlay;
  auto const* const profile = request.blend_profile;
  auto const bone_count = request.bone_count;
  LocalPose layer{};
  if (!sample_local_pose(*request.blob, overlay, bone_count, layer)) {
    return;
  }
  if (overlay.overlay_mode == PlaybackLayerMode::LegsOverlay && profile != nullptr &&
      profile->fit_stride != nullptr) {
    // The draw transform is grounded for the action. Express the feet
    // relative to the same floor without moving the traced weapon.
    float const floor = blend_stride(layer, overlay, bone_count);
    profile->fit_stride(std::span(pose).first(bone_count),
                        std::span(layer).first(bone_count),
                        contact_y_for_playback(request.layers.primary) - floor);
  }
  auto const flips =
      layer_flips(request, LayerSlot::Overlay, overlay.clip_id, pose, layer);
  auto const bones = overlay_bones(overlay.overlay_mode, profile);
  lerp_local_pose(
      pose, layer, bone_count, request.layers.overlay_weight, &bones, flips);
}

} // namespace

auto overlay_bones(PlaybackLayerMode mode,
                   const Render::Creature::SkeletonBlendProfile* profile) noexcept
    -> BoneMask {
  if (profile == nullptr) {
    return {};
  }
  switch (mode) {
  case PlaybackLayerMode::ArmsOverlay:
    return profile->arms;
  case PlaybackLayerMode::LegsOverlay:
    return profile->legs;
  case PlaybackLayerMode::UpperBodyAndLegsOverlay:
    return BoneMask{profile->upper_body.bits() | profile->legs.bits()};
  case PlaybackLayerMode::SeatOverlay:
    return BoneMask{~profile->upper_body.bits()};
  default:
    return profile->upper_body;
  }
}

void compose_palette(const LayeredPose& request, BonePaletteArray& out) {
  auto const& layers = request.layers;
  LocalPose pose{};
  if (!sample_local_pose(*request.blob, layers.primary, request.bone_count, pose)) {
    return;
  }
  if (layers.full_body_weight > 0.0F) {
    blend_full_body(request, pose);
  }
  // A seat belongs to the stance a transition leads into: he gets on with his legs
  // where the climb left them. Any other overlay plays over the transition.
  bool const seated = layers.seated();
  if (seated) {
    blend_overlay(request, pose);
  }
  if (layers.transition.active()) {
    blend_transition(request, pose);
  }
  if (layers.overlay_weight > 0.0F && !seated) {
    blend_overlay(request, pose);
  }
  if (request.blend_profile != nullptr &&
      request.blend_profile->turn_trunk != nullptr) {
    request.blend_profile->turn_trunk(std::span(pose).first(request.bone_count),
                                      layers.trunk_turn_degrees);
  }
  // Last, so a blow shows at once whatever the clips are still blending.
  if (request.blend_profile != nullptr &&
      request.blend_profile->bend_trunk != nullptr) {
    request.blend_profile->bend_trunk(std::span(pose).first(request.bone_count),
                                      layers.trunk_give_degrees);
  }
  if (layers.floor.y() > 0.0F && request.blend_profile != nullptr &&
      request.blend_profile->fit_feet != nullptr) {
    request.blend_profile->fit_feet(std::span(pose).first(request.bone_count),
                                    layers.floor);
  }
  skin_palette_from_local_pose(*request.blob, pose, request.bone_count, out);
}

} // namespace creature_pipeline_detail

} // namespace Render::Creature::Pipeline
