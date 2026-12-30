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
#include "../core/component_economy.h"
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
        {"barricade", {3.8F, 1.0F}},
        {"burning_oil", {1.6F, 1.6F}},
        {"snare_trap", {1.6F, 1.6F}},
        {"spikes", {2.4F, 1.2F}},
        {"incendiary_barrel", {1.0F, 1.0F}},
        {"wall_ladder", {0.6F, 0.9F}},
        {"wall_gate",
         {WallWalk::k_gatehouse.half_span() * 2.0F,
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

namespace {

constexpr float k_field_cell_size = 8.0F;

// All the ground it stands on or hangs over, with `margin` round its lot.
auto reach_of(const BuildingFootprint& building, float margin) -> TurnedBox {
  auto reach = ground_of(building, margin);
  for_each_mass(building,
                [&](const Mass& mass) { reach = box_around(reach, mass.ground); });
  return reach;
}

void announce_reach_dirty(BuildingCollisionRegistry& source,
                          const BuildingFootprint& building) {
  auto const reach = reach_of(building, 0.0F);
  announce_region_dirty(
      source, reach.center_x, reach.center_z, reach.half_x * 2.0F, reach.half_z * 2.0F);
}

} // namespace

void BuildingCollisionRegistry::refresh_fields() const {
  if (!m_fields_stale.load(std::memory_order_acquire)) {
    return;
  }
  const std::lock_guard<std::mutex> lock(m_fields_mutex);
  if (!m_fields_stale.load(std::memory_order_relaxed)) {
    return;
  }
  std::vector<TurnedBox> grounds;
  std::vector<TurnedBox> bodies;
  grounds.reserve(m_buildings.size() + m_authored_obstacles.size());
  for (auto const* list : {&m_buildings, &m_authored_obstacles}) {
    for (auto const& footprint : *list) {
      grounds.push_back(reach_of(footprint, footprint.grid_padding));
    }
  }
  // An authored obstacle only keeps the ground until its building stands there.
  for (auto const& building : m_buildings) {
    if (building.blocks_navigation) {
      for_each_solid_ground(building,
                            body_box_of(building),
                            [&](const TurnedBox& ground) { bodies.push_back(ground); });
    }
  }
  m_grounds.build(std::move(grounds), k_field_cell_size);
  m_solid_bodies.build(joined_end_to_end(std::move(bodies)), k_field_cell_size);
  m_fields_stale.store(false, std::memory_order_release);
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

// Something a tenement hangs out, from `x0` to `x1` along the wall and from `z0` to
// `z1` away from it.
auto hung_out(float x0, float x1, float z0, float z1, float bottom, float top)
    -> BuildingHanging {
  return {.plan = plan_of({.x = (x0 + x1) * 0.5F,
                           .z = (z0 + z1) * 0.5F,
                           .half_x = (x1 - x0) * 0.5F,
                           .half_z = (z1 - z0) * 0.5F}),
          .bottom = bottom * k_home_scale.vertical,
          .top = top * k_home_scale.vertical};
}

auto hung_out(const Town::Canopy& cover, float z0, float z1) -> BuildingHanging {
  return hung_out(
      cover.x0, cover.x1, z0, z1, cover.edge_y, (cover.wall_y + cover.edge_y) * 0.5F);
}

void hang_over_the_street(BuildingRoof& roof, int variant, bool punic) {
  namespace Lot = Town::TenementLot;
  auto const& traits = Town::tenement_traits(variant);
  auto next = roof.hangings.begin();
  if (traits.ground == Town::TenementGround::Shop) {
    auto const cloth = Town::shop_awning(variant, punic);
    *next++ = hung_out(cloth, Lot::k_front, Lot::k_front + cloth.reach);
  }
  if (traits.balcony_storey > 0) {
    auto const& bay = punic ? Town::k_punic_bay : Town::k_roman_balcony;
    float const floor = Town::tenement_floor(traits.balcony_storey);
    *next = hung_out(-bay.half_x,
                     bay.half_x,
                     Lot::k_front,
                     Lot::k_front + bay.reach,
                     floor + bay.below,
                     floor + bay.above);
  }
}

auto tenement_deck(int variant, bool punic) -> BuildingRoof {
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
                    .parapet = Lot::k_parapet * k_home_scale.vertical,
                    .walls = walls};
  if (terrace) {
    stand_on(roof, {Lot::k_roof_room, Lot::k_roof_shade});
  } else {
    stand_on(roof, {Lot::roof_vault(variant)});
  }
  return roof;
}

auto tenement_roof(int variant, bool punic) -> BuildingRoof {
  auto roof = tenement_deck(variant, punic);
  hang_over_the_street(roof, variant, punic);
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
  float const eave = (traits.wall_top + Lot::k_tiles) * k_home_scale.vertical;
  if (traits.roof == Shape::GableX) {
    return {.eave = eave,
            .rise = traits.wings.front().roof.rise * k_home_scale.vertical,
            .half_run = walls.half_z,
            .walls = walls};
  }
  if (traits.roof == Shape::Compluvium) {
    // The swept body meets the four walls at the lowest edge of the tiles.
    // Point contact on top follows the inward pitch in building_roof_height.
    constexpr float half = (Lot::k_eaves - Lot::k_court) * 0.5F;
    constexpr float offset = Lot::k_court + half;
    float const outer = traits.wall_top + Lot::k_atrium_bed + Lot::k_tiles;
    float const lip = outer - Lot::k_atrium_fall;
    return {.eave = outer * k_home_scale.vertical,
            .rise = Lot::k_atrium_fall * k_home_scale.vertical,
            .half_run = (Lot::k_eaves - Lot::k_court) * k_home_scale.horizontal,
            .crowns = {crown_of({0, 0, Lot::k_court, Lot::k_court, Lot::k_floor},
                                k_home_scale),
                       crown_of({-offset, 0, half, Lot::k_eaves, lip}, k_home_scale),
                       crown_of({offset, 0, half, Lot::k_eaves, lip}, k_home_scale),
                       crown_of({0, -offset, Lot::k_court, half, lip}, k_home_scale),
                       crown_of({0, offset, Lot::k_court, half, lip}, k_home_scale)},
            .walls = walls,
            .layout = BuildingLayout::RomanAtrium};
  }
  BuildingRoof roof{
      .eave = eave, .ridge_along_z = traits.roof == Shape::GableZ, .walls = walls};
  auto next = roof.crowns.begin();
  for (auto const& wing : traits.wings) {
    if (wing.roof.top > 0.0F) {
      float const tiles = wing.roof.rise > 0.0F ? Lot::k_tiles : 0.0F;
      *next++ = crown_of(wing.roof, k_home_scale, tiles, wing.along_z);
    }
  }
  if (traits.roof == Shape::Garden) {
    *next = crown_of({0, 0, Lot::k_court, Lot::k_court, Lot::k_floor}, k_home_scale);
  }
  return roof;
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
          .porch = true,
          .layout = BuildingLayout::RomanTemple};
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
                     veranda},
          .layout = BuildingLayout::RomanBarracks};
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
                       crown_of(Stables::k_loft),
                       crown_of(Stables::k_steps),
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
    namespace Fabrica = Town::FabricaLot;
    return {.eave = Town::k_yard_ground,
            .rim = Fabrica::k_fence,
            .parapet = Fabrica::k_fence_top - Town::k_yard_ground,
            .crowns = {crown_of(Fabrica::k_gate), crown_of(Fabrica::k_hall)}};
  }
  return {};
}

