#pragma once

#include <QMatrix4x4>
#include <QVector3D>

#include <cstdint>
#include <iosfwd>
#include <ostream>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "bpat_format.h"

namespace Render::Creature::Bpat {

struct ClipDescriptor {
  std::string name;
  std::uint32_t frame_count{0U};
  float fps{30.0F};
  bool loops{true};
  // His feet find the ground. Without it whoever plays the clip places the body.
  bool supplies_ground_contact{true};

  float marker_anticipation_start{-1.0F};
  float marker_weapon_release{-1.0F};
  float marker_contact{-1.0F};
  float marker_recover_unlocked{-1.0F};
  float marker_exit_safe{-1.0F};

  std::uint16_t variant_family{0U};
  std::uint8_t variant_ordinal{0U};
};

struct SocketDescriptor {
  std::string name;
  std::uint32_t anchor_bone{0U};
  QVector3D local_offset{};
};

class BpatWriter {
public:
  BpatWriter(std::uint32_t species_id, std::uint32_t bone_count) noexcept;

  void add_clip(ClipDescriptor desc);
  void add_socket(SocketDescriptor desc);

  void append_clip_palettes(std::span<const QMatrix4x4> palette_frames);

  void append_clip_socket_transforms(std::span<const QMatrix4x4> socket_frames);

  void append_clip_contacts(std::span<const BpatFrameContact> contacts);

  void set_bind_palette(std::span<const QMatrix4x4> bind_palette);

  void set_bone_parents(std::span<const std::uint8_t> parents);

  [[nodiscard]] auto write(std::ostream& out) const -> bool;

  [[nodiscard]] auto species_id() const noexcept -> std::uint32_t {
    return m_species_id;
  }
  [[nodiscard]] auto bone_count() const noexcept -> std::uint32_t {
    return m_bone_count;
  }
  [[nodiscard]] auto frame_total() const noexcept -> std::uint32_t {
    return m_frame_total;
  }

private:
  struct PendingClip {
    ClipDescriptor desc;
    std::uint32_t frame_offset{0U};
    bool palette_appended{false};
    bool sockets_appended{false};
    bool contacts_appended{false};
  };

  std::uint32_t m_species_id;
  std::uint32_t m_bone_count;
  std::uint32_t m_frame_total{0U};
  std::vector<PendingClip> m_clips{};
  std::vector<SocketDescriptor> m_sockets{};
  std::vector<float> m_palette_floats{};
  std::vector<float> m_socket_floats{};
  std::vector<BpatFrameContact> m_contacts{};
  std::vector<float> m_bind_palette_floats{};
  std::vector<std::uint8_t> m_bone_parents{};
};

} // namespace Render::Creature::Bpat
