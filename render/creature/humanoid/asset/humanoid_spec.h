#pragma once

#include <QMatrix4x4>
#include <QVector3D>

#include <array>
#include <cstdint>
#include <span>

#include "render/creature/humanoid/runtime/body_frame_resolver.h"
#include "render/creature/humanoid/schema/skeleton_schema.h"
#include "render/creature/part_graph.h"

namespace Render::GL {
struct HumanoidVariant;
struct HumanoidPose;
class Mesh;
class ISubmitter;
} // namespace Render::GL

namespace Render::Creature {
struct CreatureSpec;
}

namespace Render::Creature::Pipeline {}

namespace Render::Humanoid {

inline constexpr float k_slinger_head_scale = 0.90F;
inline constexpr float k_slinger_shoulder_scale = 0.84F;

// Seat the head just above the lowered neckline. The face, ears, hair
// and any headwear must all use the same head-local transform.
inline constexpr float k_woman_head_scale = 1.13F;
inline constexpr QVector3D k_woman_head_offset{0.0F, -0.011F, 0.003F};

inline auto woman_head_fit(const QMatrix4x4& head_bind) -> QMatrix4x4 {
  auto model = head_bind;
  model.translate(k_woman_head_offset);
  model.scale(k_woman_head_scale);
  return model * head_bind.inverted();
}

// Shared by the skinned tunic and garments worn over it. Heights are
// measured from the spine pivot in the bind pose.
inline constexpr float k_tunic_waist = 0.080F;
inline constexpr float k_tunic_chest = 0.340F;

inline constexpr std::size_t k_humanoid_role_count = 8;
inline constexpr std::uint8_t k_humanoid_leather_role = 3;
inline constexpr std::uint8_t k_humanoid_leather_dark_role = 4;
inline constexpr std::uint8_t k_humanoid_wood_role = 5;
inline constexpr std::uint8_t k_humanoid_metal_role = 6;
inline constexpr std::uint8_t k_humanoid_cloth_dark_role = 7;
inline constexpr std::uint8_t k_humanoid_hair_role = 8;

// Roles 1..32 index the instance palette. The skinned mesh carries a role byte,
// but no per-primitive RGB. Use fixed materials above the palette and below the
// weapon glow flag (0x80) for parts that must never inherit skin or team colours.
// Keep in sync with character_surfaces.glsl.
inline constexpr std::uint8_t k_skeleton_bone_role = 0x40;
inline constexpr std::uint8_t k_skeleton_cavity_role = 0x41;
inline constexpr std::uint8_t k_skeleton_ember_role = 0x42;

[[nodiscard]] auto
humanoid_creature_spec() noexcept -> const Render::Creature::CreatureSpec&;

[[nodiscard]] auto
skeleton_humanoid_creature_spec() noexcept -> const Render::Creature::CreatureSpec&;

[[nodiscard]] auto humanoid_creature_spec_for_body_variant(
    std::uint8_t body_variant) noexcept -> const Render::Creature::CreatureSpec*;

void apply_skeleton_proportion_pose(Render::GL::HumanoidPose& io_pose) noexcept;

auto humanoid_bind_palette() noexcept -> std::span<const QMatrix4x4>;

[[nodiscard]] auto
humanoid_bind_body_frames() noexcept -> const Render::GL::BodyFrames&;

void fill_humanoid_role_colors(
    const Render::GL::HumanoidVariant& variant,
    std::array<QVector3D, k_humanoid_role_count>& out_roles) noexcept;

} // namespace Render::Humanoid