// Its walls stand under the crown, inside the steps of its foot.
auto watchtower_roof(bool punic) -> BuildingRoof {
  namespace Lot = Town::TowerLot;
  constexpr auto scale = Game::Units::building_spawn_scale("defense_tower");
  auto const& deck = punic ? Lot::k_punic : Lot::k_roman;
  float const wall = deck.half * scale.horizontal;
  BuildingRoof roof{.eave = deck.top * scale.vertical,
                    .rim = 2.0F * Lot::k_parapet_wall * scale.horizontal,
                    .parapet = deck.parapet * scale.vertical,
                    .walls = {.half_x = wall, .half_z = wall}};
  float const at = deck.half - deck.corner_half;
  auto const corner = [&](float side_x, float side_z) {
    return crown_of(
        {side_x * at, side_z * at, deck.corner_half, deck.corner_half, deck.corner_top},
        scale);
  };
  roof.crowns = {corner(1.0F, 1.0F),
                 corner(-1.0F, 1.0F),
                 corner(1.0F, -1.0F),
                 corner(-1.0F, -1.0F)};
  if (!punic) {
    constexpr auto shelter = Lot::k_roman_shelter;
    constexpr float half = shelter.half * scale.horizontal;
    roof.hangings.front() = {.plan = {.half_x = half, .half_z = half},
                             .bottom = shelter.bottom * scale.vertical,
                             .top = (shelter.eave + (shelter.rise * 0.5F)) *
                                    scale.vertical};
  }
  return roof;
}

