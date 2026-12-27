#include "render/entity/building_upgrade.h"

#include <QMatrix4x4>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "game/core/component_core.h"
#include "game/core/component_gameplay.h"
#include "game/units/building_body.h"
#include "render/entity/building_archetype_catalog.h"
#include "render/entity/building_archetype_library.h"
#include "render/entity/building_render_common.h"
#include "render/entity/building_upgrade_authoring.h"
#include "render/entity/elephant_stables_layout.h"
#include "render/entity/home_activity.h"
#include "render/entity/home_renderer_common.h"
#include "render/entity/market_lot.h"
#include "render/entity/mercenary_camp_layout.h"
#include "render/entity/nations/carthage/building_palette.h"
#include "render/entity/nations/roman/building_palette.h"
#include "render/entity/roman_nation_buildings_layout.h"
#include "render/entity/tenement_layout.h"
#include "render/entity/town_palette.h"
#include "render/entity/wall_authoring.h"
#include "render/frame/draw_context.h"
#include "render/frame/draw_resources.h"
#include "render/frame/entity_appearance.h"
#include "render/frame/submitter.h"
#include "render/frame/upgrade_transition.h"

namespace Render::GL {
namespace {
using Game::Units::SpawnType;

constexpr float k_floor = 1.06F;

auto ease(float progress, float start, float end) -> float {
  const float t = std::clamp((progress - start) / (end - start), 0.0F, 1.0F);
  return t * t * (3.0F - 2.0F * t);
}

// These names are shared with the static mesh pack. Resolve each set just once,
// outside the hot path of the catalog's locked lookup.
auto buttresses(SpawnType type,
                UpgradeArchitecture style) -> const BuildingArchetypeSet* {
  struct Kinds {
    const BuildingArchetypeSet& tower;
    const BuildingArchetypeSet& stone_pier;
    const BuildingArchetypeSet& timber_pier;
    const BuildingArchetypeSet& stone_gate;
    const BuildingArchetypeSet& timber_gate;
  };
  const auto of = [](const std::string& nation) {
    const auto set = [&](const char* kind) -> const BuildingArchetypeSet& {
      return building_archetype_set(nation + "_upgrade_" + kind);
    };
    return Kinds{set("buttresses"),
                 set("stone_pier"),
                 set("timber_pier"),
                 set("stone_gate"),
                 set("timber_gate")};
  };
  static const Kinds roman = of("roman");
  static const Kinds punic = of("carthage");
  const Kinds& kinds = style.carthage ? punic : roman;
  switch (type) {
  case SpawnType::DefenseTower:
    return &kinds.tower;
  case SpawnType::WallSegment:
    return style.stone_wall ? &kinds.stone_pier : &kinds.timber_pier;
  case SpawnType::WallGate:
    return style.stone_wall ? &kinds.stone_gate : &kinds.timber_gate;
  default:
    return nullptr;
  }
}

// Where the right one of the two standards goes up, seen from the middle of a building.
// The other one stands across from it.
auto standard_position(Game::Units::SpawnType type) -> QVector3D {
  // Clear of the wall before it.
  constexpr float k_before = 0.34F;
  switch (type) {
  case SpawnType::ElephantStables:
    return {2.6F, 0, ElephantStables::k_yard_front_z + k_before};
  case SpawnType::MercenaryCamp:
    return {3.1F, 0, MercenaryCamp::k_front_z};
  case SpawnType::Castra:
    return {2.4F, 0, RomanCastra::k_half + RomanCastra::k_rampart_half_width};
  case SpawnType::Fabrica:
    return {2.4F, 0, RomanFabrica::k_yard_front_z + k_before};
  case SpawnType::DefenseTower:
    return {0.92F, 0, 1.335F};
  default:
    if (const auto body = Game::Units::find_building_body_extent(
            Game::Units::spawn_type_name(type))) {
      return {body->width * 0.40F, 0, body->offset_z + body->depth * 0.51F};
    }
    return {};
  }
}

struct HomeRise {
  float base;
  float walls;
  float roof;
  float width;
  float depth;
  float centre_z;
};

auto home_rise(const DrawContext& ctx,
               float progress,
               BuildingState state,
               bool tenement) -> HomeRise {
  const bool damaged = state == BuildingState::Damaged;
  // Fill the atrium first, then spread over the eaves. This clears the old
  // chimney and ridge ornaments before the new floor reaches their positions.
  const float spread = 0.21F + 0.79F * ease(progress, 0.06F, 0.323F);
  const float rooms =
      0.54F * ease(progress, 0.025F, 0.146F) + 0.46F * ease(progress, 0.165F, 0.593F);
  HomeRise rise{damaged ? 0.796F : k_floor,
                rooms * (damaged ? 0.86F : 1.0F),
                ease(progress, 0.362F, 0.755F),
                spread,
                spread,
                0.0F};
  if (tenement) {
    // Town growth can turn a house into a two-, three- or four-storey block.
    // Start just under its own cornice and keep the eaves inside the lot.
    const int variant = tenement_visual_variant(ctx.model(0, 3), ctx.model(2, 3));
    rise.base = tenement_wall_top(tenement_traits(variant)) - 0.03F;
    rise.width *= TenementLot::k_half_width / 1.05F;
    rise.depth *= 1.21F;
    rise.centre_z = (TenementLot::k_front + TenementLot::k_rear) * 0.5F;
  }
  return rise;
}

} // namespace

void add_building_upgrade_descriptions(
    std::vector<BuildingArchetypeCatalogEntry>& out) {
  using Kinds = std::vector<std::string>;
  for (const std::string nation : {"roman", "carthage"}) {
    const bool punic = nation == "carthage";
    const auto add = [&](const std::string& part, Kinds kinds, auto describe) {
      const std::string name = nation + "_upgrade_" + part;
      out.push_back({name,
                     [name, describe](BuildingState) {
                       BuildingArchetypeDesc desc = describe();
                       desc.set_name(name);
                       return desc;
                     },
                     std::move(kinds)});
    };
    const auto key = [&](const std::string& type) {
      return building_renderer_key(nation, type);
    };
    const Kinds homes{key("home"), key("home_tenement")};
    add("rooms", homes, [punic] { return Upgrade::build_upper_storey(punic); });
    add("roof", homes, [punic] { return Upgrade::build_upper_roof(punic); });
    add("buttresses", {key("defense_tower")}, [punic] {
      return Upgrade::build_tower_buttresses(punic);
    });
    Kinds standard = homes;
    for (const auto* type : {"defense_tower",
                             "farm",
                             "barracks",
                             "temple",
                             "marketplace",
                             "marketplace_portico",
                             "marketplace_basilica",
                             "marketplace_dock",
                             "elephant_stables",
                             "mercenary_camp",
                             "fabrica",
                             "castra"}) {
      standard.push_back(key(type));
    }
    add("standard", std::move(standard), [punic] {
      return Upgrade::build_standard(punic);
    });
    for (const bool stone : {false, true}) {
      Kinds segments;
      Kinds gates;
      const auto wall = [&](std::string_view slug) {
        for (const auto& variant : wall_renderer_variants()) {
          segments.push_back(building_renderer_key(slug, variant.first));
        }
        gates.push_back(building_renderer_key(slug, "wall_gate"));
      };
      wall(stone ? nation + "_masonry" : nation);
      if (stone && punic) {
        wall("iberians");
      }
      const std::string material = stone ? "stone" : "timber";
      add(material + "_pier", std::move(segments), [punic, stone] {
        return Upgrade::build_wall_buttress(punic, stone);
      });
      add(material + "_gate", std::move(gates), [punic, stone] {
        return Upgrade::build_gate_buttresses(punic, stone);
      });
    }
  }
}

void submit_building_upgrade(const DrawContext& ctx,
                             const Engine::Core::UnitComponent& unit,
                             BuildingState state,
                             UpgradeArchitecture style,
                             ISubmitter& out) {
  const float progress = Render::upgrade_progress(ctx.entity);
  if (progress <= 0.0F || state == BuildingState::Destroyed) {
    return;
  }
  const bool punic = style.carthage;
  const bool of_the_wall = unit.spawn_type == SpawnType::WallSegment ||
                           unit.spawn_type == SpawnType::WallGate;
  // A new storey is limewashed like the house under it, and a buttress is of the stone
  // of its wall.
  const std::uint32_t seed =
      unit.spawn_type == SpawnType::Home
          ? home_placement_seed(ctx.model(0, 3),
                                ctx.model(2, 3),
                                static_cast<std::uint32_t>(ctx.entity->get_id()))
          : 0U;
  const QVector3D team = team_color(unit.owner_id);
  TownPalette palette = punic ? carthage_town_palette(team, seed, state)
                              : roman_town_palette(team, seed, state);
  if (of_the_wall || unit.spawn_type == SpawnType::DefenseTower) {
    palette[k_lot_wall_slot] = punic ? Carthage::BuildingPalette::k_sandstone
                                     : Roman::BuildingPalette::k_limestone;
  }
  const auto place = [&](const BuildingArchetypeSet& model, const QMatrix4x4& world) {
    out.render_instance(RenderInstance{
        .archetype = &model.for_state(state),
        .world = world,
        .palette = palette,
        .default_texture = ctx.resources ? ctx.resources->white() : nullptr,
        .alpha_multiplier = ctx.alpha_multiplier,
        .damage_material_id = state == BuildingState::Damaged ? 10 : 0});
  };
  if (unit.spawn_type == SpawnType::Home) {
    const auto rise = home_rise(ctx, progress, state, style.tenement);
    if (rise.walls <= 0.0F) {
      return;
    }
    static const auto& roman_rooms = building_archetype_set("roman_upgrade_rooms");
    static const auto& punic_rooms = building_archetype_set("carthage_upgrade_rooms");
    auto floor_model = ctx.model;
    floor_model.translate(0, rise.base, rise.centre_z);
    floor_model.scale(rise.width, rise.walls, rise.depth);
    place(punic ? punic_rooms : roman_rooms, floor_model);
    if (rise.roof > 0.0F) {
      static const auto& roman_roof = building_archetype_set("roman_upgrade_roof");
      static const auto& punic_roof = building_archetype_set("carthage_upgrade_roof");
      auto roof_model = ctx.model;
      roof_model.translate(
          0, rise.base + Upgrade::k_storey * rise.walls, rise.centre_z);
      roof_model.scale(rise.width, rise.roof, rise.depth);
      place(punic ? punic_roof : roman_roof, roof_model);
    }
  } else if (const auto* model = buttresses(unit.spawn_type, style)) {
    auto world = ctx.model;
    const float growth = ease(progress, 0.0F, 0.668F);
    const float health_height = state == BuildingState::Damaged ? 0.84F : 1.0F;
    world.scale(1, growth * health_height, 1);
    place(*model, world);
  }

  if (of_the_wall || unit.spawn_type == SpawnType::WallLadder) {
    return;
  }
  const float unfurl = ease(progress, 0.55F, 0.91F);
  if (unfurl > 0.0F) {
    static const auto& roman = building_archetype_set("roman_upgrade_standard");
    static const auto& carthaginian =
        building_archetype_set("carthage_upgrade_standard");
    for (const float side : {-1.0F, 1.0F}) {
      QVector3D at = standard_position(unit.spawn_type);
      at.setX(at.x() * side);
      auto standard = ctx.model;
      standard.translate(at);
      for (int axis = 0; axis < 3; ++axis) {
        standard.setColumn(axis, standard.column(axis).normalized());
      }
      standard.scale(unfurl, unfurl, unfurl);
      place(punic ? carthaginian : roman, standard);
    }
  }
}

void raise_home_anchors(const DrawContext& ctx,
                        UpgradeArchitecture style,
                        HomeSmokeAnchor& anchor) {
  const auto progress = Render::upgrade_progress(ctx.entity);
  const auto rise =
      home_rise(ctx, progress, resolve_building_state(ctx), style.tenement);
  const float eaves = rise.base + Upgrade::k_storey * rise.walls;
  const float chimney = eaves + rise.roof * (style.carthage ? Upgrade::k_punic_flue
                                                            : Upgrade::k_roman_flue);
  anchor.vent.setY(std::max(anchor.vent.y(), chimney));
  if (style.tenement) {
    const float x = rise.width * (style.carthage ? 0.48F : 0.0F);
    const float z = rise.centre_z + rise.depth * (style.carthage ? -0.46F : -0.73F);
    anchor.vent.setX(std::lerp(anchor.vent.x(), x, rise.roof));
    anchor.vent.setZ(std::lerp(anchor.vent.z(), z, rise.roof));
  } else if (style.carthage) {
    const float line = std::max(anchor.line_a.y(), eaves + 0.57F * rise.roof);
    anchor.line_a.setY(line);
    anchor.line_b.setY(line);
    anchor.cloth_top.setY(std::max(anchor.cloth_top.y(), eaves + 0.73F * rise.roof));
  }
}

} // namespace Render::GL
