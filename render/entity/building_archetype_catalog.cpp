#include "render/entity/building_archetype_catalog.h"

#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "game/visuals/building_asset_key.h"
#include "game/visuals/town_layout.h"
#include "game/visuals/vessels.h"
#include "render/entity/barracks_stock_authoring.h"
#include "render/entity/building_upgrade.h"
#include "render/entity/city_landmark_authoring.h"
#include "render/entity/dock_authoring.h"
#include "render/entity/dock_ship.h"
#include "render/entity/farm_field.h"
#include "render/entity/farm_lot_authoring.h"
#include "render/entity/home_yard.h"
#include "render/entity/masonry_wall_renderer.h"
#include "render/entity/nations/carthage/barracks_authoring.h"
#include "render/entity/nations/carthage/defense_tower_authoring.h"
#include "render/entity/nations/carthage/elephant_stables_authoring.h"
#include "render/entity/nations/carthage/home_authoring.h"
#include "render/entity/nations/carthage/marketplace_authoring.h"
#include "render/entity/nations/carthage/mercenary_camp_authoring.h"
#include "render/entity/nations/carthage/temple_authoring.h"
#include "render/entity/nations/carthage/tenement_authoring.h"
#include "render/entity/nations/carthage/wall_authoring.h"
#include "render/entity/nations/iberians/wall_authoring.h"
#include "render/entity/nations/roman/barracks_authoring.h"
#include "render/entity/nations/roman/defense_tower_authoring.h"
#include "render/entity/nations/roman/home_authoring.h"
#include "render/entity/nations/roman/marketplace_authoring.h"
#include "render/entity/nations/roman/nation_buildings_authoring.h"
#include "render/entity/nations/roman/temple_authoring.h"
#include "render/entity/nations/roman/tenement_authoring.h"
#include "render/entity/nations/roman/wall_authoring.h"
#include "render/entity/plaza_authoring.h"
#include "render/entity/portico_authoring.h"
#include "render/entity/stable_authoring.h"
#include "render/entity/tenement_layout.h"
#include "render/entity/town_dress.h"
#include "render/entity/vessel_renderer.h"
#include "render/entity/wall_authoring.h"
#include "render/entity/wall_gate_authoring.h"

