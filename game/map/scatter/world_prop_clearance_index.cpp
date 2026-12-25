#include "game/map/scatter/world_prop_clearance_index.h"

#include <algorithm>
#include <memory>
#include <mutex>
#include <utility>
#include <vector>

#include "game/map/terrain_service.h"

namespace Game::Map {

using Game::Systems::TurnedBox;

void WorldPropClearanceIndex::rebuild(const std::vector<WorldProp>& props,
                                      float cell_size) {
  m_props.clear();
  std::vector<TurnedBox> ground;
  for (auto prop : props) {
    if (!is_solid_world_prop_type(prop.type)) {
      continue;
    }
    // A round stem has no facing: its box stays square to the world, so the
    // corners that push and detour work from do not swing with the tree.
    prop.rotation = world_prop_blocks_only_its_stem(prop.type) ? 0.0F : prop.rotation;
    auto const extents = world_prop_ground_half_extents(prop.type, prop.scale);
    auto const frame = world_prop_frame(prop.rotation);
    m_props.push_back(prop);
    ground.push_back({.center_x = prop.x,
                      .center_z = prop.z,
                      .half_x = extents.x,
                      .half_z = extents.z,
                      .cosine = frame.cosine,
                      .sine = -frame.sine});
  }
  m_ground.build(std::move(ground), std::max(cell_size, 0.5F));
}

auto WorldPropClearanceIndex::overlaps(float world_x,
                                       float world_z,
                                       float radius) const -> bool {
  return overlap_depth(world_x, world_z, radius) > 0.0F;
}

auto WorldPropClearanceIndex::overlap_depth(float world_x,
                                            float world_z,
                                            float radius) const -> float {
  float const reach = std::max(radius, 0.0F);
  float deepest = 0.0F;
  m_ground.for_each_near({.x = world_x, .z = world_z}, reach, [&](std::size_t index) {
    auto const& prop = m_props[index];
    deepest = std::max(deepest,
                       world_prop_overlap_depth(prop.type,
                                                prop.scale,
                                                prop.x,
                                                prop.z,
                                                prop.rotation,
                                                world_x,
                                                world_z,
                                                reach));
  });
  return deepest;
}

auto WorldPropClearanceIndex::walker_overlap_depth(float world_x,
                                                   float world_z,
                                                   float radius) const -> float {
  float const reach = std::max(radius, 0.0F);
  float deepest = 0.0F;
  m_ground.for_each_near({.x = world_x, .z = world_z}, reach, [&](std::size_t index) {
    auto const& prop = m_props[index];
    deepest = std::max(deepest,
                       world_prop_walker_overlap_depth(prop.type,
                                                       prop.scale,
                                                       prop.x,
                                                       prop.z,
                                                       prop.rotation,
                                                       world_x,
                                                       world_z,
                                                       reach));
  });
  return deepest;
}

auto WorldPropClearanceIndex::footing(float world_x,
                                      float world_z,
                                      float radius,
                                      float reach) const -> WorldPropFooting {
  WorldPropFooting found;
  m_ground.for_each_near(
      {.x = world_x, .z = world_z}, std::max(radius, 0.0F), [&](std::size_t index) {
        auto const here =
            world_prop_footing(m_props[index], world_x, world_z, radius, reach);
        found.depth = std::max(found.depth, here.depth);
        found.top = std::max(found.top, here.top);
      });
  return found;
}

auto build_world_prop_clearance_index(const TerrainService& terrain_service)
    -> std::shared_ptr<const WorldPropClearanceIndex> {
  const auto* height_map = terrain_service.get_height_map();
  const float tile_size = height_map != nullptr ? height_map->get_tile_size() : 1.0F;

  std::vector<WorldProp> in_world_space = terrain_service.world_props();
  for (auto& prop : in_world_space) {
    const auto [world_x, world_z] = terrain_service.world_prop_world_xz(prop);
    prop.x = world_x;
    prop.z = world_z;
  }
  auto rebuilt = std::make_shared<WorldPropClearanceIndex>();
  rebuilt->rebuild(in_world_space, std::max(4.0F * tile_size, 4.0F));
  return rebuilt;
}

auto shared_world_prop_clearance_index(const TerrainService& terrain_service)
    -> std::shared_ptr<const WorldPropClearanceIndex> {
  static std::mutex mutex;
  static std::shared_ptr<const WorldPropClearanceIndex> index;
  static std::uint64_t cached_revision = 0;

  const std::uint64_t revision = terrain_service.world_props_revision();

  const std::lock_guard<std::mutex> guard(mutex);
  if (index == nullptr || revision != cached_revision) {
    index = build_world_prop_clearance_index(terrain_service);
    cached_revision = revision;
  }
  return index;
}

auto shared_world_prop_clearance_index()
    -> std::shared_ptr<const WorldPropClearanceIndex> {
  return shared_world_prop_clearance_index(TerrainService::instance());
}

} // namespace Game::Map
