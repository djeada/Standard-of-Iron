#include <QVector2D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "game/map/bridge_geometry.h"
#include "game/map/scatter/ground_utils.h"
#include "game/map/scatter/scatter_composition.h"
#include "game/map/scatter/scatter_world.h"
#include "game/map/scatter/spawn_validator.h"
#include "game/map/scatter/value_noise.h"
#include "game/map/terrain_features.h"
#include "map/biome_settings.h"
#include "map/terrain.h"
#include "map/terrain_service.h"
#include "render/frame/decoration_gpu.h"
#include "render/frame/terrain_contact.h"
#include "render/geom/props/plant_mesh.h"
#include "render/ground/ground_ecology.h"
#include "render/ground/scatter/scatter_generators.h"
#include "render/ground/scatter_runtime.h"
#include "render/ground/scatter_submission.h"
#include "render/math/render_constants.h"

namespace Render::Ground::Scatter {

namespace {

using Render::GL::PlantInstanceGpu;
using namespace Render::GL;

using std::uint32_t;
using namespace Render::Ground;

constexpr int k_plant_cell_span = 2;
constexpr float k_plant_density_area_scale = 4.0F / 9.0F;
constexpr float k_plant_edge_padding_scale = 0.35F;
constexpr float k_reference_scatter_extent = 220.0F;
constexpr float k_plant_yard_clearance = 2.8F;
constexpr float k_reed_step = 0.5F;
constexpr float k_reed_bed_frequency = 0.13F;
constexpr float k_reed_crossing_clearance = 1.6F;

using BackendPipelines::PlantKind;

// Reeds are not among them: they stand in beds of their own along the rivers.
constexpr std::array k_upland_kinds{
    PlantKind::Shrub, PlantKind::Acanthus, PlantKind::Fern};

// How high a kind stands: crowded by its neighbours, and with a rock or a field edge to
// itself. A man is 0.9 high.
struct PlantHeights {
  float least;
  float most;
};

auto heights_of(PlantKind kind) -> PlantHeights {
  switch (kind) {
  case PlantKind::Shrub:
    return {0.26F, 0.86F};
  case PlantKind::Acanthus:
    return {0.30F, 0.60F};
  case PlantKind::Fern:
    return {0.24F, 0.50F};
  case PlantKind::Reeds:
    return {0.75F, 1.35F};
  }
  return {};
}

// `pick` is the share, from 0 to 1, that decides between those that grow there.
auto kind_for(const ScatterCompositionSample& scene, float pick) -> PlantKind {
  if (scene.archetype == ScatterSceneArchetype::RiverFringe ||
      scene.archetype == ScatterSceneArchetype::FertilePatch) {
    return pick < 0.45F ? PlantKind::Shrub : PlantKind::Fern;
  }
  const float fern = std::lerp(0.62F, -0.20F, std::clamp(scene.dryness, 0.0F, 1.0F));
  if (pick < fern) {
    return PlantKind::Fern;
  }
  return pick > 0.84F ? PlantKind::Acanthus : PlantKind::Shrub;
}

auto bed_plant_base(const Game::Map::TerrainService& terrain,
                    float world_x,
                    float world_z,
                    float surface_y,
                    float scale) -> float {
  return Render::bedded_prop_world_y(
      terrain, world_x, world_z, surface_y, scale * 0.25F, scale * 0.20F);
}

} // namespace

auto generate_plants(const ScatterRequest& request) -> std::vector<PlantInstanceGpu> {
  std::vector<PlantInstanceGpu> instances;
  if (request.grid.empty()) {
    return instances;
  }
  const int grid_width = request.grid.width;
  const int grid_height = request.grid.height;
  const float tile_size = request.grid.tile_size;
  const auto& height_data = *request.grid.heights;
  const auto& terrain_types = *request.grid.types;
  const auto& world_props = request.world_props;
  const std::uint32_t noise_seed = request.biome.seed;
  const GroundEcologyField* ecology_field = request.ecology;
  auto& plant_instances = instances;

  plant_instances.clear();

  {
    const auto& terrain_service = request.terrain;
    const auto prop_profile = Game::Map::make_scatter_profile(request.biome);
    for (const auto& prop : world_props) {
      if (prop.type != Game::Map::WorldProp::Type::Plant) {
        continue;
      }
      const auto [wx, wz] = terrain_service.world_prop_world_xz(prop);
      const QVector3D pos =
          terrain_service.resolve_surface_world_position(wx, wz, 0.0F, 0.0F);

      uint32_t var_state = hash_coords(static_cast<int>(std::round(prop.x)),
                                       static_cast<int>(std::round(prop.z)),
                                       noise_seed ^ 0xC2E84B6AU);
      const float color_var = rand_01(var_state);
      const QVector3D base_color = prop_profile.grass_primary * 0.64F;
      const QVector3D var_color = prop_profile.grass_secondary * 0.66F;
      const QVector3D tint = base_color * (1.0F - color_var) + var_color * color_var;
      const float sway_phase = rand_01(var_state) * MathConstants::k_two_pi;
      const auto kind = static_cast<std::size_t>(
          rand_01(var_state) * static_cast<float>(k_upland_kinds.size()));
      const auto plant_type = static_cast<float>(
          k_upland_kinds[std::min(kind, k_upland_kinds.size() - 1U)]);

      const float plant_scale = prop.scale * Game::Map::world_prop_render_scale(
                                                 Game::Map::WorldProp::Type::Plant);
      PlantInstanceGpu inst;
      inst.pos_scale = QVector4D(
          pos.x(),
          bed_plant_base(terrain_service, pos.x(), pos.z(), pos.y(), plant_scale),
          pos.z(),
          plant_scale);
      inst.color_sway = QVector4D(tint.x(), tint.y(), tint.z(), sway_phase);
      inst.type_params = QVector4D(plant_type, prop.rotation, 1.0F, 1.0F);
      plant_instances.push_back(inst);
    }
  }

  if (grid_width < 2 || grid_height < 2 || height_data.empty()) {
    return instances;
  }

  const auto scatter_profile = Game::Map::make_scatter_profile(request.biome);
  const float plant_density = std::clamp(scatter_profile.plant_density, 0.0F, 2.0F);

  if (plant_density < 0.01F) {
    return instances;
  }

  const float tile_safe = std::max(0.001F, tile_size);

  SpawnTerrainCache terrain_cache;
  terrain_cache.build_from_height_map(
      height_data, terrain_types, grid_width, grid_height, tile_size);

  SpawnValidationConfig config = make_plant_spawn_config();
  config.grid_width = grid_width;
  config.grid_height = grid_height;
  config.tile_size = tile_size;
  config.edge_padding = scatter_profile.spawn_edge_padding * k_plant_edge_padding_scale;
  config.building_clearance = k_plant_yard_clearance;

  SpawnValidator validator(terrain_cache, config, request.world);
  ScatterCompositionContext composition(
      terrain_cache,
      grid_width,
      grid_height,
      tile_size,
      request.biome,
      world_props,
      request.world != nullptr ? &request.world->terrain() : nullptr);

  static const GroundEcologyField k_no_ecology;
  const GroundEcologyField& ecology = ecology_field ? *ecology_field : k_no_ecology;
  auto scrub_growth = [&](float gx, float gz) {
    return std::min(2.0F * ecology.sample(ecology.margin, gx, gz) +
                        0.6F * ecology.sample(ecology.talus, gx, gz),
                    2.2F);
  };

  // `vigour`, from 0 to 1, is how much of its full height the plant has reached.
  auto stand = [&](float gx,
                   float gz,
                   const ScatterCompositionSample& scene,
                   PlantKind kind,
                   float vigour,
                   uint32_t& state) {
    float world_x = 0.0F;
    float world_z = 0.0F;
    validator.grid_to_world(gx, gz, world_x, world_z);
    float const world_y =
        terrain_cache.sample_height_at(std::clamp(gx, 0.0F, float(grid_width - 1)),
                                       std::clamp(gz, 0.0F, float(grid_height - 1)));

    PlantHeights const heights = heights_of(kind);
    float const scale = std::lerp(heights.least, heights.most, vigour) * tile_safe *
                        scatter_scale_bias(ScatterRuleSpecies::Plant, scene);

    float const color_var = remap(rand_01(state), 0.0F, 1.0F);
    QVector3D const base_color =
        scatter_profile.grass_primary * (0.76F + scene.fertility * 0.20F);
    QVector3D const var_color =
        scatter_profile.grass_secondary * (0.76F + (1.0F - scene.dryness) * 0.20F);
    QVector3D tint_color = base_color * (1.0F - color_var) + var_color * color_var;
    tint_color =
        tint_color * (1.0F - scene.dryness) +
        scatter_profile.grass_dry * (0.70F + scene.dryness * 0.20F) * scene.dryness;

    float const brown_mix =
        scene.dryness * remap(rand_01(state), 0.12F, 0.30F + scene.rockiness * 0.12F);
    QVector3D const brown_tint(0.40F, 0.37F, 0.28F);
    tint_color = tint_color * (1.0F - brown_mix) + brown_tint * brown_mix;

    float const sway_phase = rand_01(state) * MathConstants::k_two_pi;
    float const sway_strength = remap(rand_01(state), 0.6F, 1.2F);
    float const sway_speed = remap(rand_01(state), 0.8F, 1.3F);

    float const rotation = rand_01(state) * MathConstants::k_two_pi;

    PlantInstanceGpu instance;

    instance.pos_scale =
        QVector4D(world_x,
                  bed_plant_base(request.terrain, world_x, world_z, world_y, scale),
                  world_z,
                  scale);
    instance.color_sway =
        QVector4D(tint_color.x(), tint_color.y(), tint_color.z(), sway_phase);
    instance.type_params =
        QVector4D(static_cast<float>(kind), rotation, sway_strength, sway_speed);
    plant_instances.push_back(instance);
  };

  auto add_plant = [&](float gx, float gz, uint32_t& state) -> bool {
    if (!validator.can_spawn_at_grid(gx, gz)) {
      return false;
    }

    auto const scene = composition.sample_grid(gx, gz, 0x4BE531F0U);
    if (rand_01(state) > scatter_spawn_chance(ScatterRuleSpecies::Plant, scene)) {
      return false;
    }

    float const vigour =
        std::min(0.55F * rand_01(state) +
                     0.25F * scrub_growth(std::clamp(gx, 0.0F, float(grid_width - 1)),
                                          std::clamp(gz, 0.0F, float(grid_height - 1))),
                 1.0F);
    PlantKind const kind = kind_for(scene, rand_01(state));
    stand(gx, gz, scene, kind, vigour, state);
    return true;
  };

  float const area_scale =
      std::sqrt(static_cast<float>(std::max(grid_width, 1) * std::max(grid_height, 1)) /
                (k_reference_scatter_extent * k_reference_scatter_extent));
  int const sampling_scale = std::max(1, static_cast<int>(std::round(area_scale)));
  int const cell_span = k_plant_cell_span * sampling_scale;
  float const ecology_norm = ecology_density_normaliser(
      ecology,
      terrain_cache,
      grid_width,
      grid_height,
      cell_span,
      [](const GroundEcologyField& field,
         const SpawnTerrainCache& cache,
         int x,
         int z) { return plant_ecology_density(field, cache, x, z); });
  for (int z = 0; z < grid_height; z += cell_span) {
    for (int x = 0; x < grid_width; x += cell_span) {
      int const sample_x = std::min(x + cell_span / 2, grid_width - 1);
      int const sample_z = std::min(z + cell_span / 2, grid_height - 1);
      int const idx = sample_z * grid_width + sample_x;

      Game::Map::TerrainType const terrain_type =
          terrain_cache.get_terrain_type_at(sample_x, sample_z);
      if (terrain_type == Game::Map::TerrainType::Mountain ||
          Game::Map::is_water_terrain(terrain_type)) {
        continue;
      }

      float const slope = terrain_cache.get_slope_at(sample_x, sample_z);
      if (slope > 0.65F) {
        continue;
      }

      uint32_t state =
          hash_coords(x, z, noise_seed ^ 0x8F3C5A7EU ^ static_cast<uint32_t>(idx));
      auto const cell_scene = composition.sample_grid(
          static_cast<float>(sample_x), static_cast<float>(sample_z), 0x4BE531F0U);

      float density_mult = 1.0F;
      if (terrain_type == Game::Map::TerrainType::Hill) {
        density_mult = 0.6F;
      }
      density_mult *= scatter_density_multiplier(ScatterRuleSpecies::Plant, cell_scene);
      density_mult *=
          plant_ecology_density(ecology, terrain_cache, sample_x, sample_z) *
          ecology_norm;
      float const cluster_mult = scatter_patch_multiplier(cell_scene.cluster_bias);

      float const effective_density = plant_density * density_mult * cluster_mult *
                                      0.30F * k_plant_density_area_scale;
      if (effective_density < 0.05F) {
        continue;
      }
      (void)rand_01(state);
      int plant_count = static_cast<int>(std::floor(effective_density));
      float const frac = effective_density - float(plant_count);
      if (rand_01(state) < frac) {
        plant_count += 1;
      }

      for (int i = 0; i < plant_count; ++i) {
        float const gx = float(x) + rand_01(state) * float(cell_span);
        float const gz = float(z) + rand_01(state) * float(cell_span);
        if (!add_plant(gx, gz, state)) {
          continue;
        }

        auto const leader_scene = composition.sample_grid(gx, gz, 0x4BE531F0U);
        int const satellite_count = scatter_cluster_satellite_count(
            ScatterRuleSpecies::Plant, leader_scene, state);
        for (int satellite = 0; satellite < satellite_count; ++satellite) {
          float const angle = rand_01(state) * MathConstants::k_two_pi;
          float const radius_tiles = scatter_cluster_radius_tiles(
              ScatterRuleSpecies::Plant, leader_scene, state);
          add_plant(gx + std::cos(angle) * radius_tiles,
                    gz + std::sin(angle) * radius_tiles,
                    state);
        }
      }
    }
  }

  // Reeds stand in beds at the water's edge, with open bank between one bed and the
  // next. Quays and crossings stay clear.
  SpawnValidationConfig shallows = config;
  shallows.allow_river = true;
  shallows.check_river_margin = false;
  shallows.river_clearance = 0.0F;
  shallows.check_slope = false;
  shallows.road_clearance = k_reed_crossing_clearance;
  shallows.bridge_clearance = k_reed_crossing_clearance;
  SpawnValidator const reed_validator(terrain_cache, shallows, request.world);

  auto const* height_map = request.terrain.get_height_map();
  if (height_map == nullptr) {
    return instances;
  }
  for (const auto& river : height_map->get_river_segments()) {
    QVector2D const course(river.end.x() - river.start.x(),
                           river.end.z() - river.start.z());
    if (river.elevation_mode == Game::Map::WaterElevationMode::Authored ||
        course.length() < k_reed_step) {
      continue;
    }
    QVector2D const across = QVector2D(-course.y(), course.x()).normalized();
    int const steps = static_cast<int>(course.length() / k_reed_step);
    uint32_t state = hash_coords(static_cast<int>(std::round(river.start.x())),
                                 static_cast<int>(std::round(river.start.z())),
                                 noise_seed ^ 0x5D17C3E9U);
    for (int step = 0; step < steps; ++step) {
      auto const water = Game::Map::river_drawn_cross_section(
          river,
          (static_cast<float>(step) + rand_01(state)) / static_cast<float>(steps));
      if (height_map->ford_profile_at(water.center.x(), water.center.z()) != nullptr) {
        continue;
      }
      for (float const side : {-1.0F, 1.0F}) {
        float const reach = rand_01(state);
        float const off_centre =
            side * (water.half_width + std::lerp(-0.35F, 0.90F, reach * reach));
        float const world_x = water.center.x() + across.x() * off_centre;
        float const world_z = water.center.z() + across.y() * off_centre;
        float const bed = value_noise(world_x * k_reed_bed_frequency,
                                      world_z * k_reed_bed_frequency,
                                      noise_seed ^ 0x3A6F20B7U);
        float const lushness = std::clamp((bed - 0.60F) / 0.12F, 0.0F, 1.0F) *
                               std::min(0.55F + 0.45F * plant_density, 1.0F);
        float gx = 0.0F;
        float gz = 0.0F;
        reed_validator.world_to_grid(world_x, world_z, gx, gz);
        if (rand_01(state) < lushness && reed_validator.can_spawn_at_grid(gx, gz)) {
          stand(gx,
                gz,
                composition.sample_grid(gx, gz, 0x4BE531F0U),
                PlantKind::Reeds,
                lushness * rand_01(state),
                state);
        }
      }
    }
  }
  return instances;
}

} // namespace Render::Ground::Scatter
