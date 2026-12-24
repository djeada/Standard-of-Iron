#include "building_collision_registry.h"

#include <QJsonObject>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <initializer_list>
#include <limits>
#include <map>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "../core/ambient_session.h"
#include "../core/component_gameplay.h"
#include "../core/component_structures.h"
#include "../core/wall_walk_geometry.h"
#include "../core/world.h"
#include "../units/building_body.h"
#include "../units/spawn_type.h"
#include "../util/checkpoint_values.h"
#include "../util/planar_math.h"
#include "../visuals/building_asset_key.h"
#include "../visuals/town_layout.h"
#include "building_roof.h"

namespace Game::Systems {

auto gate_tower_bodies(const BuildingFootprint& gate) -> std::array<GateTowerBody, 2> {
  constexpr float k_passage_half = Engine::Core::GateComponent::k_passage_half_width;
  constexpr float k_span_half = Engine::Core::GateComponent::k_structure_half_span;
  constexpr float k_tower_half_along = (k_span_half - k_passage_half) * 0.5F;
  constexpr float k_tower_offset = k_passage_half + k_tower_half_along;
  constexpr float k_tower_half_across = 0.6F;
  bool const along_x = gate.width >= gate.depth;
  std::array<GateTowerBody, 2> towers{};
  for (std::size_t side = 0; side < towers.size(); ++side) {
    float const sign = side == 0 ? -1.0F : 1.0F;
    towers[side] = {
        .center_x = gate.center_x + (along_x ? sign * k_tower_offset : 0.0F),
        .center_z = gate.center_z + (along_x ? 0.0F : sign * k_tower_offset),
        .half_x = along_x ? k_tower_half_along : k_tower_half_across,
        .half_z = along_x ? k_tower_half_across : k_tower_half_along};
  }
  return towers;
}

auto BuildingCollisionRegistry::instance() -> BuildingCollisionRegistry& {
  return *Game::Session::ambient_services().building_collision;
}

const std::map<std::string, BuildingCollisionRegistry::BuildingSize, std::less<>>
    BuildingCollisionRegistry::s_building_sizes = {
        {"barracks", {5.2F, 5.2F}},
        {"home", {4.3F, 4.4F}},
        {"marketplace", {5.5F, 5.5F}},
        {"temple", {8.3F, 6.2F}},
        {"mercenary_camp", {8.6F, 7.8F}},
        {"elephant_stables", {11.6F, 10.4F}},
        {"fabrica", {7.0F, 6.0F}},
        {"castra", {8.4F, 8.4F}},
        {"farm", {13.6F, 13.6F}},
        {"wall_segment", {2.0F, 2.0F}},
        {"wall_ladder", {0.6F, 0.9F}},
        {"wall_gate",
         {Engine::Core::GateComponent::k_structure_half_span * 2.0F,
          Engine::Core::GateComponent::k_cross_half_extent * 2.0F}},

};

float BuildingCollisionRegistry::s_grid_padding =
    BuildingCollisionRegistry::k_default_grid_padding;

namespace {

BuildingCollisionRegistry::RegionDirtyHook g_region_dirty_hook = nullptr;
BuildingCollisionRegistry::GridDirtyHook g_grid_dirty_hook = nullptr;
BuildingCollisionRegistry::ObstructionReleasedHook g_obstruction_released_hook =
    nullptr;

void announce_region_dirty(BuildingCollisionRegistry& source,
                           float center_x,
                           float center_z,
                           float width,
                           float depth) {
  if (g_region_dirty_hook != nullptr) {
    g_region_dirty_hook(source, center_x, center_z, width, depth);
  }
}

void announce_grid_dirty(BuildingCollisionRegistry& source) {
  if (g_grid_dirty_hook != nullptr) {
    g_grid_dirty_hook(source);
  }
}

void announce_obstruction_released(
    BuildingCollisionRegistry& source,
    const BuildingCollisionRegistry::ObstructionRelease& release) {
  if (g_obstruction_released_hook != nullptr) {
    g_obstruction_released_hook(source, release);
  }
}

void announce_obstruction_released_at(BuildingCollisionRegistry& source,
                                      float center_x,
                                      float center_z) {
  announce_obstruction_released(
      source, {.center_x = center_x, .center_z = center_z, .located = true});
}

void announce_obstruction_released_everywhere(BuildingCollisionRegistry& source) {
  announce_obstruction_released(source, {});
}

} // namespace

void BuildingCollisionRegistry::set_region_dirty_hook(RegionDirtyHook hook) {
  g_region_dirty_hook = hook;
}

void BuildingCollisionRegistry::set_grid_dirty_hook(GridDirtyHook hook) {
  g_grid_dirty_hook = hook;
}

void BuildingCollisionRegistry::set_obstruction_released_hook(
    ObstructionReleasedHook hook) {
  g_obstruction_released_hook = hook;
}

BuildingCollisionRegistry::BuildingCollisionRegistry() {

  Engine::Core::World::set_entity_destroyed_hook(
      [](Engine::Core::World& world, Engine::Core::EntityID id) {
        const auto* services = Game::Session::services_for_or_null(world);
        auto* registry = services != nullptr ? services->building_collision
                                             : &BuildingCollisionRegistry::instance();
        if (registry != nullptr) {
          registry->unregister_building(id);
        }
      });
}

auto BuildingCollisionRegistry::get_building_size(Game::Units::SpawnType building_type)
    -> BuildingCollisionRegistry::BuildingSize {
  return get_building_size(Game::Units::spawn_type_name(building_type));
}

auto BuildingCollisionRegistry::get_building_size(std::string_view building_type)
    -> BuildingCollisionRegistry::BuildingSize {
  auto it = s_building_sizes.find(building_type);
  if (it != s_building_sizes.end()) {
    return it->second;
  }

  return {2.0F, 2.0F};
}

auto BuildingCollisionRegistry::get_building_body(const std::string& building_type)
    -> BuildingCollisionRegistry::BuildingBody {
  if (auto const extent = Game::Units::find_building_body_world_extent(building_type);
      extent.has_value()) {
    return {extent->width, extent->depth, extent->offset_x, extent->offset_z};
  }

  BuildingSize const nav = get_building_size(building_type);
  return {nav.width, nav.depth, 0.0F, 0.0F};
}

auto BuildingCollisionRegistry::rotate_body_offset(BuildingBody body,
                                                   float facing_degrees)
    -> BuildingCollisionRegistry::BuildingBody {
  constexpr float k_deg_to_rad = 3.14159265358979323846F / 180.0F;
  float const radians = facing_degrees * k_deg_to_rad;
  float const cosine = std::cos(radians);
  float const sine = std::sin(radians);
  BuildingSize const rotated =
      axis_aligned_size({body.width, body.depth}, facing_degrees);
  return {rotated.width,
          rotated.depth,
          (body.offset_x * cosine) + (body.offset_z * sine),
          (body.offset_z * cosine) - (body.offset_x * sine)};
}

auto BuildingCollisionRegistry::get_building_grid_padding(
    const std::string& building_type) -> float {

  if (building_type == "wall_segment") {
    return k_wall_segment_grid_padding;
  }

  return s_grid_padding;
}

auto BuildingCollisionRegistry::bucket_coord(float coordinate) -> int {
  return static_cast<int>(std::floor(coordinate / k_spatial_bucket_size));
}

auto BuildingCollisionRegistry::bucket_key(int bucket_x, int bucket_z) -> std::int64_t {
  auto const high = static_cast<std::uint64_t>(static_cast<std::uint32_t>(bucket_x));
  auto const low = static_cast<std::uint32_t>(bucket_z);
  return static_cast<std::int64_t>((high << 32U) | low);
}

auto BuildingCollisionRegistry::blocker_cell(float coordinate) -> int {
  return static_cast<int>(std::floor(coordinate / k_blocker_cell_size));
}

void BuildingCollisionRegistry::ensure_blocker_index() const {
  if (!m_blocker_index_stale.load(std::memory_order_acquire) &&
      m_blocker_padding == s_grid_padding) {
    return;
  }
  const std::lock_guard<std::mutex> lock(m_blocker_mutex);
  if (!m_blocker_index_stale.load(std::memory_order_relaxed) &&
      m_blocker_padding == s_grid_padding) {
    return;
  }
  m_blocker_cells.clear();
  auto const insert = [this](const BuildingFootprint& footprint, std::uint32_t ref) {
    if (!footprint.blocks_navigation) {
      return;
    }

    float const pad = std::max(footprint.grid_padding, s_grid_padding);
    float const fp_half_x = (footprint.width * 0.5F) + pad;
    float const fp_half_z = (footprint.depth * 0.5F) + pad;
    float const min_x = std::min(footprint.center_x - fp_half_x,
                                 footprint.body_center_x - footprint.body_width * 0.5F);
    float const max_x = std::max(footprint.center_x + fp_half_x,
                                 footprint.body_center_x + footprint.body_width * 0.5F);
    float const min_z = std::min(footprint.center_z - fp_half_z,
                                 footprint.body_center_z - footprint.body_depth * 0.5F);
    float const max_z = std::max(footprint.center_z + fp_half_z,
                                 footprint.body_center_z + footprint.body_depth * 0.5F);
    for (int cell_z = blocker_cell(min_z); cell_z <= blocker_cell(max_z); ++cell_z) {
      for (int cell_x = blocker_cell(min_x); cell_x <= blocker_cell(max_x); ++cell_x) {
        m_blocker_cells[bucket_key(cell_x, cell_z)].push_back(ref);
      }
    }
  };
  for (std::uint32_t i = 0; i < m_buildings.size(); ++i) {
    insert(m_buildings[i], i);
  }
  for (std::uint32_t i = 0; i < m_authored_obstacles.size(); ++i) {
    insert(m_authored_obstacles[i], i | k_authored_ref);
  }
  m_blocker_padding = s_grid_padding;
  m_blocker_index_stale.store(false, std::memory_order_release);
}

void BuildingCollisionRegistry::add_to_spatial_index(
    const BuildingFootprint& footprint) {
  int const bucket_x = bucket_coord(footprint.center_x);
  int const bucket_z = bucket_coord(footprint.center_z);
  m_spatial_buckets[bucket_key(bucket_x, bucket_z)].push_back(footprint.entity_id);
  invalidate_blockers();
  m_max_half_extent =
      std::max(m_max_half_extent, std::max(footprint.width, footprint.depth) * 0.5F);
}

void BuildingCollisionRegistry::remove_from_spatial_index(
    const BuildingFootprint& footprint) {
  invalidate_blockers();
  auto const key =
      bucket_key(bucket_coord(footprint.center_x), bucket_coord(footprint.center_z));
  auto bucket = m_spatial_buckets.find(key);
  if (bucket == m_spatial_buckets.end()) {
    return;
  }
  std::erase(bucket->second, footprint.entity_id);
  if (bucket->second.empty()) {
    m_spatial_buckets.erase(bucket);
  }
}

namespace {

namespace Town = Game::Visuals::Town;

// The four nation buildings are drawn in world units, the others in their own.
constexpr Game::Units::BuildingSpawnScale k_world_units{{}, 1.0F, 1.0F};

// A block that stands `base` above the foundation.
auto crown_of(const Town::Block& block,
              const Game::Units::BuildingSpawnScale& scale = k_world_units,
              float base = 0.0F,
              bool ridge_along_z = false) -> BuildingRoofCrown {
  return {.x = block.x * scale.horizontal,
          .z = block.z * scale.horizontal,
          .half_x = block.half_x * scale.horizontal,
          .half_z = block.half_z * scale.horizontal,
          .top = (base + block.top) * scale.vertical,
          .rise = block.rise * scale.vertical,
          .ridge_along_z = ridge_along_z};
}

constexpr auto k_home_scale = Game::Units::building_spawn_scale("home");

auto plan_of(const Town::Block& block) -> BuildingPlan {
  return {.x = block.x * k_home_scale.horizontal,
          .z = block.z * k_home_scale.horizontal,
          .half_x = block.half_x * k_home_scale.horizontal,
          .half_z = block.half_z * k_home_scale.horizontal};
}

// What is built on the deck of a flat roof.
void stand_on(BuildingRoof& roof, std::initializer_list<Town::Block> blocks) {
  std::ranges::transform(
      blocks, roof.crowns.begin(), [&roof](const Town::Block& block) {
        return crown_of(block, k_home_scale, roof.eave / k_home_scale.vertical);
      });
}

auto tenement_roof(int variant, bool punic) -> BuildingRoof {
  namespace Lot = Town::TenementLot;
  auto const& traits = Town::tenement_traits(variant);
  bool const terrace = traits.roof == Town::TenementRoof::Terrace;
  float const deck = Town::tenement_wall_top(traits) + Lot::k_deck_line;
  auto const walls = plan_of(
      {.z = Lot::k_mid_z, .half_x = Lot::k_half_width, .half_z = Lot::k_half_depth});
  if (!punic && !terrace) {
    return {.eave = deck * k_home_scale.vertical,
            .rise = traits.roof_rise * k_home_scale.vertical,
            .ridge = Lot::k_mid_z * k_home_scale.horizontal,
            .half_run = (Lot::k_half_depth + 0.07F) * k_home_scale.horizontal,
            .walls = walls};
  }
  BuildingRoof roof{.eave = deck * k_home_scale.vertical,
                    .rim = Lot::k_parapet_width * k_home_scale.horizontal,
                    .parapet = (punic ? Lot::k_punic_parapet : Lot::k_roman_parapet) *
                               k_home_scale.vertical,
                    .walls = walls};
  if (!terrace) {
    stand_on(roof, {Lot::k_punic_dome});
  } else if (punic) {
    stand_on(roof, {Lot::k_punic_room, Lot::k_punic_awning});
  } else {
    stand_on(roof, {Lot::k_roman_hut, Lot::k_roman_pergola});
  }
  return roof;
}

auto punic_home_roof(int variant) -> BuildingRoof {
  namespace Lot = Town::TerraceLot;
  auto const traits = Town::terrace_traits(variant);
  float const deck = traits.wall_height + Lot::k_deck_line;
  BuildingRoof roof{.eave = deck * k_home_scale.vertical,
                    .rim = Lot::k_parapet_width * k_home_scale.horizontal,
                    .parapet = Lot::k_parapet * k_home_scale.vertical,
                    .walls = plan_of({.half_x = Lot::k_walls, .half_z = Lot::k_walls})};
  stand_on(roof, {Lot::k_stair_head, traits.shade(), traits.feature_block()});
  return roof;
}

auto roman_home_roof(int variant) -> BuildingRoof {
  namespace Lot = Town::RomanHomeLot;
  using Shape = Town::RomanHomeTraits::Roof;
  auto const traits = Town::roman_home_traits(variant);
  auto const walls = plan_of({.half_x = Lot::k_eaves, .half_z = Lot::k_eaves});
  float const eave = traits.wall_height + Lot::k_eave_line;
  if (traits.roof != Shape::Compluvium) {
    return {.eave = (eave + Lot::k_tiles) * k_home_scale.vertical,
            .rise = traits.pitch * k_home_scale.vertical,
            .half_run = walls.half_x,
            .ridge_along_z = traits.roof == Shape::GableZ,
            .walls = walls};
  }
  // Slats over the front, a court open down to its floor, and the three wings.
  constexpr float back = -Lot::k_wing + Lot::k_wing_half_run;
  Town::Block const court{.z = (back + Lot::k_slats_from) * 0.5F,
                          .half_x = Lot::k_court_half_x,
                          .half_z = (Lot::k_slats_from - back) * 0.5F,
                          .top = Lot::k_floor};
  auto const wing = [eave, &traits](const Town::Block& block, bool ridge_along_z) {
    return crown_of(
        {block.x, block.z, block.half_x, block.half_z, Lot::k_tiles, traits.pitch},
        k_home_scale,
        eave,
        ridge_along_z);
  };
  Town::Block const side{.x = Lot::k_wing,
                         .half_x = Lot::k_wing_half_run,
                         .half_z = Lot::k_wing_half_length};
  Town::Block const across{
      .z = -Lot::k_wing, .half_x = Lot::k_court_half_x, .half_z = Lot::k_wing_half_run};
  return {.eave = (eave + Lot::k_slats_top) * k_home_scale.vertical,
          .crowns = {crown_of(court, k_home_scale),
                     wing(side, true),
                     wing({-side.x, side.z, side.half_x, side.half_z}, true),
                     wing(across, false)},
          .walls = walls};
}

auto home_roof(float x, float z, std::string_view style, bool punic) -> BuildingRoof {
  if (style == "tenement") {
    return tenement_roof(Town::tenement_visual_variant(x, z), punic);
  }
  auto const variant = Town::home_visual_variant(Town::home_placement_seed(x, z, 0));
  return punic ? punic_home_roof(variant) : roman_home_roof(variant);
}

auto roman_temple_roof(const BuildingFootprint& lot) -> BuildingRoof {
  namespace Temple = Town::RomanTempleLot;
  constexpr auto scale = Game::Units::building_spawn_scale("temple");
  constexpr float h = scale.horizontal * Temple::k_mesh_scale;
  constexpr float v = scale.vertical * Temple::k_mesh_scale;
  constexpr auto body = Game::Units::find_building_body_extent("temple");
  static_assert(body.has_value());
  float const body_front = (body->offset_x * scale.horizontal) - lot.body_half_x;
  float const cella_front = (Temple::k_cella_x - Temple::k_cella_half_x) * h;
  return {.eave = Temple::k_podium * v,
          .crowns = {BuildingRoofCrown{.x = Temple::k_roof_x * h,
                                       .z = 0.0F,
                                       .half_x = Temple::k_roof_half_x * h,
                                       .half_z = Temple::k_roof_half_z * h,
                                       .top = Temple::k_eave * v,
                                       .rise = Temple::k_roof_rise * v}},
          .arcade = cella_front - body_front,
          .arcade_floor = Temple::k_podium * v,
          .arcade_ceiling = Temple::k_ceiling * v,
          .porch = true};
}

auto roman_barracks_roof() -> BuildingRoof {
  namespace Fort = Town::RomanBarracksLot;
  constexpr auto scale = Game::Units::building_spawn_scale("barracks");
  constexpr float h = scale.horizontal;
  constexpr float v = scale.vertical;
  auto const block = [](float x0, float x1, float z0, float z1, float top) {
    return BuildingRoofCrown{.x = (x0 + x1) * 0.5F * h,
                             .z = (z0 + z1) * 0.5F * h,
                             .half_x = (x1 - x0) * 0.5F * h,
                             .half_z = (z1 - z0) * 0.5F * h,
                             .top = top * v};
  };
  constexpr float tower = Fort::k_tower_half + 0.10F;
  auto quarters = block(Fort::k_quarters_x0 - Fort::k_quarters_overhang,
                        Fort::k_quarters_x1 + Fort::k_quarters_overhang,
                        Fort::k_quarters_z0,
                        Fort::k_quarters_z1,
                        Fort::k_quarters_wall_top);
  quarters.rise = Fort::k_quarters_roof_rise * v;
  quarters.ridge_along_z = true;
  auto range = block(Fort::k_quarters_x1,
                     Fort::k_range_x1 + Fort::k_range_roof_overhang,
                     Fort::k_range_z0 - Fort::k_range_roof_overhang,
                     Fort::k_range_z1 + Fort::k_range_roof_overhang,
                     Fort::k_range_wall_top);
  range.rise = Fort::k_range_roof_rise * v;
  // A lean-to is half a gable: its ridge lies along the wall it leans on.
  float const lean = Fort::k_veranda_eave_z - Fort::k_range_z1;
  auto veranda = block(Fort::k_quarters_x1,
                       Fort::k_range_x1 + Fort::k_range_roof_overhang,
                       Fort::k_range_z1 - lean,
                       Fort::k_veranda_eave_z,
                       Fort::k_veranda_beam_y - 0.02F);
  veranda.rise =
      (Fort::k_range_wall_top - 0.04F - (Fort::k_veranda_beam_y - 0.02F)) * v;
  return {.eave = Fort::k_platform_top * v,
          .crowns = {block(Fort::k_tower_x - tower,
                           Fort::k_tower_x + tower,
                           Fort::k_tower_z - tower,
                           Fort::k_tower_z + tower,
                           Fort::k_tower_eave_y),
                     quarters,
                     range,
                     veranda}};
}

auto yard_roof(const BuildingFootprint& lot, std::string_view type) -> BuildingRoof {
  if (type == "mercenary_camp") {
    namespace Camp = Town::MercenaryCampLot;
    return {.eave = Town::k_yard_ground,
            .crowns = {crown_of(Camp::k_pavilion),
                       crown_of(Camp::k_gallic_tent),
                       crown_of(Camp::k_numidian_tent),
                       crown_of(Camp::k_iberian_tent)}};
  }
  if (type == "elephant_stables") {
    namespace Stables = Town::ElephantStablesLot;
    return {.eave = Town::k_yard_ground,
            .rim = Stables::k_fence,
            .parapet = Stables::k_fence_top - Town::k_yard_ground,
            .crowns = {crown_of(Stables::k_gate),
                       crown_of(Stables::k_hall),
                       crown_of(Stables::k_ramp),
                       crown_of(Stables::k_trough)}};
  }
  if (type == "castra") {
    namespace Camp = Town::CastraLot;
    auto far_tower = Camp::k_tower;
    far_tower.x = -far_tower.x;
    return {.eave = Town::k_yard_ground,
            // The palisade stands on a rampart inside the edge of the lot.
            .rim = std::max(0.0F,
                            std::min(lot.body_half_x, lot.body_half_z) -
                                (Camp::k_half - Camp::k_rampart_half_width)),
            .parapet = Camp::k_palisade_top - Town::k_yard_ground,
            .crowns = {crown_of(Camp::k_tower),
                       crown_of(far_tower),
                       crown_of(Camp::k_gate),
                       crown_of(Camp::k_praetorium)}};
  }
  if (type == "fabrica") {
    return {.eave = Town::k_yard_ground,
            .crowns = {crown_of(Town::FabricaLot::k_hall)}};
  }
  return {};
}

auto roof_for(const BuildingFootprint& lot,
              std::string_view type,
              const Engine::Core::BuildingComponent* building) -> BuildingRoof {
  auto const style = building == nullptr ? std::string_view{}
                                         : std::string_view(building->visual_style);
  bool const terrace =
      building != nullptr &&
      Game::Visuals::nation_asset_slug(building->original_nation_id) == "carthage";
  if (type == "home") {
    return home_roof(lot.center_x, lot.center_z, style, terrace);
  }
  if (type == "defense_tower") {
    constexpr auto scale = Game::Units::building_spawn_scale("defense_tower");
    auto const& deck = terrace ? Town::TowerLot::k_punic : Town::TowerLot::k_roman;
    float const clear =
        (deck.half - 2.0F * Town::TowerLot::k_parapet_wall) * scale.horizontal;
    return {.eave = deck.top * scale.vertical,
            .rim = std::max(0.0F, std::min(lot.body_half_x, lot.body_half_z) - clear),
            .parapet = deck.parapet * scale.vertical};
  }
  if (type == "temple" && terrace) {
    namespace Temple = Town::PunicTempleLot;
    constexpr auto scale = Game::Units::building_spawn_scale("temple");
    constexpr float h = scale.horizontal;
    constexpr float v = scale.vertical;
    float const front = Temple::k_shrine_front * h;
    float const back = lot.body_half_x + std::abs(front);
    auto const beside_porch = [](float side) {
      return BuildingRoofCrown{
          .x = (Temple::k_porch_front + Temple::k_shrine_front) * 0.5F * h,
          .z = side * Temple::k_side_wall_z * h,
          .half_x = (Temple::k_shrine_front - Temple::k_porch_front) * 0.5F * h,
          .half_z = Temple::k_side_wall_half_z * h,
          .top = Temple::k_side_wall_top * v};
    };
    return {
        .eave = Temple::k_roof * v,
        .ridge = (front + back) * 0.5F,
        .half_run = (back - front) * 0.5F,
        .ridge_along_z = true,
        .apron = Temple::k_podium * v,
        .apron_low = true,
        .rim = Temple::k_ledge * h,
        .parapet = (Temple::k_podium - Temple::k_roof) * v,
        .crowns = {
            BuildingRoofCrown{
                .x = (Temple::k_porch_front + Temple::k_shrine_front) * 0.5F * h,
                .z = 0.0F,
                .half_x = (Temple::k_shrine_front - Temple::k_porch_front) * 0.5F * h,
                .half_z = Temple::k_porch_half_z * h,
                .top = Temple::k_porch_top * v},
            BuildingRoofCrown{.x = Temple::k_attic_x * h,
                              .z = 0.0F,
                              .half_x = Temple::k_attic_half_x * h,
                              .half_z = Temple::k_attic_half_z * h,
                              .top = Temple::k_attic_top * v},
            beside_porch(-1.0F),
            beside_porch(1.0F)}};
  }
  if (type == "temple") {
    return roman_temple_roof(lot);
  }
  if (type == "wall_gate") {
    return {.crowns = gate_crowns(style == "masonry" ? WallWalk::k_stone_gate
                                                     : WallWalk::k_timber_gate)};
  }
  if (type == "barracks" && !terrace) {
    return roman_barracks_roof();
  }
  if (type == "barracks" && terrace) {
    namespace Keep = Town::PunicBarracksLot;
    constexpr auto scale = Game::Units::building_spawn_scale("barracks");
    constexpr float h = scale.horizontal;
    constexpr float v = scale.vertical;
    auto const block = [](float half_x, float rear, float front, float top) {
      return BuildingRoofCrown{.x = 0.0F,
                               .z = (rear + front) * 0.5F * h,
                               .half_x = half_x * h,
                               .half_z = (front - rear) * 0.5F * h,
                               .top = top * v};
    };
    return {.eave = Keep::k_keep_top * v,
            .ridge = (Keep::k_keep_rear + Keep::k_keep_front) * 0.5F * h,
            .half_run = (Keep::k_keep_front - Keep::k_keep_rear) * 0.5F * h,
            .apron = Keep::k_platform_top * v,
            .rim = Keep::k_keep_ledge * h,
            .parapet = (Keep::k_platform_top - Keep::k_keep_top) * v,
            .crowns = {block(Keep::k_donjon_half_x,
                             Keep::k_donjon_rear,
                             Keep::k_donjon_front,
                             Keep::k_donjon_top),
                       block(Keep::k_gate_half_x,
                             Keep::k_keep_front,
                             Keep::k_gate_front,
                             Keep::k_gate_top)}};
  }
  if (type == "farm") {
    namespace Farm = Town::FarmLot;
    constexpr auto scale = Game::Units::building_spawn_scale("farm");
    auto const& store = terrace ? Farm::k_punic : Farm::k_roman;
    return {.eave = Farm::k_soil * scale.vertical,
            .rim = Farm::k_boundary * scale.horizontal,
            .parapet = Farm::k_boundary_top * scale.vertical,
            .crowns = {BuildingRoofCrown{.x = store.x * scale.horizontal,
                                         .z = store.z * scale.horizontal,
                                         .half_x = store.half_x * scale.horizontal,
                                         .half_z = store.half_z * scale.horizontal,
                                         .top = store.top * scale.vertical}}};
  }
  if (type != "marketplace") {
    return yard_roof(lot, type);
  }
  if (style.empty() && !terrace) {
    namespace Square = Town::RomanMarketLot;
    constexpr auto scale = Game::Units::building_spawn_scale("marketplace");
    return {.eave = Square::k_roof_low * scale.vertical,
            .rise = (Square::k_roof_high - Square::k_roof_low) * scale.vertical,
            .ridge = Square::k_range_back * scale.horizontal,
            .half_run =
                (Square::k_range_back - Square::k_range_front) * scale.horizontal,
            .ridge_along_z = true,
            .apron = Square::k_yard * scale.vertical,
            .apron_low = true};
  }
  if (style.empty() && terrace) {
    namespace Square = Town::PunicMarketLot;
    constexpr auto scale = Game::Units::building_spawn_scale("marketplace");
    return {.eave = Square::k_range_roof * scale.vertical,
            .ridge = (Square::k_range_front + Square::k_range_back) * 0.5F *
                     scale.horizontal,
            .half_run = (Square::k_range_back - Square::k_range_front) * 0.5F *
                        scale.horizontal,
            .ridge_along_z = true,
            .apron = Square::k_yard * scale.vertical,
            .apron_low = true};
  }
  if (style == "stalls") {
    // Booths under ridge tents on an open pitch: he walks between them, and
    // climbs onto the cloth.
    namespace Stalls = Town::StallsLot;
    constexpr auto scale = Game::Units::building_spawn_scale("marketplace");
    auto const& pitch = Stalls::k_pitches[static_cast<std::size_t>(
        Stalls::visual_variant(lot.center_x, lot.center_z))];
    BuildingRoof roof{.eave = Stalls::k_ground * scale.vertical};
    for (int index = 0; index < pitch.booths; ++index) {
      auto const& booth = pitch.booth[static_cast<std::size_t>(index)];
      constexpr float run = (Stalls::k_half_run + 0.05F) * scale.horizontal;
      constexpr float depth = (Stalls::k_half_depth + 0.05F) * scale.horizontal;
      roof.crowns[static_cast<std::size_t>(index)] = {
          .x = booth.x * scale.horizontal,
          .z = booth.z * scale.horizontal,
          .half_x = booth.along_z ? depth : run,
          .half_z = booth.along_z ? run : depth,
          .top = Stalls::k_eave * scale.vertical,
          .rise = (Stalls::k_ridge - Stalls::k_eave) * scale.vertical,
          .ridge_along_z = booth.along_z};
    }
    return roof;
  }
  if (style == "fountain") {
    namespace Fountain = Town::FountainLot;
    constexpr auto scale = Game::Units::building_spawn_scale("marketplace");
    constexpr float bowl = Fountain::k_bowl_radius * scale.horizontal;
    constexpr float basin = Fountain::k_basin_half * scale.horizontal;
    return {
        .eave = Fountain::k_step_top * scale.vertical,
        .crowns = {BuildingRoofCrown{.half_x = bowl,
                                     .half_z = bowl,
                                     .top = Fountain::k_bowl_top * scale.vertical},
                   BuildingRoofCrown{.half_x = basin,
                                     .half_z = basin,
                                     .top = Fountain::k_basin_top * scale.vertical}}};
  }
  namespace Market = Town::MarketLot;
  auto const roof = [terrace](float eave, float front, float rise, bool dock) {
    constexpr auto scale = Game::Units::building_spawn_scale("marketplace");
    constexpr float rear = Market::k_roof_rear;
    // Shops open onto a walk behind the columns. A quay has no such walk.
    return BuildingRoof{
        .eave = (eave + 0.03F) * scale.vertical,
        .rise = terrace ? 0.0F : rise * scale.vertical,
        .ridge = (front + rear) * 0.5F * scale.horizontal,
        .half_run = (front - rear) * 0.5F * scale.horizontal,
        .dock = dock,
        .arcade =
            dock ? 0.0F : (Market::k_half - Market::k_shop_front) * scale.horizontal,
        .arcade_floor = Market::k_floor * scale.vertical,
        .arcade_ceiling = (Market::k_floor + Market::k_column_height) * scale.vertical};
  };
  if (style == "dock") {
    return roof(Market::k_quay + Market::k_shed_height,
                Market::k_shed_roof_front,
                Market::k_shed_rise,
                true);
  }
  if (style == "basilica") {
    constexpr auto scale = Game::Units::building_spawn_scale("marketplace");
    auto hall = roof(Market::k_gallery_top + Market::k_clerestory,
                     Market::k_hall_roof_front,
                     Market::k_portico_rise,
                     false);
    hall.apron = (Market::k_gallery_top + 0.03F) * scale.vertical;
    return hall;
  }
  if (style == "portico") {
    auto const run =
        Town::lot_run_seed(lot.center_x, lot.center_z, lot.body_sine, lot.body_cosine);
    bool const gallery = Town::portico_run_variant(run) == 1;
    return roof(gallery ? Market::k_gallery_top : Market::k_first_top,
                Market::k_portico_roof_front,
                Market::k_portico_rise,
                false);
  }
  return {};
}

void lay_body(BuildingFootprint& footprint,
              const BuildingCollisionRegistry::BuildingBody& authored,
              float facing_degrees) {
  auto const body =
      BuildingCollisionRegistry::rotate_body_offset(authored, facing_degrees);
  footprint.body_width = body.width;
  footprint.body_depth = body.depth;
  footprint.body_center_x = footprint.center_x + body.offset_x;
  footprint.body_center_z = footprint.center_z + body.offset_z;
  constexpr float k_deg_to_rad = 3.14159265358979323846F / 180.0F;
  footprint.body_half_x = authored.width * 0.5F;
  footprint.body_half_z = authored.depth * 0.5F;
  footprint.body_cosine = std::cos(facing_degrees * k_deg_to_rad);
  footprint.body_sine = std::sin(facing_degrees * k_deg_to_rad);
}

} // namespace

auto BuildingCollisionRegistry::describe_building(
    const std::string& building_type,
    float center_x,
    float center_z,
    float facing_degrees,
    const Engine::Core::BuildingComponent* building) -> BuildingFootprint {
  BuildingSize const size =
      axis_aligned_size(get_building_size(building_type), facing_degrees);
  BuildingFootprint lot(center_x, center_z, size.width, size.depth, 0, 0);
  lay_body(lot, get_building_body(building_type), facing_degrees);
  lot.roof = roof_for(lot, building_type, building);
  return lot;
}

void BuildingCollisionRegistry::register_building(
    Engine::Core::EntityID entity_id,
    const std::string& building_type,
    float center_x,
    float center_z,
    int owner_id,
    float facing_degrees,
    const Engine::Core::BuildingComponent* building) {

  if (m_entity_to_index.find(entity_id) != m_entity_to_index.end()) {

    update_building_position(entity_id, center_x, center_z);
    return;
  }

  BuildingSize const size =
      axis_aligned_size(get_building_size(building_type), facing_degrees);
  register_building(entity_id, building_type, center_x, center_z, owner_id, size);
  apply_building_body(entity_id, building_type, facing_degrees);
  auto& lot = m_buildings[m_entity_to_index.at(entity_id)];
  lot.roof = roof_for(lot, building_type, building);
}

auto BuildingCollisionRegistry::axis_aligned_size(BuildingSize size,
                                                  float facing_degrees)
    -> BuildingCollisionRegistry::BuildingSize {
  constexpr float k_deg_to_rad = 3.14159265358979323846F / 180.0F;
  float const radians = facing_degrees * k_deg_to_rad;
  float const cosine = std::abs(std::cos(radians));
  float const sine = std::abs(std::sin(radians));
  return {(cosine * size.width) + (sine * size.depth),
          (sine * size.width) + (cosine * size.depth)};
}

void BuildingCollisionRegistry::register_building(Engine::Core::EntityID entity_id,
                                                  const std::string& building_type,
                                                  float center_x,
                                                  float center_z,
                                                  int owner_id,
                                                  BuildingSize size) {

  if (m_entity_to_index.find(entity_id) != m_entity_to_index.end()) {

    update_building_position(entity_id, center_x, center_z);
    return;
  }

  BuildingFootprint footprint(center_x,
                              center_z,
                              size.width,
                              size.depth,
                              owner_id,
                              entity_id,
                              get_building_grid_padding(building_type));
  footprint.wall_link = is_wall_link_building_type(building_type);
  footprint.wall_gate = building_type == "wall_gate";
  footprint.wall_tower = is_wall_tower_building_type(building_type);

  m_buildings.push_back(footprint);
  m_entity_to_index[entity_id] = m_buildings.size() - 1;
  add_to_spatial_index(m_buildings.back());

  announce_region_dirty(*this, center_x, center_z, size.width, size.depth);
}

void BuildingCollisionRegistry::apply_building_body(Engine::Core::EntityID entity_id,
                                                    const std::string& building_type,
                                                    float facing_degrees) {
  auto it = m_entity_to_index.find(entity_id);
  if (it == m_entity_to_index.end()) {
    return;
  }
  lay_body(m_buildings[it->second], get_building_body(building_type), facing_degrees);
  invalidate_blockers();
}

void BuildingCollisionRegistry::set_barracks_guise(Engine::Core::EntityID entity_id,
                                                   bool sepulcher_shrine,
                                                   float facing_degrees) {
  auto it = m_entity_to_index.find(entity_id);
  if (it == m_entity_to_index.end()) {
    return;
  }
  BuildingFootprint const footprint = m_buildings[it->second];
  if (sepulcher_shrine) {
    release_authored_obstacles_within(
        footprint.center_x, footprint.center_z, footprint.width, footprint.depth);
  }
  apply_building_body(
      entity_id, sepulcher_shrine ? "sepulcher_shrine" : "barracks", facing_degrees);
  if (sepulcher_shrine) {
    // The hall is gone, and its roof with it. The shrine is a solid stone.
    m_buildings[it->second].roof = {};
  }
  float const reach_width = std::max(footprint.body_width, footprint.width);
  float const reach_depth = std::max(footprint.body_depth, footprint.depth);
  announce_region_dirty(
      *this, footprint.center_x, footprint.center_z, reach_width, reach_depth);
}

void BuildingCollisionRegistry::set_building_body(Engine::Core::EntityID entity_id,
                                                  float min_x,
                                                  float max_x,
                                                  float min_z,
                                                  float max_z) {
  auto it = m_entity_to_index.find(entity_id);
  if (it == m_entity_to_index.end()) {
    return;
  }
  auto& footprint = m_buildings[it->second];
  float const center_x = (min_x + max_x) * 0.5F;
  float const center_z = (min_z + max_z) * 0.5F;
  float const width = max_x - min_x;
  float const depth = max_z - min_z;
  if (footprint.body_center_x == center_x && footprint.body_center_z == center_z &&
      footprint.body_width == width && footprint.body_depth == depth) {
    return;
  }
  footprint.body_center_x = center_x;
  footprint.body_center_z = center_z;
  footprint.body_width = width;
  footprint.body_depth = depth;
  footprint.body_half_x = width * 0.5F;
  footprint.body_half_z = depth * 0.5F;
  footprint.body_cosine = 1.0F;
  footprint.body_sine = 0.0F;
  invalidate_blockers();
}

void BuildingCollisionRegistry::unregister_building(Engine::Core::EntityID entity_id) {
  auto it = m_entity_to_index.find(entity_id);
  if (it == m_entity_to_index.end()) {
    return;
  }

  size_t const index = it->second;

  remove_from_spatial_index(m_buildings[index]);

  float const center_x = m_buildings[index].center_x;
  float const center_z = m_buildings[index].center_z;
  float const width = m_buildings[index].width;
  float const depth = m_buildings[index].depth;

  if (index != m_buildings.size() - 1) {
    std::swap(m_buildings[index], m_buildings.back());

    m_entity_to_index[m_buildings[index].entity_id] = index;
  }

  m_buildings.pop_back();
  m_entity_to_index.erase(entity_id);

  release_authored_obstacles_within(center_x, center_z, width, depth);

  announce_region_dirty(*this, center_x, center_z, width, depth);
  announce_obstruction_released_at(*this, center_x, center_z);
}

void BuildingCollisionRegistry::release_authored_obstacles_within(float center_x,
                                                                  float center_z,
                                                                  float width,
                                                                  float depth) {

  float const half_width = width / 2.0F;
  float const half_depth = depth / 2.0F;

  invalidate_blockers();
  std::erase_if(m_authored_obstacles, [&](const BuildingFootprint& obstacle) {
    return std::fabs(obstacle.center_x - center_x) <= half_width &&
           std::fabs(obstacle.center_z - center_z) <= half_depth;
  });
}

void BuildingCollisionRegistry::update_building_position(
    Engine::Core::EntityID entity_id, float center_x, float center_z) {
  auto it = m_entity_to_index.find(entity_id);
  if (it == m_entity_to_index.end()) {
    return;
  }

  size_t const index = it->second;

  float const old_x = m_buildings[index].center_x;
  float const old_z = m_buildings[index].center_z;
  float const width = m_buildings[index].width;
  float const depth = m_buildings[index].depth;

  float const body_offset_x = m_buildings[index].body_center_x - old_x;
  float const body_offset_z = m_buildings[index].body_center_z - old_z;

  remove_from_spatial_index(m_buildings[index]);
  m_buildings[index].center_x = center_x;
  m_buildings[index].center_z = center_z;
  m_buildings[index].body_center_x = center_x + body_offset_x;
  m_buildings[index].body_center_z = center_z + body_offset_z;
  add_to_spatial_index(m_buildings[index]);

  announce_region_dirty(*this, old_x, old_z, width, depth);
  announce_region_dirty(*this, center_x, center_z, width, depth);
}

void BuildingCollisionRegistry::resize_building(Engine::Core::EntityID entity_id,
                                                BuildingSize size) {
  auto it = m_entity_to_index.find(entity_id);
  if (it == m_entity_to_index.end()) {
    return;
  }

  size_t const index = it->second;
  if (m_buildings[index].width == size.width &&
      m_buildings[index].depth == size.depth) {
    return;
  }

  float const center_x = m_buildings[index].center_x;
  float const center_z = m_buildings[index].center_z;
  float const old_width = m_buildings[index].width;
  float const old_depth = m_buildings[index].depth;

  remove_from_spatial_index(m_buildings[index]);
  m_buildings[index].width = size.width;
  m_buildings[index].depth = size.depth;
  add_to_spatial_index(m_buildings[index]);

  announce_region_dirty(*this, center_x, center_z, old_width, old_depth);
  announce_region_dirty(*this, center_x, center_z, size.width, size.depth);
}

void BuildingCollisionRegistry::update_building_owner(Engine::Core::EntityID entity_id,
                                                      int owner_id) {
  auto it = m_entity_to_index.find(entity_id);
  if (it == m_entity_to_index.end()) {
    return;
  }

  size_t const index = it->second;
  m_buildings[index].owner_id = owner_id;
}

void BuildingCollisionRegistry::set_building_navigation_blocking(
    Engine::Core::EntityID entity_id, bool blocks_navigation) {
  auto it = m_entity_to_index.find(entity_id);
  if (it == m_entity_to_index.end()) {
    return;
  }

  auto& footprint = m_buildings[it->second];
  if (footprint.blocks_navigation == blocks_navigation) {
    return;
  }
  footprint.blocks_navigation = blocks_navigation;
  invalidate_blockers();

  announce_region_dirty(
      *this, footprint.center_x, footprint.center_z, footprint.width, footprint.depth);
}

auto BuildingCollisionRegistry::find_building(Engine::Core::EntityID entity_id) const
    -> const BuildingFootprint* {
  auto it = m_entity_to_index.find(entity_id);
  return it == m_entity_to_index.end() ? nullptr : &m_buildings[it->second];
}

namespace {

[[nodiscard]] auto
point_inside_footprint(const BuildingFootprint& footprint, float x, float z) -> bool {
  float const half_width = footprint.width / 2.0F;
  float const half_depth = footprint.depth / 2.0F;
  return x >= footprint.center_x - half_width && x <= footprint.center_x + half_width &&
         z >= footprint.center_z - half_depth && z <= footprint.center_z + half_depth;
}

[[nodiscard]] auto
footprint_penetration(const BuildingFootprint& footprint, float x, float z) -> float {
  if (!point_inside_footprint(footprint, x, z)) {
    return 0.0F;
  }
  float const half_width = footprint.width / 2.0F;
  float const half_depth = footprint.depth / 2.0F;
  return std::min(half_width - std::abs(x - footprint.center_x),
                  half_depth - std::abs(z - footprint.center_z));
}

[[nodiscard]] auto footprint_overlaps_rect(const BuildingFootprint& footprint,
                                           float min_x,
                                           float max_x,
                                           float min_z,
                                           float max_z) -> bool {
  float const half_width = footprint.width / 2.0F;
  float const half_depth = footprint.depth / 2.0F;
  return footprint.center_x - half_width < max_x &&
         footprint.center_x + half_width > min_x &&
         footprint.center_z - half_depth < max_z &&
         footprint.center_z + half_depth > min_z;
}

[[nodiscard]] auto segment_hits_footprint(const BuildingFootprint& footprint,
                                          float start_x,
                                          float start_z,
                                          float delta_x,
                                          float delta_z) -> bool {
  return segment_box_span(start_x - footprint.center_x,
                          start_z - footprint.center_z,
                          delta_x,
                          delta_z,
                          footprint.width / 2.0F,
                          footprint.depth / 2.0F)
      .has_value();
}

} // namespace

auto BuildingCollisionRegistry::is_point_in_blocking_building(float x,
                                                              float z) const -> bool {
  bool blocked = false;
  for_each_building_in_region(x, x, z, z, [&](const BuildingFootprint& footprint) {
    if (blocked || !footprint.blocks_navigation) {
      return;
    }
    blocked = point_inside_footprint(footprint, x, z);
  });
  if (blocked) {
    return true;
  }

  return std::any_of(m_authored_obstacles.begin(),
                     m_authored_obstacles.end(),
                     [x, z](const BuildingFootprint& obstacle) {
                       return point_inside_footprint(obstacle, x, z);
                     });
}

auto BuildingCollisionRegistry::is_rect_overlapping_blocking_building(
    float min_x,
    float max_x,
    float min_z,
    float max_z,
    Engine::Core::EntityID ignore_entity_id) const -> bool {
  bool overlapping = false;
  for_each_building_in_region(
      min_x, max_x, min_z, max_z, [&](const BuildingFootprint& footprint) {
        if (overlapping || !footprint.blocks_navigation ||
            (ignore_entity_id != 0 && footprint.entity_id == ignore_entity_id)) {
          return;
        }
        overlapping = footprint_overlaps_rect(footprint, min_x, max_x, min_z, max_z);
      });
  if (overlapping) {
    return true;
  }

  return std::any_of(m_authored_obstacles.begin(),
                     m_authored_obstacles.end(),
                     [&](const BuildingFootprint& obstacle) {
                       return footprint_overlaps_rect(
                           obstacle, min_x, max_x, min_z, max_z);
                     });
}

auto BuildingCollisionRegistry::blocking_penetration_depth(float x,
                                                           float z) const -> float {
  float depth = 0.0F;
  for_each_building_in_region(x, x, z, z, [&](const BuildingFootprint& footprint) {
    if (!footprint.blocks_navigation) {
      return;
    }
    depth = std::max(depth, footprint_penetration(footprint, x, z));
  });
  for (const auto& obstacle : m_authored_obstacles) {
    depth = std::max(depth, footprint_penetration(obstacle, x, z));
  }
  return depth;
}

auto BuildingCollisionRegistry::segment_crosses_blocking_building(
    float start_x, float start_z, float end_x, float end_z) const -> bool {
  float const delta_x = end_x - start_x;
  float const delta_z = end_z - start_z;

  auto separates = [&](const BuildingFootprint& footprint) {
    return !point_inside_footprint(footprint, start_x, start_z) &&
           !point_inside_footprint(footprint, end_x, end_z) &&
           segment_hits_footprint(footprint, start_x, start_z, delta_x, delta_z);
  };

  bool crossed = false;
  for_each_building_in_region(std::min(start_x, end_x),
                              std::max(start_x, end_x),
                              std::min(start_z, end_z),
                              std::max(start_z, end_z),
                              [&](const BuildingFootprint& footprint) {
                                if (crossed || !footprint.blocks_navigation) {
                                  return;
                                }
                                crossed = separates(footprint);
                              });
  if (crossed) {
    return true;
  }

  return std::any_of(
      m_authored_obstacles.begin(), m_authored_obstacles.end(), separates);
}

auto BuildingCollisionRegistry::segment_crosses_wall(float start_x,
                                                     float start_z,
                                                     float end_x,
                                                     float end_z) const -> bool {
  float const delta_x = end_x - start_x;
  float const delta_z = end_z - start_z;
  bool crossed = false;
  for_each_building_in_region(
      std::min(start_x, end_x),
      std::max(start_x, end_x),
      std::min(start_z, end_z),
      std::max(start_z, end_z),
      [&](const BuildingFootprint& footprint) {
        if (crossed || !(footprint.wall_link || footprint.wall_tower)) {
          return;
        }
        crossed = segment_hits_footprint(footprint, start_x, start_z, delta_x, delta_z);
      });
  return crossed;
}

void BuildingCollisionRegistry::set_authored_obstacles(
    std::vector<BuildingFootprint> obstacles) {
  m_authored_obstacles = std::move(obstacles);
  invalidate_blockers();
}

void BuildingCollisionRegistry::clear_authored_obstacles() {
  m_authored_obstacles.clear();
  invalidate_blockers();
}

namespace {

[[nodiscard]] auto circle_overlaps_footprint(const BuildingFootprint& building,
                                             float x,
                                             float z,
                                             float radius) -> bool {
  float const half_width = building.width / 2.0F;
  float const half_depth = building.depth / 2.0F;

  float const min_x = building.center_x - half_width;
  float const max_x = building.center_x + half_width;
  float const min_z = building.center_z - half_depth;
  float const max_z = building.center_z + half_depth;

  float const closest_x = std::clamp(x, min_x, max_x);
  float const closest_z = std::clamp(z, min_z, max_z);

  float const dx = x - closest_x;
  float const dz = z - closest_z;

  return (dx * dx) + (dz * dz) <= radius * radius;
}

[[nodiscard]] auto
point_in_footprint(const BuildingFootprint& building, float x, float z) -> bool {
  float const half_width = building.width / 2.0F;
  float const half_depth = building.depth / 2.0F;
  return x >= building.center_x - half_width && x <= building.center_x + half_width &&
         z >= building.center_z - half_depth && z <= building.center_z + half_depth;
}

[[nodiscard]] auto point_in_footprints(const std::vector<BuildingFootprint>& footprints,
                                       float x,
                                       float z) -> bool {
  return std::ranges::any_of(footprints, [x, z](const BuildingFootprint& footprint) {
    return point_in_footprint(footprint, x, z);
  });
}

[[nodiscard]] auto
circle_in_footprints(const std::vector<BuildingFootprint>& footprints,
                     float x,
                     float z,
                     float radius) -> bool {
  return std::ranges::any_of(
      footprints, [x, z, radius](const BuildingFootprint& footprint) {
        return circle_overlaps_footprint(footprint, x, z, radius);
      });
}

} // namespace

void FootprintGrid::build(const std::vector<BuildingFootprint>& buildings,
                          const std::vector<BuildingFootprint>& obstacles) {
  // Above this the footprints are spread too thin for a dense grid to pay;
  // the snapshot keeps scanning its lists instead.
  constexpr std::size_t k_max_cells = std::size_t{1} << 20U;

  m_built = false;
  m_cols = 0;
  m_rows = 0;
  m_cell_start.clear();
  m_refs.clear();
  m_building_count = buildings.size();
  m_obstacle_count = obstacles.size();
  if (buildings.size() >= k_obstacle_ref || obstacles.size() >= k_obstacle_ref) {
    return;
  }
  if (buildings.empty() && obstacles.empty()) {
    m_built = true;
    return;
  }

  float min_x = std::numeric_limits<float>::max();
  float min_z = std::numeric_limits<float>::max();
  float max_x = std::numeric_limits<float>::lowest();
  float max_z = std::numeric_limits<float>::lowest();
  auto const widen = [&](const BuildingFootprint& footprint) {
    min_x = std::min(min_x, footprint.center_x - footprint.width / 2.0F);
    max_x = std::max(max_x, footprint.center_x + footprint.width / 2.0F);
    min_z = std::min(min_z, footprint.center_z - footprint.depth / 2.0F);
    max_z = std::max(max_z, footprint.center_z + footprint.depth / 2.0F);
  };
  std::ranges::for_each(buildings, widen);
  std::ranges::for_each(obstacles, widen);
  if (!std::isfinite(min_x) || !std::isfinite(max_x) || !std::isfinite(min_z) ||
      !std::isfinite(max_z)) {
    return;
  }

  double const span_x = static_cast<double>(max_x) - static_cast<double>(min_x);
  double const span_z = static_cast<double>(max_z) - static_cast<double>(min_z);
  double const cols = std::floor(span_x / k_cell_size) + 1.0;
  double const rows = std::floor(span_z / k_cell_size) + 1.0;
  if (cols * rows > static_cast<double>(k_max_cells)) {
    return;
  }
  m_origin_x = min_x;
  m_origin_z = min_z;
  m_cols = static_cast<int>(cols);
  m_rows = static_cast<int>(rows);

  auto const cell_count =
      static_cast<std::size_t>(m_cols) * static_cast<std::size_t>(m_rows);
  auto const for_each_cell = [this](const BuildingFootprint& footprint, auto&& visit) {
    int const first_col =
        std::clamp(cell_of(footprint.center_x - footprint.width / 2.0F, m_origin_x),
                   0,
                   m_cols - 1);
    int const last_col =
        std::clamp(cell_of(footprint.center_x + footprint.width / 2.0F, m_origin_x),
                   0,
                   m_cols - 1);
    int const first_row =
        std::clamp(cell_of(footprint.center_z - footprint.depth / 2.0F, m_origin_z),
                   0,
                   m_rows - 1);
    int const last_row =
        std::clamp(cell_of(footprint.center_z + footprint.depth / 2.0F, m_origin_z),
                   0,
                   m_rows - 1);
    for (int row = first_row; row <= last_row; ++row) {
      for (int col = first_col; col <= last_col; ++col) {
        visit(static_cast<std::size_t>(row) * static_cast<std::size_t>(m_cols) +
              static_cast<std::size_t>(col));
      }
    }
  };

  m_cell_start.assign(cell_count + 1, 0U);
  auto const count = [&](const BuildingFootprint& footprint) {
    for_each_cell(footprint, [this](std::size_t cell) { ++m_cell_start[cell + 1]; });
  };
  std::ranges::for_each(buildings, count);
  std::ranges::for_each(obstacles, count);
  for (std::size_t cell = 0; cell < cell_count; ++cell) {
    m_cell_start[cell + 1] += m_cell_start[cell];
  }

  m_refs.resize(m_cell_start[cell_count]);
  std::vector<std::uint32_t> next(m_cell_start.begin(), m_cell_start.end() - 1);
  auto const place = [&](const BuildingFootprint& footprint, std::uint32_t ref) {
    for_each_cell(footprint,
                  [this, &next, ref](std::size_t cell) { m_refs[next[cell]++] = ref; });
  };
  for (std::uint32_t i = 0; i < buildings.size(); ++i) {
    place(buildings[i], i);
  }
  for (std::uint32_t i = 0; i < obstacles.size(); ++i) {
    place(obstacles[i], i | k_obstacle_ref);
  }
  m_built = true;
}

auto BuildingCollisionRegistry::is_point_in_building(
    float x, float z, Engine::Core::EntityID ignore_entity_id) const -> bool {
  bool inside = false;
  for_each_building_in_region(
      x, x, z, z, [&inside, x, z, ignore_entity_id](const BuildingFootprint& building) {
        if (inside ||
            (ignore_entity_id != 0 && building.entity_id == ignore_entity_id)) {
          return;
        }
        inside = point_in_footprint(building, x, z);
      });
  return inside || point_in_footprints(m_authored_obstacles, x, z);
}

auto BuildingCollisionRegistry::is_circle_overlapping_building(
    float x,
    float z,
    float radius,
    Engine::Core::EntityID ignore_entity_id) const -> bool {
  bool overlapping = false;
  float const reach = std::max(radius, 0.0F);
  for_each_building_in_region(
      x - reach,
      x + reach,
      z - reach,
      z + reach,
      [&overlapping, x, z, radius, ignore_entity_id](
          const BuildingFootprint& building) {
        if (overlapping ||
            (ignore_entity_id != 0 && building.entity_id == ignore_entity_id)) {
          return;
        }
        overlapping = circle_overlaps_footprint(building, x, z, radius);
      });
  return overlapping || circle_in_footprints(m_authored_obstacles, x, z, radius);
}

auto BuildingCollisionRegistry::footprint_snapshot() const
    -> BuildingFootprintSnapshot {
  BuildingFootprintSnapshot snapshot{m_buildings, m_authored_obstacles, {}};
  snapshot.build_grid();
  return snapshot;
}

namespace {

template <typename Footprint>
auto footprint_bounds(Footprint& footprint) {
  return std::tie(footprint.center_x,
                  footprint.center_z,
                  footprint.width,
                  footprint.depth,
                  footprint.owner_id,
                  footprint.entity_id,
                  footprint.grid_padding,
                  footprint.blocks_navigation,
                  footprint.wall_link,
                  footprint.wall_gate,
                  footprint.wall_tower,
                  footprint.body_center_x,
                  footprint.body_center_z,
                  footprint.body_width,
                  footprint.body_depth);
}

template <typename Footprint>
auto footprint_fields(Footprint& footprint) {
  return std::tuple_cat(footprint_bounds(footprint),
                        std::tie(footprint.body_half_x,
                                 footprint.body_half_z,
                                 footprint.body_cosine,
                                 footprint.body_sine,
                                 footprint.roof.eave,
                                 footprint.roof.rise,
                                 footprint.roof.ridge,
                                 footprint.roof.half_run,
                                 footprint.roof.ridge_along_z,
                                 footprint.roof.dock));
}

template <typename Footprint>
auto footprint_terraces(Footprint& footprint) {
  return std::tuple_cat(footprint_fields(footprint),
                        std::tie(footprint.roof.apron,
                                 footprint.roof.apron_low,
                                 footprint.roof.rim,
                                 footprint.roof.parapet));
}

template <typename Crown>
auto crown_fields(Crown& crown) {
  return std::tie(crown.x,
                  crown.z,
                  crown.half_x,
                  crown.half_z,
                  crown.top,
                  crown.rise,
                  crown.ridge_along_z);
}

template <typename Footprint>
auto footprint_shape(Footprint& footprint) {
  return std::tuple_cat(footprint_terraces(footprint),
                        crown_fields(footprint.roof.crowns[0]),
                        crown_fields(footprint.roof.crowns[1]),
                        crown_fields(footprint.roof.crowns[2]),
                        crown_fields(footprint.roof.crowns[3]),
                        std::tie(footprint.roof.arcade,
                                 footprint.roof.arcade_floor,
                                 footprint.roof.arcade_ceiling,
                                 footprint.roof.porch));
}

template <typename Footprint>
auto footprint_with_walls(Footprint& footprint) {
  auto& walls = footprint.roof.walls;
  return std::tuple_cat(footprint_shape(footprint),
                        std::tie(walls.x, walls.z, walls.half_x, walls.half_z));
}

auto write_footprints(const std::vector<BuildingFootprint>& footprints) -> QJsonArray {
  QJsonArray rows;
  for (const auto& footprint : footprints) {
    rows.append(Game::CheckpointValues::write_tuple(footprint_with_walls(footprint)));
  }
  return rows;
}

auto read_footprints(const QJsonValue& value,
                     std::vector<BuildingFootprint>& footprints) -> bool {
  if (!value.isArray()) {
    return false;
  }
  constexpr float max_coordinate = std::numeric_limits<int>::max() / 4;
  for (const auto row : value.toArray()) {
    auto& footprint = footprints.emplace_back(0.0F, 0.0F, 0.0F, 0.0F, 0, 0);
    // Earlier snapshots saved walls that filled the lot, before that a plain roof, and
    // before that only the axis-aligned body, which stays solid.
    if (!Game::CheckpointValues::read_tuple(row, footprint_with_walls(footprint)) &&
        !Game::CheckpointValues::read_tuple(row, footprint_shape(footprint)) &&
        !Game::CheckpointValues::read_tuple(row, footprint_terraces(footprint)) &&
        !Game::CheckpointValues::read_tuple(row, footprint_fields(footprint))) {
      if (!Game::CheckpointValues::read_tuple(row, footprint_bounds(footprint))) {
        return false;
      }
      footprint.body_half_x = footprint.body_width * 0.5F;
      footprint.body_half_z = footprint.body_depth * 0.5F;
    }
    if (std::abs(footprint.center_x) > max_coordinate ||
        std::abs(footprint.center_z) > max_coordinate) {
      return false;
    }
  }
  return true;
}

} // namespace

auto BuildingCollisionRegistry::capture_checkpoint() const -> QJsonObject {
  QJsonArray passages;
  for (const auto& passage : m_navigation_passages) {
    passages.append(Game::CheckpointValues::write(passage.center_x,
                                                  passage.center_z,
                                                  passage.width,
                                                  passage.depth,
                                                  passage.source_entity_id));
  }
  return {{"buildings", write_footprints(m_buildings)},
          {"obstacles", write_footprints(m_authored_obstacles)},
          {"passages", passages}};
}

auto BuildingCollisionRegistry::restore_checkpoint(const QJsonObject& state) -> bool {
  std::vector<BuildingFootprint> buildings;
  std::vector<BuildingFootprint> obstacles;
  const auto passages_state = state.value("passages");
  if (!read_footprints(state.value("buildings"), buildings) ||
      !read_footprints(state.value("obstacles"), obstacles) ||
      !passages_state.isArray()) {
    return false;
  }
  std::vector<NavigationPassage> passages;
  for (const auto row : passages_state.toArray()) {
    auto& passage = passages.emplace_back();
    if (!Game::CheckpointValues::read(row,
                                      passage.center_x,
                                      passage.center_z,
                                      passage.width,
                                      passage.depth,
                                      passage.source_entity_id)) {
      return false;
    }
  }
  std::map<Engine::Core::EntityID, std::size_t> indices;
  for (std::size_t index = 0; index < buildings.size(); ++index) {
    const auto id = buildings[index].entity_id;
    if (id == 0 || !indices.emplace(id, index).second) {
      return false;
    }
  }
  m_buildings = std::move(buildings);
  m_authored_obstacles = std::move(obstacles);
  m_navigation_passages = std::move(passages);
  m_entity_to_index = std::move(indices);
  m_spatial_buckets.clear();
  m_max_half_extent = 0.0F;
  for (const auto& footprint : m_buildings) {
    add_to_spatial_index(footprint);
  }
  invalidate_blockers();
  return true;
}

auto BuildingFootprintSnapshot::is_point_in_building(float x, float z) const -> bool {
  if (!grid.covers(buildings.size(), obstacles.size())) {
    return point_in_footprints(buildings, x, z) || point_in_footprints(obstacles, x, z);
  }
  return grid.any_near(x, z, 0.0F, [this, x, z](std::uint32_t ref) {
    return point_in_footprint((ref & FootprintGrid::k_obstacle_ref) != 0U
                                  ? obstacles[ref & ~FootprintGrid::k_obstacle_ref]
                                  : buildings[ref],
                              x,
                              z);
  });
}

auto BuildingFootprintSnapshot::is_circle_overlapping_building(
    float x, float z, float radius) const -> bool {
  if (!grid.covers(buildings.size(), obstacles.size())) {
    return circle_in_footprints(buildings, x, z, radius) ||
           circle_in_footprints(obstacles, x, z, radius);
  }
  return grid.any_near(
      x, z, std::max(radius, 0.0F), [this, x, z, radius](std::uint32_t ref) {
        return circle_overlaps_footprint(
            (ref & FootprintGrid::k_obstacle_ref) != 0U
                ? obstacles[ref & ~FootprintGrid::k_obstacle_ref]
                : buildings[ref],
            x,
            z,
            radius);
      });
}

auto BuildingCollisionRegistry::point_in_navigation_passage(float x,
                                                            float z) const -> bool {
  for (const auto& passage : m_navigation_passages) {
    if (std::abs(x - passage.center_x) <= passage.width * 0.5F + 0.5F &&
        std::abs(z - passage.center_z) <= passage.depth * 0.5F + 0.5F) {
      return true;
    }
  }
  return false;
}

void BuildingCollisionRegistry::set_navigation_passages(
    std::vector<NavigationPassage> passages) {
  auto same_rect = [](const NavigationPassage& lhs, const NavigationPassage& rhs) {
    constexpr float k_epsilon = 1.0e-3F;
    return std::fabs(lhs.center_x - rhs.center_x) < k_epsilon &&
           std::fabs(lhs.center_z - rhs.center_z) < k_epsilon &&
           std::fabs(lhs.width - rhs.width) < k_epsilon &&
           std::fabs(lhs.depth - rhs.depth) < k_epsilon &&
           lhs.source_entity_id == rhs.source_entity_id;
  };

  if (m_navigation_passages.size() == passages.size() &&
      std::equal(m_navigation_passages.begin(),
                 m_navigation_passages.end(),
                 passages.begin(),
                 same_rect)) {
    return;
  }

  auto mark_dirty = [this](const std::vector<NavigationPassage>& list) {
    for (const auto& passage : list) {
      announce_region_dirty(
          *this, passage.center_x, passage.center_z, passage.width, passage.depth);
    }
  };

  mark_dirty(m_navigation_passages);
  m_navigation_passages = std::move(passages);
  mark_dirty(m_navigation_passages);
}

void BuildingCollisionRegistry::clear() {
  m_buildings.clear();
  m_entity_to_index.clear();
  m_navigation_passages.clear();
  m_authored_obstacles.clear();
  m_spatial_buckets.clear();
  m_max_half_extent = 0.0F;
  invalidate_blockers();

  announce_grid_dirty(*this);
  announce_obstruction_released_everywhere(*this);
}

void BuildingCollisionRegistry::set_grid_padding(float padding) {
  s_grid_padding = padding;

  announce_grid_dirty(instance());
}

auto BuildingCollisionRegistry::get_grid_padding() -> float {
  return s_grid_padding;
}

} // namespace Game::Systems
