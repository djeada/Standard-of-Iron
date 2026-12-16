#pragma once

#include <cstdint>
#include <span>
#include <string_view>

#include "render/creature/bake/creature_bake_recipe.h"
#include "render/creature/schema/creature_runtime_manifest.h"

namespace Render::Humanoid {

enum class BakeProfile : std::uint8_t {
  Default,
  SwordReady,
  SpearReady,
  Skeleton,
  Caster,
  StaveCaster
};

[[nodiscard]] auto humanoid_runtime_manifest(BakeProfile profile) noexcept
    -> const Render::Creature::CreatureRuntimeManifest&;

[[nodiscard]] auto humanoid_bake_recipe(BakeProfile profile) noexcept
    -> const Render::Creature::CreatureBakeRecipe&;

[[nodiscard]] auto humanoid_bake_profiles() noexcept -> std::span<const BakeProfile>;

// Degrees a clip turns the whole body about +Y at `phase` (rpg_sword_spin's
// pirouette); zero for every other clip. Checks made in the body's own frame
// rotate the baked palette back by this.
[[nodiscard]] auto baked_body_turn_degrees(std::string_view clip_name,
                                           float phase) noexcept -> float;

} // namespace Render::Humanoid
