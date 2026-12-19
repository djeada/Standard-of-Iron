#pragma once

#include <QVector3D>

#include <span>

#include "game/core/component_economy.h"
#include "render/entity/building_archetype_desc.h"

namespace Render::GL {

inline constexpr int k_farm_render_stage_count = 5;
static_assert(k_farm_render_stage_count == Engine::Core::k_farm_growth_stage_count);

struct FarmFieldPalette {
  QVector3D soil{0.34F, 0.27F, 0.19F};
  QVector3D soil_dark{0.24F, 0.19F, 0.14F};
  QVector3D soil_light{0.43F, 0.35F, 0.25F};
  QVector3D sprout{0.39F, 0.724F, 0.161F};
  QVector3D leaf{0.21F, 0.546F, 0.111F};
  QVector3D leaf_dark{0.063F, 0.337F, 0.103F};
  QVector3D stalk_green{0.398F, 0.627F, 0.14F};
  QVector3D stalk_gold{0.817F, 0.548F, 0.15F};
  QVector3D stalk_gold_dark{0.40F, 0.33F, 0.15F};
  QVector3D head_green{0.70F, 0.75F, 0.33F};
  QVector3D head_gold{0.963F, 0.669F, 0.173F};
  QVector3D head_gold_light{0.999F, 0.864F, 0.388F};
  QVector3D head_gold_dark{0.70F, 0.44F, 0.15F};
  QVector3D awn{1.0F, 0.87F, 0.51F};
  QVector3D stubble{0.76F, 0.57F, 0.28F};
  QVector3D ash{0.16F, 0.14F, 0.12F};
};

struct FarmFieldClearing {
  QVector3D center;
  float radius;
};

struct FarmFieldSpec {
  QVector3D center{0.0F, 0.0F, 0.0F};
  float half_x{0.90F};
  float half_z{0.62F};
  float ground_y{0.0F};
  int rows{7};
  int stalks_per_row{15};
  int seed{7};
  bool rows_along_x{true};
  bool worker_clearings{false};
  std::span<const FarmFieldClearing> clearings{};
};

void add_farm_field(BuildingArchetypeDesc& desc,
                    const FarmFieldSpec& spec,
                    const FarmFieldPalette& palette,
                    int stage);

void add_granary_front(BuildingArchetypeDesc& desc,
                       const QVector3D& doorstep,
                       const QVector3D& boards,
                       const QVector3D& timber);

void add_farm_scarecrow(BuildingArchetypeDesc& desc,
                        const QVector3D& base,
                        const QVector3D& timber,
                        const QVector3D& cloth,
                        const QVector3D& straw);

} // namespace Render::GL
