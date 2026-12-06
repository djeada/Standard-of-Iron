#include <utility>

#include "unit_layout_style_tables.h"

namespace Game::Formation::style_tables {

void register_carthage_styles(std::vector<UnitLayoutStyle>& out) {
  {
    auto style = make_style("carthage.close_order_infantry", UnitLayoutShape::Ranks);
    style.lateral_spacing_scale = 1.00F;
    style.depth_spacing_scale = 1.02F;
    style.rank_stagger = 0.26F;
    style.rank_echelon = 0.0F;
    style.rank_arc = 0.45F;
    style.rear_rank_loosening = 0.07F;
    style.file_grouping = 2.0F;
    style.group_gap = 0.29F;
    style.group_depth_stagger = 0.09F;
    style.lateral_jitter = 0.045F;
    style.depth_jitter = 0.042F;
    style.rear_jitter_gain = 0.4F;
    style.facing_jitter_degrees = 6.5F;
    style.min_separation_scale = 0.55F;
    out.push_back(style);
  }
  {
    auto style = make_style("carthage.shield_wall", UnitLayoutShape::Arc);
    style.lateral_spacing_scale = 0.96F;
    style.depth_spacing_scale = 0.88F;
    style.rank_stagger = 0.20F;
    style.rank_echelon = 0.0F;
    style.rank_arc = 0.40F;
    style.front_rank_tightening = 0.10F;
    style.file_grouping = 2.0F;
    style.group_gap = 0.20F;
    style.group_depth_stagger = 0.10F;
    style.lateral_jitter = 0.045F;
    style.depth_jitter = 0.04F;
    style.facing_jitter_degrees = 3.0F;
    style.min_separation_scale = 0.62F;
    out.push_back(style);
  }
  {
    auto style = make_style("carthage.spear_ranks", UnitLayoutShape::Ranks);
    style.lateral_spacing_scale = 1.00F;
    style.depth_spacing_scale = 1.12F;
    style.weapon_clearance = 0.03F;
    style.rank_stagger = 0.30F;
    style.rank_echelon = 0.0F;
    style.rank_arc = 0.38F;
    style.file_grouping = 2.0F;
    style.group_gap = 0.28F;
    style.group_depth_stagger = 0.10F;
    style.lateral_jitter = 0.045F;
    style.depth_jitter = 0.04F;
    style.facing_jitter_degrees = 6.0F;
    style.min_separation_scale = 0.56F;
    out.push_back(style);
  }
  {
    auto style = make_style("carthage.spear_brace", UnitLayoutShape::Ranks);
    style.lateral_spacing_scale = 0.98F;
    style.depth_spacing_scale = 1.16F;
    style.weapon_clearance = 0.05F;
    style.rank_stagger = 0.18F;
    style.rank_echelon = 0.0F;
    style.rank_arc = 0.22F;
    style.file_grouping = 0.0F;
    style.group_gap = 0.0F;
    style.lateral_jitter = 0.05F;
    style.depth_jitter = 0.045F;
    style.facing_jitter_degrees = 3.0F;
    style.min_separation_scale = 0.60F;
    out.push_back(style);
  }
  {
    auto style = make_style("carthage.loose_order_ranged", UnitLayoutShape::LooseOrder);
    style.lateral_spacing_scale = 1.33F;
    style.depth_spacing_scale = 1.18F;
    style.rank_stagger = 0.32F;
    style.rank_arc = 0.34F;
    style.rear_rank_loosening = 0.04F;
    style.lateral_jitter = 0.045F;
    style.depth_jitter = 0.042F;
    style.rear_jitter_gain = 0.3F;
    style.facing_jitter_degrees = 10.5F;
    style.min_separation_scale = 0.65F;
    out.push_back(style);
  }
  {
    auto style = make_style("carthage.marching_column", UnitLayoutShape::Column);
    style.column_files = 3.0F;
    style.lateral_spacing_scale = 1.12F;
    style.depth_spacing_scale = 1.08F;
    style.rank_stagger = 0.30F;
    style.lateral_jitter = 0.11F;
    style.depth_jitter = 0.10F;
    style.facing_jitter_degrees = 6.0F;
    style.min_separation_scale = 0.54F;
    out.push_back(style);
  }
  {
    auto style = make_style("carthage.cavalry_wedge", UnitLayoutShape::Wedge);
    style.lateral_spacing_scale = 1.42F;
    style.depth_spacing_scale = 1.75F;
    style.wedge_growth = 2.0F;
    style.wedge_slope = 0.10F;
    style.rank_stagger = 0.0F;
    style.rank_echelon = 0.0F;
    style.file_grouping = 2.0F;
    style.group_gap = 0.20F;
    style.group_depth_stagger = 0.05F;
    style.lateral_jitter = 0.04F;
    style.depth_jitter = 0.035F;
    style.facing_jitter_degrees = 7.0F;
    style.min_separation_scale = 0.68F;
    out.push_back(style);
  }
  {
    auto style = make_style("carthage.cavalry_line", UnitLayoutShape::Ranks);
    style.lateral_spacing_scale = 1.34F;
    style.depth_spacing_scale = 1.30F;
    style.rank_stagger = 0.26F;
    style.rank_arc = 0.30F;
    style.file_grouping = 2.0F;
    style.group_gap = 0.36F;
    style.group_depth_stagger = 0.28F;
    style.lateral_jitter = 0.12F;
    style.depth_jitter = 0.10F;
    style.facing_jitter_degrees = 8.0F;
    style.min_separation_scale = 0.52F;
    out.push_back(style);
  }
  {
    auto style = make_style("carthage.cavalry_loose", UnitLayoutShape::LooseOrder);
    style.lateral_spacing_scale = 1.48F;
    style.depth_spacing_scale = 1.76F;
    style.rank_stagger = 0.40F;
    style.rank_arc = 0.18F;
    style.lateral_jitter = 0.055F;
    style.depth_jitter = 0.045F;
    style.facing_jitter_degrees = 8.0F;
    style.min_separation_scale = 0.66F;
    out.push_back(style);
  }
  {
    auto style = make_style("carthage.beast_spread", UnitLayoutShape::Ranks);
    style.lateral_spacing_scale = 2.10F;
    style.depth_spacing_scale = 1.60F;
    style.rank_stagger = 0.40F;
    style.rank_echelon = 0.0F;
    style.rank_arc = 0.30F;
    style.lateral_jitter = 0.10F;
    style.depth_jitter = 0.09F;
    style.facing_jitter_degrees = 6.0F;
    style.min_separation_scale = 0.78F;
    out.push_back(style);
  }
}

} // namespace Game::Formation::style_tables