namespace Render::GL {

auto home_archetype_name(std::string_view nation, int variant) -> std::string {
  std::string const prefix = std::string(nation) + "_home";
  return variant == 0 ? prefix : prefix + "_variant_" + std::to_string(variant);
}

namespace {

auto kind_of(const std::string& nation, std::string_view type) -> std::string {
  return Game::Visuals::building_asset_key(nation, type);
}

void add_nation_buildings(std::vector<BuildingArchetypeCatalogEntry>& out,
                          const std::string& nation,
                          BuildingArchetypeDesc (*home)(BuildingState, int),
                          BuildingArchetypeDesc (*barracks)(BuildingState),
                          BuildingArchetypeDesc (*tower)(BuildingState),
                          BuildingArchetypeDesc (*marketplace)(BuildingState),
                          BuildingArchetypeDesc (*temple)(BuildingState),
                          const Dress::Style& style) {
  for (int variant = 0; variant < k_home_visual_variant_count; ++variant) {
    const auto name = home_archetype_name(nation, variant);
    out.push_back(
        {name,
         [home, variant](BuildingState state) { return home(state, variant); },
         {kind_of(nation, "home")}});
  }
  out.push_back({nation + "_barracks", barracks, {kind_of(nation, "barracks")}});
  out.push_back({nation + "_defense_tower", tower, {kind_of(nation, "defense_tower")}});
  out.push_back(
      {nation + "_marketplace", marketplace, {kind_of(nation, "marketplace")}});
  out.push_back({nation + "_temple", temple, {kind_of(nation, "temple")}});

  for (int stage = 0; stage < k_farm_render_stage_count; ++stage) {
    out.push_back({nation + "_farm_stage_" + std::to_string(stage),
                   [&style, stage](BuildingState state) {
                     return build_farm_desc(style, state, stage);
                   },
                   {kind_of(nation, "farm")}});
  }
}

void add_nation_walls(std::vector<BuildingArchetypeCatalogEntry>& out,
                      const std::string& nation,
                      const WallPalette& palette,
                      const WallGeometry& geometry,
                      const WallPalette* timber_palette = nullptr) {
  // Masonry walls still use timber for grates and ladders.
  const WallPalette& timber = timber_palette != nullptr ? *timber_palette : palette;
  const std::string prefix = nation + "_wall_variant";

  std::vector<std::string> segment_kinds;
  for (const auto& [name, variant] : wall_renderer_variants()) {
    (void)variant;
    segment_kinds.push_back(kind_of(nation, name));
  }
  for (int variant = 0; variant < 6; ++variant) {
    out.push_back({prefix + "_" + std::to_string(variant),
                   [prefix, &palette, &geometry, variant](BuildingState) {
                     return build_wall_variant_desc(
                         prefix, palette, geometry, static_cast<WallVariant>(variant));
                   },
                   segment_kinds});
  }
  out.push_back({prefix + "_gate",
                 [prefix, &palette, &geometry](BuildingState) {
                   return build_wall_gate_desc(prefix, palette, geometry);
                 },
                 {kind_of(nation, "wall_gate")}});
  out.push_back({prefix + "_gate_leaf",
                 [prefix, &timber](BuildingState) {
                   return build_wall_gate_leaf_desc(prefix, timber);
                 },
                 {kind_of(nation, "wall_gate")}});
  out.push_back({prefix + "_walk_span",
                 [prefix, &palette, &geometry](BuildingState) {
                   return build_wall_walk_span_desc(
                       prefix, palette, geometry.solid_masonry);
                 },
                 segment_kinds});
  out.push_back({prefix + "_walk_landing",
                 [prefix, &palette, &geometry](BuildingState) {
                   return build_wall_walk_landing_desc(
                       prefix, palette, geometry.solid_masonry);
                 },
                 segment_kinds});
  for (const int hand : {1, -1}) {
    out.push_back({wall_stair_name(prefix, hand),
                   [prefix, &palette, &geometry, hand](BuildingState) {
                     return build_wall_walk_stair_desc(
                         prefix, palette, geometry.solid_masonry, hand);
                   },
                   segment_kinds});
  }
  out.push_back({prefix + "_ladder",
                 [prefix, &timber](BuildingState) {
                   return build_wall_ladder_desc(prefix, timber);
                 },
                 {kind_of(nation, "wall_ladder")}});
}

// Crews of all three nations build the same field defences. Each model
// serves both a finished site and the placement preview.
const QVector3D k_timber{0.42F, 0.23F, 0.09F};
const QVector3D k_cut_wood{0.81F, 0.60F, 0.32F};
const QVector3D k_iron{0.18F, 0.20F, 0.23F};
const QVector3D k_steel{0.70F, 0.78F, 0.83F};
const QVector3D k_ember{1.00F, 0.35F, 0.04F};

auto build_barricade(BuildingState) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc kit("field_barricade");
  kit.add_cylinder({-1.9F, 0.64F, 0}, {1.9F, 0.64F, 0}, 0.18F, k_timber);
  for (float x : {-1.5F, -0.5F, 0.5F, 1.5F}) {
    for (float side : {-1.0F, 1.0F}) {
      float const offset = x + side * 0.12F;
      QVector3D const tip{offset, 1.23F, side * 0.35F};
      kit.add_cylinder({offset, 0, -side * 0.42F}, tip, 0.13F, k_timber);
      kit.add_cone(tip, {offset, 1.56F, side * 0.55F}, 0.13F, k_cut_wood);
    }
    kit.add_cylinder({x - 0.08F, 0.64F, 0}, {x + 0.08F, 0.64F, 0}, 0.23F, k_cut_wood);
  }
  return kit;
}

auto build_spikes(BuildingState) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc kit("field_spikes");
  for (float z : {-0.30F, 0.30F}) {
    kit.add_cylinder({-1.2F, 0.09F, z}, {1.2F, 0.09F, z}, 0.09F, k_timber);
    for (float x : {-1.0F, -0.5F, 0.0F, 0.5F, 1.0F}) {
      kit.add_cone({x, 0.11F, z}, {x, 0.79F, z * 1.6F}, 0.15F, k_steel);
    }
  }
  return kit;
}

