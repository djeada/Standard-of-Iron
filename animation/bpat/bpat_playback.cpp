#include "bpat_playback.h"

#include <algorithm>
#include <cmath>

#include "animation/playback_manifest.h"
#include "bpat_format.h"
#include "bpat_registry.h"

namespace Render::Creature::Pipeline {

auto normalize_bpat_phase(float phase, bool loops) noexcept -> float {
  return Animation::normalize_clip_phase(phase, loops);
}

auto resolve_bpat_playback(const Render::Creature::Bpat::BpatBlob* blob,
                           std::uint16_t clip_id,
                           float phase) noexcept -> ResolvedClipPlayback {
  ResolvedClipPlayback resolved{};
  if (blob == nullptr || clip_id == k_invalid_bpat_clip ||
      clip_id >= blob->clip_count()) {
    return resolved;
  }

  auto const clip = blob->clip(clip_id);
  if (clip.frame_count == 0U) {
    return resolved;
  }

  float const normalized_phase =
      normalize_bpat_phase(phase, static_cast<unsigned int>(clip.loops) != 0U);
  // One-shots bake both endpoints. Only loops have an extra interval
  // from the last sample back to the first.
  auto const intervals = clip.loops ? clip.frame_count : clip.frame_count - 1U;
  float const frame_position =
      !clip.loops && normalized_phase >= std::nextafter(1.0F, 0.0F)
          ? static_cast<float>(intervals)
          : normalized_phase * static_cast<float>(intervals);
  int frame_idx = static_cast<int>(std::floor(frame_position));
  frame_idx = std::clamp(frame_idx, 0, static_cast<int>(clip.frame_count) - 1);
  float frame_lerp =
      std::clamp(frame_position - static_cast<float>(frame_idx), 0.0F, 1.0F);

  auto next_frame_idx = static_cast<std::uint32_t>(frame_idx);
  if (clip.frame_count > 1U) {
    if (static_cast<std::uint32_t>(frame_idx) + 1U < clip.frame_count) {
      next_frame_idx = static_cast<std::uint32_t>(frame_idx) + 1U;
    } else if (static_cast<unsigned int>(clip.loops) != 0U) {
      next_frame_idx = 0U;
    } else {
      frame_lerp = 0.0F;
    }
  } else {
    frame_lerp = 0.0F;
  }

  resolved.blob = blob;
  resolved.clip_id = clip_id;
  resolved.frame_count = clip.frame_count;
  resolved.loops = static_cast<unsigned int>(clip.loops) != 0U;
  resolved.normalized_phase = normalized_phase;
  resolved.frame_in_clip = static_cast<std::uint32_t>(frame_idx);
  resolved.global_frame = clip.frame_offset + resolved.frame_in_clip;
  resolved.next_frame_in_clip = next_frame_idx;
  resolved.next_global_frame = clip.frame_offset + resolved.next_frame_in_clip;
  resolved.frame_lerp = frame_lerp;
  return resolved;
}

auto resolve_bpat_playback(std::uint32_t species_id,
                           std::uint16_t clip_id,
                           float phase) noexcept -> ResolvedClipPlayback {
  auto const* blob = Render::Creature::Bpat::BpatRegistry::instance().blob(species_id);
  return resolve_bpat_playback(blob, clip_id, phase);
}

auto clip_marker_set(std::uint32_t species_id,
                     std::uint16_t clip_id) noexcept -> ClipMarkerSet {
  auto const* blob = Render::Creature::Bpat::BpatRegistry::instance().blob(species_id);
  if (blob == nullptr || clip_id == k_invalid_bpat_clip ||
      clip_id >= blob->clip_count()) {
    return {};
  }
  auto const view = blob->clip(clip_id);
  ClipMarkerSet markers{};
  markers.anticipation_start = view.marker_anticipation_start;
  markers.weapon_release = view.marker_weapon_release;
  markers.contact = view.marker_contact;
  markers.recover_unlocked = view.marker_recover_unlocked;
  markers.exit_safe = view.marker_exit_safe;
  return markers;
}

auto clip_marker_phase(std::uint32_t species_id,
                       std::uint16_t clip_id,
                       ClipMarker marker) noexcept -> std::optional<float> {
  auto const markers = clip_marker_set(species_id, clip_id);
  float phase = -1.0F;
  switch (marker) {
  case ClipMarker::AnticipationStart:
    phase = markers.anticipation_start;
    break;
  case ClipMarker::WeaponRelease:
    phase = markers.weapon_release;
    break;
  case ClipMarker::Contact:
    phase = markers.contact;
    break;
  case ClipMarker::RecoverUnlocked:
    phase = markers.recover_unlocked;
    break;
  case ClipMarker::ExitSafe:
    phase = markers.exit_safe;
    break;
  }
  if (phase < 0.0F) {
    return std::nullopt;
  }
  return phase;
}

auto blend_weight_bucket(float weight) noexcept -> std::uint8_t {
  return static_cast<std::uint8_t>(std::clamp(weight, 0.0F, 1.0F) * 15.99F);
}

} // namespace Render::Creature::Pipeline
