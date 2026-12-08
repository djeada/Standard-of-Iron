#include "weapon_trace_baked.h"

#include <QMatrix4x4>
#include <QVector4D>

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <string_view>

#include "../../../animation/clip_manifest.h"
#include "animation/bpat/bpat_format.h"
#include "animation/bpat/bpat_playback.h"
#include "animation/bpat/bpat_reader.h"
#include "animation/bpat/bpat_registry.h"
#include "animation/rig/issue_weapons.h"

namespace Game::Systems::CombatActions {

namespace {

struct SampledSocketFrame {
  bool valid{false};
  QMatrix4x4 transform;
};

[[nodiscard]] auto
matrix_from_socket_row(std::span<const float> row) -> SampledSocketFrame {
  SampledSocketFrame frame;
  if (row.size() < Render::Creature::Bpat::k_socket_matrix_floats) {
    return frame;
  }

  std::array<float, 16> full{};
  for (int row_idx = 0; row_idx < 3; ++row_idx) {
    for (int col = 0; col < 4; ++col) {
      full[(row_idx * 4) + col] = row[(row_idx * 4) + col];
    }
  }
  full[15] = 1.0F;
  frame.transform = QMatrix4x4(full.data());
  frame.valid = true;
  return frame;
}

[[nodiscard]] auto
blend_vector(const QVector3D& from, const QVector3D& to, float t) -> QVector3D {
  return from + (to - from) * t;
}

[[nodiscard]] auto interpolate_socket_transform(const QMatrix4x4& from,
                                                const QMatrix4x4& to,
                                                float t) -> QMatrix4x4 {
  t = std::clamp(t, 0.0F, 1.0F);
  QVector3D const right = normalized_or(
      blend_vector(from.column(0).toVector3D(), to.column(0).toVector3D(), t),
      from.column(0).toVector3D());
  QVector3D const up = normalized_or(
      blend_vector(from.column(1).toVector3D(), to.column(1).toVector3D(), t),
      from.column(1).toVector3D());
  QVector3D const forward = normalized_or(
      blend_vector(from.column(2).toVector3D(), to.column(2).toVector3D(), t),
      from.column(2).toVector3D());
  QVector3D const origin =
      blend_vector(from.column(3).toVector3D(), to.column(3).toVector3D(), t);

  QMatrix4x4 blended;
  blended.setColumn(0, QVector4D(right, 0.0F));
  blended.setColumn(1, QVector4D(up, 0.0F));
  blended.setColumn(2, QVector4D(forward, 0.0F));
  blended.setColumn(3, QVector4D(origin, 1.0F));
  return blended;
}

[[nodiscard]] auto find_socket_index(const Render::Creature::Bpat::BpatBlob& blob,
                                     std::string_view preferred_name,
                                     std::string_view fallback_name) -> std::uint32_t {
  auto find_by_name = [&](std::string_view name) -> std::uint32_t {
    for (std::uint32_t i = 0U; i < blob.socket_count(); ++i) {
      if (blob.socket(i).name == name) {
        return i;
      }
    }
    return blob.socket_count();
  };

  std::uint32_t const index = find_by_name(preferred_name);
  if (index < blob.socket_count()) {
    return index;
  }
  return find_by_name(fallback_name);
}

[[nodiscard]] auto find_socket_index(const Render::Creature::Bpat::BpatBlob& blob,
                                     std::string_view name) -> std::uint32_t {
  for (std::uint32_t i = 0U; i < blob.socket_count(); ++i) {
    if (blob.socket(i).name == name) {
      return i;
    }
  }
  return blob.socket_count();
}

[[nodiscard]] auto
sample_interpolated_socket_frame(const Render::Creature::Bpat::BpatBlob& blob,
                                 std::uint16_t clip_id,
                                 std::uint32_t socket_index,
                                 float normalized_time) -> SampledSocketFrame {
  auto const playback = Render::Creature::Pipeline::resolve_bpat_playback(
      &blob, clip_id, normalized_time);
  if (!playback.valid() || socket_index >= blob.socket_count()) {
    return {};
  }

  auto const current =
      matrix_from_socket_row(blob.socket_matrix(playback.global_frame, socket_index));
  if (!current.valid) {
    return {};
  }

  if (playback.next_global_frame == playback.global_frame ||
      playback.frame_lerp <= 1.0e-5F) {
    return current;
  }

  auto const next = matrix_from_socket_row(
      blob.socket_matrix(playback.next_global_frame, socket_index));
  if (!next.valid) {
    return current;
  }

  return {
      .valid = true,
      .transform = interpolate_socket_transform(
          current.transform, next.transform, playback.frame_lerp),
  };
}

[[nodiscard]] auto socket_direction(const QMatrix4x4& socket,
                                    const QVector3D& local_direction) -> QVector3D {
  return normalized_or(socket.column(0).toVector3D() * local_direction.x() +
                           socket.column(1).toVector3D() * local_direction.y() +
                           socket.column(2).toVector3D() * local_direction.z(),
                       QVector3D(0.0F, 1.0F, 0.0F));
}

struct BakedClip {
  const Render::Creature::Bpat::BpatBlob* blob{nullptr};
  std::uint16_t clip_id{Animation::k_unmapped_clip};
};

// The clip the action is drawn with, in the blob of the body that carries
// that kind of weapon.
[[nodiscard]] auto
baked_clip_of(const CombatActionDefinition& definition) -> BakedClip {
  std::uint16_t const clip = drawn_clip(definition);
  if (clip == Animation::k_unmapped_clip) {
    return {};
  }
  return {.blob = Render::Creature::Bpat::BpatRegistry::instance().blob(
              definition.weapon_family == WeaponFamily::Spear
                  ? Render::Creature::Bpat::k_species_humanoid_spear
                  : Render::Creature::Bpat::k_species_humanoid_sword),
          .clip_id = clip};
}

// A weapon baked as two sockets along it. The nearer one sits `near_from_grip`
// along the weapon from the hand, behind it if negative.
[[nodiscard]] auto weapon_between_sockets(const BakedClip& clip,
                                          std::string_view near_socket,
                                          std::string_view far_socket,
                                          float near_from_grip,
                                          float previous,
                                          float current) -> WeaponSweep {
  WeaponSweep sweep;
  std::uint32_t const near_index = find_socket_index(*clip.blob, near_socket);
  std::uint32_t const far_index = find_socket_index(*clip.blob, far_socket);
  if (near_index >= clip.blob->socket_count() ||
      far_index >= clip.blob->socket_count()) {
    return sweep;
  }
  auto held_at = [&](float time, HeldWeapon& held) {
    auto const near_frame =
        sample_interpolated_socket_frame(*clip.blob, clip.clip_id, near_index, time);
    auto const far_frame =
        sample_interpolated_socket_frame(*clip.blob, clip.clip_id, far_index, time);
    if (!near_frame.valid || !far_frame.valid) {
      return false;
    }
    QVector3D const from = near_frame.transform.column(3).toVector3D();
    held.along = normalized_or(far_frame.transform.column(3).toVector3D() - from,
                               QVector3D(0.0F, 0.0F, 1.0F));
    held.grip = from - held.along * near_from_grip;
    return true;
  };
  sweep.valid = held_at(previous, sweep.previous) && held_at(current, sweep.current);
  sweep.source = WeaponTraceSegmentSource::BakedSocket;
  return sweep;
}

// A clip baked before blades had sockets of their own: the blade lies along
// the grip.
[[nodiscard]] auto weapon_along_grip_socket(const BakedClip& clip,
                                            float previous,
                                            float current) -> WeaponSweep {
  WeaponSweep sweep;
  std::uint32_t const socket_index = find_socket_index(*clip.blob, "grip_r", "hand_r");
  if (socket_index >= clip.blob->socket_count()) {
    return sweep;
  }
  QVector3D const blade_axis_local = QVector3D(0.02F, 0.97F, 0.0F).normalized();
  auto held_at = [&](float time, HeldWeapon& held) {
    auto const socket =
        sample_interpolated_socket_frame(*clip.blob, clip.clip_id, socket_index, time);
    if (!socket.valid) {
      return false;
    }
    held.grip = socket.transform.column(3).toVector3D();
    held.along = socket_direction(socket.transform, blade_axis_local);
    return true;
  };
  sweep.valid = held_at(previous, sweep.previous) && held_at(current, sweep.current);
  sweep.source = WeaponTraceSegmentSource::BakedSocket;
  return sweep;
}

} // namespace

auto sample_baked_sword_sweep(const CombatActionDefinition& definition,
                              float previous,
                              float current) -> WeaponSweep {
  auto const clip = baked_clip_of(definition);
  if (clip.blob == nullptr) {
    return {};
  }
  auto const blade =
      weapon_between_sockets(clip,
                             "sword_blade_base_r",
                             "sword_blade_tip_r",
                             Animation::Rig::IssueWeapon::sword_blade_from_grip,
                             previous,
                             current);
  return blade.valid ? blade : weapon_along_grip_socket(clip, previous, current);
}

auto sample_baked_spear_sweep(const CombatActionDefinition& definition,
                              float previous,
                              float current) -> WeaponSweep {
  auto const clip = baked_clip_of(definition);
  if (clip.blob == nullptr) {
    return {};
  }
  return weapon_between_sockets(clip,
                                "spear_shaft_base_r",
                                "spear_head_tip_r",
                                -Animation::Rig::IssueWeapon::spear_butt_behind_grip,
                                previous,
                                current);
}

} // namespace Game::Systems::CombatActions