auto build_snare(BuildingState) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc kit("field_snare_trap");
  const QVector3D cord{0.31F, 0.84F, 0.88F};
  for (float x : {-0.62F, 0.62F}) {
    for (float z : {-0.62F, 0.62F}) {
      kit.add_cylinder({x, 0, z}, {x, 0.41F, z}, 0.09F, k_timber);
      kit.add_cylinder({x, 0.22F, z}, {0, 0.13F, 0}, 0.04F, cord);
    }
    kit.add_cylinder({x, 0.22F, -0.62F}, {x, 0.22F, 0.62F}, 0.04F, cord);
    kit.add_cylinder({-0.62F, 0.22F, x}, {0.62F, 0.22F, x}, 0.04F, cord);
  }
  return kit;
}

auto build_barrel(BuildingState) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc kit("field_incendiary_barrel");
  kit.add_cylinder({0, 0, 0}, {0, 1.1F, 0}, 0.43F, {0.70F, 0.11F, 0.04F});
  for (float h : {0.15F, 0.87F}) {
    kit.add_cylinder({0, h, 0}, {0, h + 0.11F, 0}, 0.46F, k_iron);
  }
  kit.add_cylinder({0, 1.1F, 0}, {0.15F, 1.32F, 0}, 0.055F, k_cut_wood);
  kit.add_cone({0.15F, 1.32F, 0}, {0.13F, 1.55F, 0}, 0.095F, k_ember);
  return kit;
}

auto build_oil(BuildingState) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc kit("field_burning_oil");
  for (float x : {-0.55F, 0.55F}) {
    for (float z : {-0.55F, 0.55F}) {
      kit.add_cylinder({x, 0, z}, {x * 0.5F, 0.95F, z * 0.5F}, 0.11F, k_timber);
    }
  }
  kit.add_cylinder({0, 0.76F, 0}, {0, 1.08F, 0}, 0.50F, k_iron);
  kit.add_cylinder({0, 1.00F, 0}, {0, 1.52F, 0}, 0.68F, k_iron);
  kit.add_cylinder({0, 1.45F, 0}, {0, 1.56F, 0}, 0.75F, k_steel);
  kit.add_cylinder({0, 1.55F, 0}, {0, 1.58F, 0}, 0.63F, k_ember);
  for (float x : {-0.32F, 0.0F, 0.32F}) {
    const float top = x == 0.0F ? 2.26F : 1.96F;
    kit.add_cone({x, 1.58F, 0}, {x - 0.12F, top, 0}, 0.19F, {1.0F, 0.68F, 0.06F});
  }
  return kit;
}

void add_field_defences(std::vector<BuildingArchetypeCatalogEntry>& out) {
  const auto add = [&](const std::string& type, auto build) {
    out.push_back({"field_" + type,
                   build,
                   {kind_of("roman", type),
                    kind_of("carthage", type),
                    kind_of("iron_sepulcher", type)}});
  };
  add("barricade", build_barricade);
  add("burning_oil", build_oil);
  add("snare_trap", build_snare);
  add("spikes", build_spikes);
  add("incendiary_barrel", build_barrel);
}

