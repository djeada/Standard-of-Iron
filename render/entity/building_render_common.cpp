#include "render/entity/building_render_common.h"

#include <QMatrix4x4>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>

#include "game/core/component_core.h"
#include "game/core/component_gameplay.h"
#include "game/core/wall_walk_geometry.h"
#include "game/map/terrain_service.h"
#include "game/systems/nation_id.h"
#include "game/units/building_body.h"
#include "game/visuals/building_asset_key.h"
#include "render/entity/building_torches.h"
#include "render/entity/elephant_stables_layout.h"
#include "render/entity/mercenary_camp_layout.h"
#include "render/entity/roman_nation_buildings_layout.h"
#include "render/frame/draw_resources.h"
#include "render/frame/entity_appearance.h"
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

// A small gilded standard by the entrance, sized in world units so that a
// farm and a house show the same insignia despite their different model scales.
auto upgrade_standard() -> const RenderArchetype& {
  static const auto standard = [] {
    RenderArchetypeBuilder builder{"building_upgrade_standard"};
    builder.add_cylinder({0, 0, 0}, {0, 2.03F, 0}, 0.036F, {0.35F, 0.21F, 0.11F});
    builder.add_cone({0, 2.02F, 0}, {0, 2.22F, 0}, 0.084F, k_gilt);
    builder.add_box({0, 1.94F, 0}, {0.42F, 0.036F, 0.04F}, k_gilt);
    builder.add_box({0, 1.50F, 0.05F}, {0.34F, 0.41F, 0.016F}, k_gilt);
    builder.add_palette_box({0, 1.50F, 0.05F}, {0.30F, 0.37F, 0.022F}, 0U);
    QMatrix4x4 seal;
    seal.translate(0.0F, 1.50F, 0.05F);
    seal.rotate(45.0F, 0.0F, 0.0F, 1.0F);
    seal.scale(0.13F, 0.13F, 0.03F);
    builder.add_mesh(get_unit_cube(), seal, k_gilt);
    return std::move(builder).build();
  }();
  return standard;
}

auto standard_position(Game::Units::SpawnType type) -> QVector3D {
  using Game::Units::SpawnType;
  switch (type) {
  case SpawnType::ElephantStables:
    return {-2.6F, 0, ElephantStables::k_front_z};
  case SpawnType::MercenaryCamp:
    return {-3.1F, 0, MercenaryCamp::k_front_z};
  case SpawnType::Castra:
    return {-2.4F, 0, RomanCastra::k_half + RomanCastra::k_rampart_half_width};
  case SpawnType::Fabrica:
    return {-2.6F, 0, RomanFabrica::k_front_z};
  case SpawnType::WallGate:
    return {-Engine::Core::GateComponent::k_passage_half_width - 0.5F, 0, 0.6F};
  default:
    if (const auto body = Game::Units::find_building_body_extent(
            Game::Units::spawn_type_name(type))) {
      return {body->offset_x - body->width * 0.36F,
              0,
              body->offset_z + body->depth * 0.51F};
    }
    return {};
  }
}

void submit_upgrade_details(const DrawContext& ctx,
                            const Engine::Core::UnitComponent& unit,
                            bool stone_wall,
                            ISubmitter& out) {
  using Game::Units::SpawnType;
  auto* white = building_white_texture(ctx);
  // Use bronze post bindings for continuous walls.
  if (unit.spawn_type == SpawnType::WallSegment) {
    if (stone_wall) {
      auto const band = box_local_model({0, 2.59F, 0}, {0.50F, 0.05F, 0.50F});
      out.mesh(get_unit_cube(), ctx.model * band, k_gilt, white, ctx.alpha_multiplier);
      return;
    }
    submit_building_cylinder(out,
                             ctx.model,
                             {0, 2.28F, 0},
                             {0, 2.43F, 0},
                             0.24F,
                             k_gilt,
                             white,
                             ctx.alpha_multiplier);
    return;
  }
  if (unit.spawn_type == SpawnType::WallLadder) {
    namespace Walk = Game::Systems::WallWalk;
    for (float side : {-1.0F, 1.0F}) {
      auto const band = box_local_model({side * Walk::k_ladder_half_width,
                                         Walk::k_deck_height,
                                         Walk::k_ladder_run * 0.5F},
                                        {0.06F, 0.04F, 0.06F});
      out.mesh(get_unit_cube(), ctx.model * band, k_gilt, white, ctx.alpha_multiplier);
    }
    return;
  }

  QMatrix4x4 model = ctx.model;
  model.translate(standard_position(unit.spawn_type));
  for (int axis = 0; axis < 3; ++axis) {
    model.setColumn(axis, model.column(axis).normalized());
  }
  const std::array<QVector3D, 1> palette{team_color(unit.owner_id)};
  out.render_instance(RenderInstance{.archetype = &upgrade_standard(),
                                     .world = model,
                                     .palette = palette,
                                     .default_texture = white,
                                     .alpha_multiplier = ctx.alpha_multiplier});
}

} // namespace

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

void draw_building_selection_overlay(ISubmitter& out,
                                     const DrawContext& ctx,
                                     const BuildingSelectionStyle& style) {
  QMatrix4x4 model;
  QVector3D const pos = ctx.model.column(3).toVector3D();
  model.translate(pos.x(), 0.0F, pos.z());
  model.scale(style.scale_x, 1.0F, style.scale_z);

  if (ctx.selected) {
    out.selection_smoke(model, QVector3D(0.2F, 0.85F, 0.2F), 0.35F);
  } else if (ctx.hovered) {
    out.selection_smoke(model, QVector3D(0.95F, 0.92F, 0.25F), 0.22F);
  }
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
  const bool stone_wall =
      nation_slug.ends_with("_masonry") || nation_slug == "iberians";
  registry.register_presented_renderer(
      canonical_key,
      std::move(presentation),
      [submit = std::move(submit), stone_wall](
          const DrawContext& ctx, const EntityPresentation& shown, ISubmitter& out) {
        submit(ctx, shown, out);
        // Dress each building once, even when it submits several meshes
        // (a gate and its moving leaves, for example).
        constexpr float k_detail_range = 75.0F;
        if (shown.building_state == BuildingState::Destroyed ||
            ctx.distance_sq > k_detail_range * k_detail_range) {
          return;
        }
        if (auto* unit = building_unit(ctx);
            unit != nullptr && unit->building_upgraded) {
          submit_upgrade_details(ctx, *unit, stone_wall, out);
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
