#pragma once

#include <QMatrix4x4>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace Render::GL {

struct RenderArchetype;

}

namespace Render::Creature {

// The top two bits of a vertex role byte say how its colour is finished. The
// shaders read the same values in character_shading.glsl.
inline constexpr std::uint8_t k_role_blade_glow_flag = 0x80U;
inline constexpr std::uint8_t k_role_polished_metal_flag = 0xC0U;

struct AttachmentDrapeBlend {
  bool enabled{false};
  std::uint16_t pelvis_bone{0};
  std::uint16_t leg_l_bone{0};
  std::uint16_t leg_r_bone{0};
  float top_y{0.0F};
  float bottom_y{0.0F};

  float leg_share{0.0F};
  // Added at the hips, so the middle of a skirt can lag behind its sides.
  float leg_share_at_side{0.0F};
  float leg_crossfade_half_width{0.1F};
};

// A socket fixes where equipment goes. Its grip describes how the fingers
// should surround it. Wrist accessories can leave the hand free.
enum class AttachmentGrip : std::uint8_t {
  Upright,
  Crossbar,
  Spear,
  None,
  Bow
};

struct BowAttachment {
  enum class Part : std::uint8_t {
    None,
    Limbs,
    String,
    Arrow
  };
  Part part{Part::None};
  float brace{0.0F};
  float half_height{0.0F};

  auto operator==(const BowAttachment&) const -> bool = default;
};

struct StaticAttachmentSpec {
  static constexpr std::size_t k_palette_slot_count = 8;

  const Render::GL::RenderArchetype* archetype{nullptr};

  std::uint16_t socket_bone_index{0};

  QMatrix4x4 local_offset{};

  std::array<std::uint8_t, k_palette_slot_count> palette_role_remap{};

  std::uint8_t override_color_role{0};
  AttachmentGrip grip{AttachmentGrip::Upright};

  float uniform_scale{1.0F};

  std::uint32_t material_id{0};

  AttachmentDrapeBlend drape{};
  BowAttachment bow{};

  // Optional second socket for a strap. Mesh V runs from the primary
  // socket (0) to this socket (1), including the inside surface and edges.
  std::optional<std::uint16_t> span_end_bone{};
};

[[nodiscard]] auto
static_attachment_hash(const StaticAttachmentSpec& spec) noexcept -> std::uint64_t;

[[nodiscard]] auto static_attachments_hash(const StaticAttachmentSpec* attachments,
                                           std::size_t count) noexcept -> std::uint64_t;

[[nodiscard]] auto
static_attachment_equal(const StaticAttachmentSpec& a,
                        const StaticAttachmentSpec& b) noexcept -> bool;

} // namespace Render::Creature