auto build_catalog() -> std::vector<BuildingArchetypeCatalogEntry> {
  std::vector<BuildingArchetypeCatalogEntry> out;

  add_nation_buildings(out,
                       "roman",
                       &Roman::build_home_desc,
                       &Roman::build_barracks_desc,
                       &Roman::build_tower_desc,
                       &Roman::build_marketplace_desc,
                       &Roman::build_temple_desc,
                       Dress::roman_style());
  add_nation_buildings(out,
                       "carthage",
                       &Carthage::build_home_desc,
                       &Carthage::build_barracks_desc,
                       &Carthage::build_tower_desc,
                       &Carthage::build_marketplace_desc,
                       &Carthage::build_temple_desc,
                       Dress::carthage_style());

  for (int variant = 0; variant < k_tenement_variant_count; ++variant) {
    out.push_back(
        {"roman_tenement_variant_" + std::to_string(variant),
         [variant](BuildingState state) {
           return Roman::build_tenement_desc(state, variant);
         },
         {kind_of("roman", Game::Visuals::styled_building_type("home", "tenement"))}});
    out.push_back({"carthage_tenement_variant_" + std::to_string(variant),
                   [variant](BuildingState state) {
                     return Carthage::build_tenement_desc(state, variant);
                   },
                   {kind_of("carthage",
                            Game::Visuals::styled_building_type("home", "tenement"))}});
  }

  for (const auto& landmark : k_city_landmarks) {
    out.push_back(
        {std::string(landmark.prefix) + "0",
         landmark.build,
         {Game::Visuals::building_asset_key(
             landmark.nation,
             Game::Visuals::styled_building_type(landmark.type, landmark.style))}});
  }
  for (const auto& bay : k_colosseum_bays) {
    out.push_back(
        {std::string(bay.prefix) + "0",
         [bay](BuildingState state) { return build_colosseum_desc(state, bay); },
         {kind_of("roman",
                  Game::Visuals::styled_building_type("marketplace", bay.style))}});
  }

  struct MarketLook {
    const char* nation;
    const PorticoLook* portico;
    const DockLook* dock;
  };
  for (const MarketLook& look :
       {MarketLook{"roman", &roman_portico_look(), &roman_dock_look()},
        MarketLook{"carthage", &carthage_portico_look(), &carthage_dock_look()}}) {
    for (int variant = 0; variant < k_portico_variant_count; ++variant) {
      std::vector<std::string> const kinds{
          kind_of(look.nation,
                  Game::Visuals::styled_building_type(
                      "marketplace",
                      variant == k_portico_basilica_variant ? "basilica" : "portico"))};
      out.push_back({std::string(look.portico->name_prefix) + std::to_string(variant),
                     [portico = look.portico, variant](BuildingState state) {
                       return build_portico_desc(*portico, state, variant);
                     },
                     std::move(kinds)});
    }
    for (int variant = 0; variant < Game::Visuals::Vessels::k_dock_trades; ++variant) {
      out.push_back(
          {std::string(look.dock->name_prefix) + std::to_string(variant),
           [dock = look.dock, variant](BuildingState state) {
             return build_dock_desc(*dock, state, variant);
           },
           {kind_of(look.nation,
                    Game::Visuals::styled_building_type("marketplace", "dock"))}});
    }
    for (const auto kind : Game::Visuals::Vessels::k_kinds) {
      for (const bool moored : {true, false}) {
        out.push_back({vessel_archetype_name(*look.dock, kind, moored),
                       [dock = look.dock, kind, moored](BuildingState) {
                         return build_vessel_desc(*dock, kind, moored);
                       },
                       {std::string(k_vessel_renderer)}});
      }
    }
    out.push_back({std::string(look.dock->vessel_prefix) + "oar",
                   [dock = look.dock](BuildingState) { return build_oar_desc(*dock); },
                   {std::string(k_vessel_renderer)}});
  }

  for (const PlazaLook* look : {&roman_plaza_look(), &carthage_plaza_look()}) {
    const char* nation = look->dress.punic() ? "carthage" : "roman";
    for (int variant = 0; variant < Game::Visuals::Town::StallsLot::k_variant_count;
         ++variant) {
      out.push_back(
          {std::string(look->stalls_prefix) + std::to_string(variant),
           [look, variant](BuildingState state) {
             return build_stalls_desc(*look, state, variant);
           },
           {kind_of(nation,
                    Game::Visuals::styled_building_type("marketplace", "stalls"))}});
    }
    out.push_back(
        {std::string(look->fountain_prefix) + "0",
         [look](BuildingState state) { return build_fountain_desc(*look, state); },
         {kind_of(nation,
                  Game::Visuals::styled_building_type("marketplace", "fountain"))}});
  }

  for (const StableLook* look : {&roman_stable_look(), &carthage_stable_look()}) {
    out.push_back(
        {std::string(look->name_prefix) + "0",
         [look](BuildingState state) { return build_stable_desc(*look, state); },
         {kind_of(look->dress.punic() ? "carthage" : "roman",
                  Game::Visuals::styled_building_type("marketplace", "stable"))}});
  }

  out.push_back({"carthage_barracks_palms",
                 &Carthage::build_barracks_palms_desc,
                 {kind_of("carthage", "barracks")}});
  out.push_back({"roman_barracks_grounds",
                 &Roman::build_barracks_grounds_desc,
                 {kind_of("roman", "barracks")}});
  out.push_back({"carthage_barracks_grounds",
                 &Carthage::build_barracks_grounds_desc,
                 {kind_of("carthage", "barracks")}});
  for (const Dress::Style* style : {&Dress::roman_style(), &Dress::carthage_style()}) {
    const std::string nation = style->punic() ? "carthage" : "roman";
    out.push_back(
        {nation + "_barracks_stock_yard",
         [style](BuildingState state) { return build_stock_yard_desc(*style, state); },
         {kind_of(nation, "barracks")}});
  }
  for (const StockLoad load : k_stock_loads) {
    for (int pieces = 1; pieces <= stock_pieces(load); ++pieces) {
      out.push_back({stock_load_name(load, pieces),
                     [load, pieces](BuildingState) {
                       return build_stock_load_desc(load, pieces);
                     },
                     {kind_of("roman", "barracks"), kind_of("carthage", "barracks")}});
    }
  }
  out.push_back({"carthage_barracks_firs",
                 &Carthage::build_barracks_firs_desc,
                 {kind_of("carthage", "barracks")}});

  // The nation-unique buildings: each nation's archetype set uses the owning
  // culture's design (a Roman who captures stables gets Punic stables).
  for (const std::string nation : {"roman", "carthage"}) {
    const auto named = [](std::string name, auto build) {
      return [name = std::move(name), build](BuildingState state) {
        BuildingArchetypeDesc desc = build(state);
        desc.set_name(name);
        return desc;
      };
    };
    const auto add = [&](const std::string& suffix, auto build) {
      out.push_back({nation + suffix,
                     named(nation + suffix, build),
                     {kind_of(nation, suffix.substr(1))}});
    };
    add("_mercenary_camp", &Carthage::build_mercenary_camp_desc);
    add("_castra", &Roman::build_castra_desc);
    add("_elephant_stables", &Carthage::build_elephant_stables_desc);
    add("_fabrica", &Roman::build_fabrica_desc);
  }

  add_nation_walls(out, "roman", Roman::wall_palette(), Roman::wall_geometry());
  add_nation_walls(
      out, "carthage", Carthage::wall_palette(), Carthage::wall_geometry());
  add_nation_walls(
      out, "iberians", Iberians::wall_palette(), Iberians::wall_geometry());
  for (const MasonryWallLook* look :
       {&roman_masonry_wall(), &carthage_masonry_wall()}) {
    add_nation_walls(
        out, std::string(look->slug), *look->palette, *look->geometry, look->timber);
  }

  add_field_defences(out);
  add_building_upgrade_descriptions(out);
  return out;
}

} // namespace

auto building_archetype_catalog() -> const std::vector<BuildingArchetypeCatalogEntry>& {
  static const std::vector<BuildingArchetypeCatalogEntry> k_catalog = build_catalog();
  return k_catalog;
}

} // namespace Render::GL
