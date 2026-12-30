#include "render/entity/building_render_common.h"

#include <QMatrix4x4>
#include <QVector3D>

#include <algorithm>
#include <cstdint>
#include <string>
#include <unordered_map>

#include "game/core/component_core.h"
#include "game/map/terrain_service.h"
#include "game/systems/building_roof.h"
#include "game/systems/nation_id.h"
#include "game/units/spawn_type.h"
#include "game/visuals/building_asset_key.h"
#include "render/entity/building_torches.h"
#include "render/entity/building_upgrade.h"
#include "render/frame/draw_resources.h"
#include "render/geom/primitives.h"
#include "render/geom/transforms.h"

namespace Render::GL {
namespace {

constexpr std::uint64_t k_building_cache_prune_interval = 256;
constexpr std::uint64_t k_building_cache_max_age = 2048;

thread_local std::uint64_t s_building_submit_tick{0};

struct BuildingStateMemory {
  BuildingState state{BuildingState::Normal};
  float changed_at{0.0F};
  bool switched{false};
  std::uint64_t last_seen_tick{0};
};

thread_local std::unordered_map<std::uint32_t, BuildingStateMemory>
    s_building_state_memory;

void prune_building_state_memory(std::uint64_t current_tick) {
  if ((current_tick % k_building_cache_prune_interval) != 0) {
    return;
  }
  std::erase_if(s_building_state_memory, [current_tick](auto const& entry) {
    return current_tick - entry.second.last_seen_tick > k_building_cache_max_age;
  });
}

auto building_unit(const DrawContext& ctx) -> Engine::Core::UnitComponent* {
  return (ctx.entity != nullptr)
             ? ctx.entity->get_component<Engine::Core::UnitComponent>()
             : nullptr;
}

auto building_white_texture(const DrawContext& ctx) -> Texture* {
  return (ctx.resources != nullptr) ? ctx.resources->white() : nullptr;
}

} // namespace

auto BuildingSurface::roof_height(float x, float z) const -> float {
  return Game::Systems::building_roof_height(lot, x, z);
}

auto lot_surface(const Engine::Core::UnitComponent& unit,
                 const Engine::Core::TransformComponent& transform,
                 const Engine::Core::BuildingComponent* building) -> BuildingSurface {
  using Registry = Game::Systems::BuildingCollisionRegistry;
  auto const& at = transform.position;
  auto lot = Registry::describe_building(
      std::string(Game::Units::spawn_type_name(unit.spawn_type)),
      at.x,
      at.z,
      transform.rotation.y,
      building);
  auto body = Game::Systems::walls_of(lot);
  if (body.half_x <= 0.0F || body.half_z <= 0.0F) {
    body.half_x = lot.width * 0.5F;
    body.half_z = lot.depth * 0.5F;
    body.center_x = at.x;
    body.center_z = at.z;
  }
  return {lot, body};
}

auto building_plot(Game::Units::SpawnType type,
                   const Engine::Core::TransformComponent& transform,
                   const Engine::Core::BuildingComponent* building)
    -> Game::Systems::TurnedBox {
  using Registry = Game::Systems::BuildingCollisionRegistry;
  auto const& at = transform.position;
  auto const name = std::string(Game::Units::spawn_type_name(type));
  auto plot = Game::Systems::body_box_of(
      Registry::describe_building(name, at.x, at.z, transform.rotation.y, building));
  auto const paved = Game::Units::find_building_foundation_world_extent(name);
  if (paved && paved->width * paved->depth > 4.0F * plot.half_x * plot.half_z) {
    auto const middle = plot.out_of_body(paved->offset_x, paved->offset_z);
    plot.center_x = at.x + middle.x;
    plot.center_z = at.z + middle.z;
    plot.half_x = paved->width * 0.5F;
    plot.half_z = paved->depth * 0.5F;
  }
  return plot;
}

auto resolve_building_health_ratio(const DrawContext& ctx) -> float {
  auto* unit = building_unit(ctx);
  if (unit == nullptr) {
    return 0.0F;
  }

  return std::clamp(unit->health / float(std::max(1, unit->max_health)), 0.0F, 1.0F);
}

auto building_greenery_is_cold(const DrawContext& ctx) -> bool {
  constexpr float k_cold_snow_coverage = 0.30F;
  const auto* terrain = ctx.world_view.terrain();
  if (terrain == nullptr) {
    return false;
  }
  const auto& biome = terrain->biome_settings();
  return biome.ground_type == Game::Map::GroundType::AlpineMix ||
         biome.snow_coverage >= k_cold_snow_coverage;
}

auto resolve_building_state(const DrawContext& ctx) -> BuildingState {
  auto* unit = building_unit(ctx);
  if (unit == nullptr) {
    return BuildingState::Normal;
  }
  float const ratio = resolve_building_health_ratio(ctx);
  if (ctx.template_prewarm || ctx.entity == nullptr) {
    return get_building_state(ratio);
  }

  auto const entity_id = static_cast<std::uint32_t>(ctx.entity->get_id());
  auto [it, inserted] = s_building_state_memory.try_emplace(entity_id);
  auto& memory = it->second;
  if (inserted ||
      s_building_submit_tick - memory.last_seen_tick > k_building_cache_max_age) {
    memory.state = get_building_state(ratio);
    memory.changed_at = 0.0F;
    memory.switched = false;
  } else {
    BuildingState const next = get_building_state(ratio, memory.state);
    if (next != memory.state) {
      memory.state = next;
      memory.changed_at = ctx.animation_time;
      memory.switched = true;
    }
  }
  memory.last_seen_tick = s_building_submit_tick;
  return memory.state;
}

auto building_state_transition_age(std::uint32_t entity_id, float now) -> float {
  auto const it = s_building_state_memory.find(entity_id);
  if (it == s_building_state_memory.end() || !it->second.switched) {
    return -1.0F;
  }
  return now - it->second.changed_at;
}

auto building_renderer_key(std::string_view nation_slug,
                           std::string_view building_type) -> std::string {
  return Game::Visuals::building_asset_key(nation_slug, building_type);
}

auto building_renderer_key(Game::Systems::NationID nation_id,
                           std::string_view building_type) -> std::string {
  return Game::Visuals::building_asset_key(nation_id, building_type);
}

auto canonicalize_building_renderer_key(std::string_view renderer_key)
    -> std::string_view {
  return Game::Visuals::canonicalize_building_asset_key(renderer_key);
}

auto resolve_building_renderer_key(std::string_view renderer_key,
                                   std::string_view building_type,
                                   Game::Systems::NationID nation_id) -> std::string {
  return Game::Visuals::resolve_building_asset_key(
      renderer_key, building_type, nation_id);
}

void submit_building_instance(ISubmitter& out,
                              const DrawContext& ctx,
                              const RenderArchetype& archetype,
                              std::span<const QVector3D> palette,
                              float tone_seed) {
  RenderInstance instance;
  instance.tone_seed = tone_seed;
  instance.archetype = &archetype;
  instance.world = ctx.model;
  instance.palette = palette;
  instance.default_texture = building_white_texture(ctx);
  instance.alpha_multiplier = ctx.alpha_multiplier;
  if (ctx.entity != nullptr) {
    ++s_building_submit_tick;
    prune_building_state_memory(s_building_submit_tick);
    switch (resolve_building_state(ctx)) {
    case BuildingState::Damaged:
      instance.damage_material_id = 10;
      break;
    case BuildingState::Destroyed:
      instance.damage_material_id = 20;
      break;
    case BuildingState::Normal:
    default:
      break;
    }
  }
  out.render_instance(instance);
  if (!archetype.fires.empty()) {
    submit_archetype_fires(ctx, out, archetype.fires);
  }
}

void submit_building_cylinder(ISubmitter& out,
                              const QMatrix4x4& model,
                              const QVector3D& start,
                              const QVector3D& end,
                              float radius,
                              const QVector3D& color,
                              Texture* texture,
                              float alpha) {
  out.mesh(get_unit_cylinder(),
           model * Render::Geom::cylinder_between(start, end, radius),
           color,
           texture,
           alpha);
}

auto select_nation_variant_renderer_key(std::string_view roman_key,
                                        std::string_view carthage_key,
                                        Game::Systems::NationID nation_id,
                                        std::string_view sepulcher_key)
    -> std::string_view {
  switch (nation_id) {
  case Game::Systems::NationID::Carthage:
  case Game::Systems::NationID::Gauls:
  case Game::Systems::NationID::Iberians:
    return carthage_key;
  case Game::Systems::NationID::IronSepulcher:
    return sepulcher_key.empty() ? roman_key : sepulcher_key;
  case Game::Systems::NationID::RomanRepublic:
  default:
    return roman_key;
  }
}

void register_nation_variant_renderer(EntityRendererRegistry& registry,
                                      const std::string& public_key,
                                      std::string roman_key,
                                      std::string carthage_key,
                                      std::string sepulcher_key) {
  registry.register_renderer(
      public_key,
      [&registry,
       roman_key = std::move(roman_key),
       carthage_key = std::move(carthage_key),
       sepulcher_key = std::move(sepulcher_key)](const DrawContext& ctx,
                                                 ISubmitter& out) {
        auto* unit = building_unit(ctx);
        if (unit == nullptr) {
          return;
        }

        std::string const renderer_key(select_nation_variant_renderer_key(
            roman_key, carthage_key, unit->nation_id, sepulcher_key));
        auto renderer = registry.get(renderer_key);
        if (renderer) {
          renderer(ctx, out);
        }
      });
}

void register_building_renderer(EntityRendererRegistry& registry,
                                std::string_view nation_slug,
                                std::string_view building_type,
                                PresentedRenderFunc submit,
                                PresentationSystems extra) {
  PresentationSystems presentation{building_state_presentation()};
  presentation.insert(presentation.end(), extra.begin(), extra.end());
  const std::string canonical_key = building_renderer_key(nation_slug, building_type);
  // Captured buildings retain their original architecture after changing owner.
  const UpgradeArchitecture style{
      .carthage = nation_slug.starts_with("carthage") || nation_slug == "iberians",
      .stone_wall = nation_slug.ends_with("_masonry") || nation_slug == "iberians",
      .tenement = building_type == "home_tenement"};
  registry.register_presented_renderer(
      canonical_key,
      std::move(presentation),
      [submit = std::move(submit), style](
          const DrawContext& ctx, const EntityPresentation& shown, ISubmitter& out) {
        submit(ctx, shown, out);
        // Dress each building once, even when it submits several meshes
        // (a gate and its moving leaves, for example).
        if (shown.building_state == BuildingState::Destroyed) {
          return;
        }
        if (auto* unit = building_unit(ctx);
            unit != nullptr && unit->building_upgraded) {
          submit_building_upgrade(ctx, *unit, shown.building_state, style, out);
        }
      });
}

void register_building_renderer(EntityRendererRegistry& registry,
                                std::string_view nation_slug,
                                std::string_view building_type,
                                RenderFunc func) {
  register_building_renderer(
      registry,
      nation_slug,
      building_type,
      PresentedRenderFunc(
          [func = std::move(func)](const DrawContext& ctx,
                                   const EntityPresentation&,
                                   ISubmitter& out) { func(ctx, out); }));
}

} // namespace Render::GL