// The two markets share a square. The renderer turns it towards -X once
// the stalls, pillars and well have been placed in its original frame.
auto market_square(BuildingRoof roof, bool punic) -> BuildingRoof {
  namespace Square = Town::MarketSquareLot;
  static constexpr auto scale = Game::Units::building_spawn_scale("marketplace");
  auto const booth = [](float side) {
    constexpr auto tent = Square::k_booth;
    return crown_of({-tent.z,
                     side * tent.x,
                     tent.half_z + 0.05F,
                     tent.half_x + 0.05F,
                     tent.top,
                     tent.rise},
                    scale);
  };
  auto const pillar = [](float side) {
    constexpr auto post = Square::k_pillar;
    return crown_of(
        {-post.z, side * post.x, post.half_z, post.half_x, post.top + post.rise},
        scale);
  };
  constexpr float rim = Town::RomanMarketLot::k_yard + Square::k_rim_height;
  constexpr float r = Square::k_well_radius;
  auto const well = crown_of(
      {-Square::k_well_z, 0.0F, r, r, punic ? Square::k_beam + 0.026F : rim + 0.30F},
      scale);
  roof.crowns = {booth(-1.0F), booth(1.0F), pillar(-1.0F), pillar(1.0F), well};
  return roof;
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
    return watchtower_roof(terrace);
  }
  if (type == "temple" && terrace && style == "admiralty") {
    return {.eave = 4.62F,
            .crowns = {BuildingRoofCrown{.x = -0.5F,
                                         .half_x = 2.30F,
                                         .half_z = 2.30F,
                                         .top = 10.32F,
                                         .rise = 1.08F}}};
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
        .crowns = {BuildingRoofCrown{
                       .x = (Temple::k_porch_front + Temple::k_shrine_front) * 0.5F * h,
                       .z = 0.0F,
                       .half_x =
                           (Temple::k_shrine_front - Temple::k_porch_front) * 0.5F * h,
                       .half_z = Temple::k_porch_half_z * h,
                       .top = Temple::k_porch_top * v},
                   BuildingRoofCrown{.x = Temple::k_attic_x * h,
                                     .z = 0.0F,
                                     .half_x = Temple::k_attic_half_x * h,
                                     .half_z = Temple::k_attic_half_z * h,
                                     .top = Temple::k_attic_top * v},
                   beside_porch(-1.0F),
                   beside_porch(1.0F)},
        .layout = BuildingLayout::PunicTemple};
  }
  if (type == "temple") {
    return roman_temple_roof(lot);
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
                             Keep::k_gate_top)},
            .layout = BuildingLayout::PunicBarracks};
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
                                         .top = store.top * scale.vertical}},
            .layout = BuildingLayout::Farm};
  }
  if (type != "marketplace") {
    return yard_roof(lot, type);
  }
  namespace Walk = Game::Units::LandmarkWalk;
  if (style == "trajan_column" && !terrace) {
    return {.eave = 2.98F * Walk::k_vertical,
            .crowns = {BuildingRoofCrown{
                .half_x = 1.12F, .half_z = 1.12F, .top = 14.26F * Walk::k_vertical}}};
  }
  if (style == "triumphal_arch" && !terrace) {
    return {.eave = 10.40F * Walk::k_vertical, .hall = Walk::Hall::Arch};
  }
  if (style == "pantheon" && !terrace) {
    return {.eave = 8.60F * Walk::k_vertical, .hall = Walk::Hall::Pantheon};
  }
  if (style == "curia_julia" && !terrace) {
    namespace Senate = Walk::Senate;
    return {.eave = Senate::k_eave * Walk::k_vertical,
            .rise = Senate::k_rise * Walk::k_vertical,
            .half_run = Senate::k_roof_half,
            .ridge_along_z = true,
            .hall = Walk::Hall::Senate};
  }
  if (style == "byrsa_palace" && terrace) {
    namespace Palace = Walk::Palace;
    auto const tower = [](float x) {
      return BuildingRoofCrown{.x = x,
                               .z = Palace::k_tower_z,
                               .half_x = 2.70F,
                               .half_z = 3.40F,
                               .top = Palace::k_tower_top * Walk::k_vertical};
    };
    return {
        .eave = Palace::k_roof * Walk::k_vertical,
        .crowns = {BuildingRoofCrown{.z = -2.0F,
                                     .half_x = 6.25F,
                                     .half_z = 7.85F,
                                     .top = Palace::k_pavilion_top * Walk::k_vertical},
                   tower(-Palace::k_tower_x),
                   tower(Palace::k_tower_x)},
        .hall = Walk::Hall::Palace};
  }
  if (!terrace && style.starts_with("colosseum")) {
    // The stands climb towards local +Z. The recessed aisle stays level at
    // the fifth row until it meets the arch below the upper seats.
    BuildingRoof roof{
        .eave = 1.54F,
        .rise = 9.40F,
        .ridge = 5.0F,
        .half_run = 12.0F,
        .crowns = {
            BuildingRoofCrown{.z = 6.0F, .half_x = 2.6F, .half_z = 1.5F, .top = 16.21F},
            BuildingRoofCrown{
                .z = -1.795F, .half_x = 0.72F, .half_z = 1.455F, .top = 4.54F}}};
    if (style.ends_with("_left") || style.ends_with("_right")) {
      float const side = style.ends_with("_left") ? -1.F : 1.F;
      roof.hangings.front() = {
          .plan = {.x = 5.1F * side, .z = 5.8F, .half_x = 2.6F, .half_z = 1.1F},
          .bottom = 8.F,
          .top = 16.21F};
    }
    return roof;
  }
  if (style.empty() && !terrace) {
    namespace Square = Town::RomanMarketLot;
    constexpr auto scale = Game::Units::building_spawn_scale("marketplace");
    BuildingRoof square{
        .eave = Square::k_roof_low * scale.vertical,
        .rise = (Square::k_roof_high - Square::k_roof_low) * scale.vertical,
        .ridge = Square::k_range_back * scale.horizontal,
        .half_run = (Square::k_range_back - Square::k_range_front) * scale.horizontal,
        .ridge_along_z = true,
        .apron = Square::k_yard * scale.vertical,
        .apron_low = true};
    return market_square(square, terrace);
  }
  if (style.empty() && terrace) {
    namespace Square = Town::PunicMarketLot;
    constexpr auto scale = Game::Units::building_spawn_scale("marketplace");
    BuildingRoof square{.eave = Square::k_range_roof * scale.vertical,
                        .ridge = (Square::k_range_front + Square::k_range_back) * 0.5F *
                                 scale.horizontal,
                        .half_run = (Square::k_range_back - Square::k_range_front) *
                                    0.5F * scale.horizontal,
                        .ridge_along_z = true,
                        .apron = Square::k_yard * scale.vertical,
                        .apron_low = true};
    return market_square(square, terrace);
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
  if (style == "stable") {
    namespace Stable = Town::StableLot;
    static constexpr auto scale = Game::Units::building_spawn_scale("marketplace");
    auto const crown = [](const Town::Block& block, float rise) {
      return BuildingRoofCrown{.x = block.x * scale.horizontal,
                               .z = block.z * scale.horizontal,
                               .half_x = block.half_x * scale.horizontal,
                               .half_z = block.half_z * scale.horizontal,
                               .top = block.top * scale.vertical,
                               .rise = rise * scale.vertical};
    };
    return {.eave = Stable::k_yard * scale.vertical,
            .crowns = {crown(Stable::k_stalls, terrace ? 0.0F : Stable::k_stalls.rise),
                       crown(Stable::k_trough, 0.0F),
                       crown(Stable::k_hay, 0.0F)}};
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
  auto nav = get_building_size(building_type);
  auto body = get_building_body(building_type);
  float padding = get_building_grid_padding(building_type);
  if (building != nullptr && building_type == "marketplace") {
    std::string_view const style = building->visual_style;
    auto const nation = Game::Visuals::nation_asset_slug(building->original_nation_id);
    auto const* plan = Game::Units::find_marketplace_landmark_plan(style);
    if (plan != nullptr && nation == (style == "byrsa_palace" ? "carthage" : "roman")) {
      nav = {plan->width, plan->depth};
      body = {plan->width, plan->depth, 0, 0};
      if (style.starts_with("colosseum")) {
        // The axis-aligned cells of two tilted bays approach the gate axis.
        padding = 0.1F;
      }
    }
  }
  BuildingSize const size = axis_aligned_size(nav, facing_degrees);
  BuildingFootprint lot(center_x, center_z, size.width, size.depth, 0, 0);
  lot.grid_padding = padding;
  if (const auto type = Game::Units::spawn_typeFromString(building_type);
      type && Game::Units::is_ground_trap(*type)) {
    lot.blocks_navigation = false;
  }
  lot.wall_link = is_wall_link_building_type(building_type);
  lot.wall_gate = building_type == "wall_gate";
  lot.wall_tower = is_wall_tower_building_type(building_type);
  // Until the wall network knows better, a piece of wall just runs on.
  auto const facing = direction_from_yaw_degrees(facing_degrees);
  lot.wall.inward = {.x = facing.x, .z = facing.z};
  lay_body(lot, body, facing_degrees);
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

  auto footprint =
      describe_building(building_type, center_x, center_z, facing_degrees, building);
  footprint.owner_id = owner_id;
  footprint.entity_id = entity_id;
  register_footprint(footprint);
}

void BuildingCollisionRegistry::register_footprint(const BuildingFootprint& footprint) {
  m_buildings.push_back(footprint);
  m_entity_to_index[footprint.entity_id] = m_buildings.size() - 1;
  invalidate_fields();
  announce_reach_dirty(*this, footprint);
}

void BuildingCollisionRegistry::shape_wall(Engine::Core::EntityID entity_id,
                                           const WallWalk::WallPiece& piece,
                                           float facing_degrees) {
  auto const at = m_entity_to_index.find(entity_id);
  if (at == m_entity_to_index.end()) {
    return;
  }
  auto& wall = m_buildings[at->second];
  std::string const type = wall.wall_gate ? "wall_gate" : "wall_segment";
  auto shaped = describe_building(type, wall.center_x, wall.center_z, facing_degrees);
  shaped.wall = piece;
  if (wall.wall == shaped.wall && wall.width == shaped.width &&
      wall.depth == shaped.depth) {
    return;
  }
  shaped.owner_id = wall.owner_id;
  shaped.entity_id = wall.entity_id;
  shaped.grid_padding = wall.grid_padding;
  auto const before = std::exchange(wall, shaped);
  invalidate_fields();
  announce_reach_dirty(*this, before);
  announce_reach_dirty(*this, shaped);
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

void BuildingCollisionRegistry::apply_building_body(Engine::Core::EntityID entity_id,
                                                    const std::string& building_type,
                                                    float facing_degrees) {
  auto it = m_entity_to_index.find(entity_id);
  if (it == m_entity_to_index.end()) {
    return;
  }
  lay_body(m_buildings[it->second], get_building_body(building_type), facing_degrees);
  invalidate_fields();
}

void BuildingCollisionRegistry::show_wear(Engine::Core::EntityID entity_id,
                                          int health,
                                          int max_health) {
  bool const battered = Game::Units::is_battered(health, max_health);
  auto const it = m_entity_to_index.find(entity_id);
  if (it == m_entity_to_index.end() ||
      m_buildings[it->second].roof.battered == battered) {
    return;
  }
  m_buildings[it->second].roof.battered = battered;
  invalidate_fields();
}

void BuildingCollisionRegistry::show_stockpile(
    Engine::Core::EntityID entity_id, const Engine::Core::StockpileComponent& stores) {
  namespace Yard = Game::Visuals::Town::StockYardLot;
  auto const it = m_entity_to_index.find(entity_id);
  if (it == m_entity_to_index.end()) {
    return;
  }
  auto& lot = m_buildings[it->second];
  auto const counts = Yard::counts_of(stores);
  if (lot.stock == counts) {
    return;
  }
  auto const before = std::exchange(lot.stock, counts);
  if (!lot.roof.has_stock_yard()) {
    // A shrine hides the stores until the hall is recaptured.
    return;
  }
  invalidate_fields();
  auto const yard = box_on(
      lot,
      {Yard::k_center_x, Yard::k_center_z, Yard::k_half_width, Yard::k_half_depth});
  announce_region_dirty(*this,
                        yard.center_x,
                        yard.center_z,
                        2.0F * yard.bounds_half_x(),
                        2.0F * yard.bounds_half_z());
  for (std::size_t i = 0; i < counts.size(); ++i) {
    if (counts.at(i) < before.at(i)) {
      announce_obstruction_released_at(*this, yard.center_x, yard.center_z);
      break;
    }
  }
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
    m_buildings[it->second].roof = {.layout = footprint.roof.layout};
  } else if (footprint.roof.eave <= 0.0F) {
    Engine::Core::BuildingComponent hall;
    hall.original_nation_id = footprint.roof.layout == BuildingLayout::PunicBarracks
                                  ? NationID::Carthage
                                  : NationID::RomanRepublic;
    m_buildings[it->second].roof = roof_for(m_buildings[it->second], "barracks", &hall);
  }
  announce_reach_dirty(*this, footprint);
  announce_reach_dirty(*this, m_buildings[it->second]);
}

void BuildingCollisionRegistry::unregister_building(Engine::Core::EntityID entity_id) {
  auto it = m_entity_to_index.find(entity_id);
  if (it == m_entity_to_index.end()) {
    return;
  }

  size_t const index = it->second;

  auto const gone = m_buildings[index];

  if (index != m_buildings.size() - 1) {
    std::swap(m_buildings[index], m_buildings.back());

    m_entity_to_index[m_buildings[index].entity_id] = index;
  }

  m_buildings.pop_back();
  m_entity_to_index.erase(entity_id);

  release_authored_obstacles_within(
      gone.center_x, gone.center_z, gone.width, gone.depth);

  announce_reach_dirty(*this, gone);
  announce_obstruction_released_at(*this, gone.center_x, gone.center_z);
}

void BuildingCollisionRegistry::release_authored_obstacles_within(float center_x,
                                                                  float center_z,
                                                                  float width,
                                                                  float depth) {

  float const half_width = width / 2.0F;
  float const half_depth = depth / 2.0F;

  invalidate_fields();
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
  auto const before = m_buildings[index];

  float const body_offset_x = m_buildings[index].body_center_x - old_x;
  float const body_offset_z = m_buildings[index].body_center_z - old_z;

  m_buildings[index].center_x = center_x;
  m_buildings[index].center_z = center_z;
  m_buildings[index].body_center_x = center_x + body_offset_x;
  m_buildings[index].body_center_z = center_z + body_offset_z;
  invalidate_fields();

  announce_reach_dirty(*this, before);
  announce_reach_dirty(*this, m_buildings[index]);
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
  invalidate_fields();

  announce_reach_dirty(*this, footprint);
}

auto BuildingCollisionRegistry::find_building(Engine::Core::EntityID entity_id) const
    -> const BuildingFootprint* {
  auto it = m_entity_to_index.find(entity_id);
  return it == m_entity_to_index.end() ? nullptr : &m_buildings[it->second];
}

auto BuildingCollisionRegistry::is_point_in_blocking_building(float x,
                                                              float z) const -> bool {
  bool inside = false;
  for_each_blocker_near(x, z, 0.0F, [&](const BuildingFootprint& footprint) {
    inside = inside || lot_of(footprint).distance_to({.x = x, .z = z}) <= 0.0F;
  });
  return inside;
}

auto BuildingCollisionRegistry::is_rect_overlapping_blocking_building(
    float min_x,
    float max_x,
    float min_z,
    float max_z,
    Engine::Core::EntityID ignore_entity_id) const -> bool {
  float const half_x = (max_x - min_x) * 0.5F;
  float const half_z = (max_z - min_z) * 0.5F;
  float const x = min_x + half_x;
  float const z = min_z + half_z;
  bool overlapping = false;
  for_each_blocker_near(
      x, z, std::max(half_x, half_z), [&](const BuildingFootprint& footprint) {
        auto const lot = lot_of(footprint);
        overlapping =
            overlapping ||
            ((ignore_entity_id == 0 || footprint.entity_id != ignore_entity_id) &&
             std::abs(lot.center_x - x) < lot.half_x + half_x &&
             std::abs(lot.center_z - z) < lot.half_z + half_z);
      });
  return overlapping;
}

auto BuildingCollisionRegistry::blocking_penetration_depth(float x,
                                                           float z) const -> float {
  float depth = 0.0F;
  for_each_blocker_near(x, z, 0.0F, [&](const BuildingFootprint& footprint) {
    depth = std::max(depth, -lot_of(footprint).distance_to({.x = x, .z = z}));
  });
  return depth;
}

namespace {

[[nodiscard]] auto
line_meets(const TurnedBox& box, PlanarPoint start, PlanarPoint end) -> bool {
  auto const from = box.local(start);
  auto const to = box.local(end);
  return segment_box_span(
             from.x, from.z, to.x - from.x, to.z - from.z, box.half_x, box.half_z)
      .has_value();
}

} // namespace

auto BuildingCollisionRegistry::segment_crosses_blocking_building(
    float start_x, float start_z, float end_x, float end_z) const -> bool {
  PlanarPoint const start{.x = start_x, .z = start_z};
  PlanarPoint const end{.x = end_x, .z = end_z};
  auto const middle = (start + end) * 0.5F;
  bool crossed = false;
  for_each_blocker_near(middle.x,
                        middle.z,
                        planar_length(end - start) * 0.5F,
                        [&](const BuildingFootprint& footprint) {
                          auto const lot = lot_of(footprint);
                          crossed = crossed || (lot.distance_to(start) > 0.0F &&
                                                lot.distance_to(end) > 0.0F &&
                                                line_meets(lot, start, end));
                        });
  return crossed;
}

auto BuildingCollisionRegistry::segment_crosses_wall(float start_x,
                                                     float start_z,
                                                     float end_x,
                                                     float end_z) const -> bool {
  PlanarPoint const start{.x = start_x, .z = start_z};
  PlanarPoint const end{.x = end_x, .z = end_z};
  bool crossed = false;
  for_each_building_in_region(
      std::min(start_x, end_x),
      std::max(start_x, end_x),
      std::min(start_z, end_z),
      std::max(start_z, end_z),
      [&](const BuildingFootprint& footprint) {
        crossed = crossed || ((footprint.wall_link || footprint.wall_tower) &&
                              line_meets(lot_of(footprint), start, end));
      });
  return crossed;
}

void BuildingCollisionRegistry::set_authored_obstacles(
    std::vector<BuildingFootprint> obstacles) {
  m_authored_obstacles = std::move(obstacles);
  invalidate_fields();
}

void BuildingCollisionRegistry::clear_authored_obstacles() {
  m_authored_obstacles.clear();
  invalidate_fields();
}

auto BuildingCollisionRegistry::is_point_in_building(
    float x, float z, Engine::Core::EntityID ignore_entity_id) const -> bool {
  return is_circle_overlapping_building(x, z, 0.0F, ignore_entity_id);
}

auto BuildingCollisionRegistry::is_circle_overlapping_building(
    float x,
    float z,
    float radius,
    Engine::Core::EntityID ignore_entity_id) const -> bool {
  bool overlapping = false;
  for_each_footprint_near(x, z, radius, [&](const BuildingFootprint& footprint) {
    overlapping = overlapping ||
                  ((ignore_entity_id == 0 || footprint.entity_id != ignore_entity_id) &&
                   lot_of(footprint).distance_to({.x = x, .z = z}) <= radius);
  });
  return overlapping;
}

auto BuildingCollisionRegistry::footprint_snapshot() const
    -> BuildingFootprintSnapshot {
  std::vector<TurnedBox> lots;
  lots.reserve(m_buildings.size() + m_authored_obstacles.size());
  for (auto const* list : {&m_buildings, &m_authored_obstacles}) {
    std::ranges::transform(*list, std::back_inserter(lots), lot_of);
  }
  BuildingFootprintSnapshot snapshot;
  snapshot.lots.build(std::move(lots), k_field_cell_size);
  return snapshot;
}

namespace {

template <typename Plan>
auto plan_fields(Plan& plan) {
  return std::tie(plan.x, plan.z, plan.half_x, plan.half_z);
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

template <typename Hanging>
auto hanging_fields(Hanging& hanging) {
  return std::tuple_cat(plan_fields(hanging.plan),
                        std::tie(hanging.bottom, hanging.top));
}

template <typename Roof>
auto roof_fields(Roof& roof) {
  auto const crowns =
      std::apply([](auto&... crown) { return std::tuple_cat(crown_fields(crown)...); },
                 roof.crowns);
  auto const hangings = std::apply(
      [](auto&... hanging) { return std::tuple_cat(hanging_fields(hanging)...); },
      roof.hangings);
  return std::tuple_cat(std::tie(roof.eave,
                                 roof.rise,
                                 roof.ridge,
                                 roof.half_run,
                                 roof.ridge_along_z,
                                 roof.dock,
                                 roof.apron,
                                 roof.apron_low,
                                 roof.rim,
                                 roof.parapet,
                                 roof.arcade,
                                 roof.arcade_floor,
                                 roof.arcade_ceiling,
                                 roof.porch,
                                 roof.hall,
                                 roof.battered,
                                 roof.layout),
                        plan_fields(roof.walls),
                        crowns,
                        hangings);
}

// A footprint as a checkpoint keeps it. No other build than the one that wrote it reads
// it again.
template <typename Footprint>
auto footprint_fields(Footprint& footprint) {
  return std::tuple_cat(std::tie(footprint.center_x,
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
                                 footprint.wall.connections,
                                 footprint.wall.inward.x,
                                 footprint.wall.inward.z,
                                 footprint.wall.walk,
                                 footprint.wall.stair,
                                 footprint.wall.ladder,
                                 footprint.body_center_x,
                                 footprint.body_center_z,
                                 footprint.body_width,
                                 footprint.body_depth,
                                 footprint.body_half_x,
                                 footprint.body_half_z,
                                 footprint.body_cosine,
                                 footprint.body_sine,
                                 footprint.stock[0],
                                 footprint.stock[1],
                                 footprint.stock[2],
                                 footprint.stock[3]),
                        roof_fields(footprint.roof));
}

auto write_footprints(const std::vector<BuildingFootprint>& footprints) -> QJsonArray {
  QJsonArray rows;
  for (const auto& footprint : footprints) {
    rows.append(Game::CheckpointValues::write_tuple(footprint_fields(footprint)));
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
    if (!Game::CheckpointValues::read_tuple(row, footprint_fields(footprint)) ||
        std::ranges::any_of(Town::StockYardLot::k_stock_loads,
                            [&](auto load) {
                              return footprint.stock.at(
                                         static_cast<std::size_t>(load)) >
                                     Town::StockYardLot::stock_pieces(load);
                            }) ||
        std::abs(footprint.center_x) > max_coordinate ||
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
  invalidate_fields();
  return true;
}

auto BuildingFootprintSnapshot::is_circle_overlapping_building(
    float x, float z, float radius) const -> bool {
  bool overlapping = false;
  lots.for_each_within({.x = x, .z = z}, radius, radius, [&](std::uint32_t index) {
    overlapping =
        overlapping || lots.boxes()[index].distance_to({.x = x, .z = z}) <= radius;
  });
  return overlapping;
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
  invalidate_fields();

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
