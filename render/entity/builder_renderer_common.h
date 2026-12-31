#pragma once

#include <QVector3D>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "render/creature/archetype_variant_table.h"
#include "render/creature/humanoid/humanoid_types.h"
#include "render/creature/humanoid/schema/humanoid_proportion_profiles.h"
#include "render/creature/pipeline/creature_asset.h"
#include "render/entity/registry.h"

namespace Render::GL {

struct BuilderTools {
  Render::Creature::ArchetypeId hammer;
  Render::Creature::ArchetypeId saw;
  Render::Creature::ArchetypeId chisel;
  Render::Creature::ArchetypeId sickle;
  Render::Creature::ArchetypeId axe;
  Render::Creature::ArchetypeId pick;
};

auto builder_tool_variants(const BuilderTools& tools)
    -> Render::Creature::ArchetypeVariantTable;
auto civilian_tool_variants(Render::Creature::ArchetypeId cudgel)
    -> Render::Creature::ArchetypeVariantTable;

template <auto FillColors>
auto append_tool_colors(const void* variant,
                        QVector3D* out,
                        std::uint32_t base_count,
                        std::size_t max_count) -> std::uint32_t {
  if (variant == nullptr || out == nullptr || max_count <= base_count) {
    return base_count;
  }
  const auto& v = *static_cast<const HumanoidVariant*>(variant);
  return base_count + FillColors(v.palette, out + base_count, max_count - base_count);
}

struct BuilderStyleConfig {
  std::optional<QVector3D> cloth_color;
  std::optional<QVector3D> skin_color;
  std::optional<QVector3D> leather_color;
  std::optional<QVector3D> leather_dark_color;
  std::optional<QVector3D> metal_color;
  std::optional<QVector3D> wood_color;
  std::optional<QVector3D> apron_color;

  bool show_helmet = false;
  bool show_armor = false;
  bool show_tool_belt = true;
  bool force_beard = false;

  std::string attachment_profile;
};

void register_builder_style(std::string_view style_key,
                            const BuilderStyleConfig& style);

} // namespace Render::GL
