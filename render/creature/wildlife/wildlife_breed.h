#pragma once

#include <algorithm>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

#include "animation/clip_manifest.h"
#include "render/creature/bake/creature_bake_recipe.h"
#include "render/creature/pipeline/creature_asset.h"
#include "render/creature/pipeline/creature_visual_definition.h"
#include "render/creature/pipeline/species_contract.h"
#include "render/creature/schema/mesh_graph.h"
#include "render/creature/wildlife/wildlife_anatomy.h"
#include "render/creature/wildlife/wildlife_stride.h"

namespace Render::Wildlife {

struct Clip {
  Animation::StateId state{Animation::StateId::Idle};
  Render::Creature::BakeClipDescriptor desc{};
  auto (*at)(float phase) -> Posture{nullptr};
  // Set on clips that travel; their phase follows the ground covered.
  const Gait* gait{nullptr};
  // Fraction of the clip at which a strike lands, or negative.
  float contact{-1.0F};

  [[nodiscard]] constexpr auto seconds() const noexcept -> float {
    return static_cast<float>(desc.frame_count) / desc.fps;
  }
};

// A breed's clips must sit in the order the animation tables index them by.
[[nodiscard]] constexpr auto
clips_follow(std::span<const Clip> clips,
             std::span<const Animation::StateId> states) noexcept -> bool {
  return std::equal(
      clips.begin(),
      clips.end(),
      states.begin(),
      states.end(),
      [](const Clip& clip, Animation::StateId state) { return clip.state == state; });
}

enum class SkinDetail : std::uint8_t {
  Full,
  Minimal
};

// Everything that makes one species of animal different from another. The rest of the
// pipeline is derived from this row by `breed_assets`.
struct Breed {
  std::string_view name{};
  std::uint32_t bpat_species{0U};
  Render::Creature::Pipeline::CreatureKind kind{};
  Render::Creature::Pipeline::CreatureAssetId asset{0U};
  std::uint8_t role_count{0U};
  const Anatomy* anatomy{nullptr};
  std::span<const Clip> clips{};
  auto (*skin)(SkinDetail) -> std::vector<Render::Creature::Quadruped::MeshNode>{
                               nullptr};

  [[nodiscard]] auto clip(Animation::StateId state) const noexcept -> const Clip*;
  [[nodiscard]] auto pose(const Clip& clip, float phase) const -> RigPose;
};

struct BreedAssets {
  const Breed* breed{nullptr};
  const Render::Creature::CreatureBakeRecipe* recipe{nullptr};
  const Render::Creature::Pipeline::CreatureVisualDefinition* visual{nullptr};
  const Render::Creature::Pipeline::SpeciesContract* contract{nullptr};
};

[[nodiscard]] auto breed_assets() noexcept -> std::span<const BreedAssets>;

[[nodiscard]] auto breed_assets(Render::Creature::Pipeline::CreatureKind kind) noexcept
    -> const BreedAssets&;

void initialize_wildlife_assets();

extern const Breed k_sheep_breed;
extern const Breed k_wolf_breed;
extern const Breed k_monkey_breed;

} // namespace Render::Wildlife
