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
#include "render/entity/field_defence_authoring.h"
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

// Crews of all three nations build the same field defences.
void add_field_defences(std::vector<BuildingArchetypeCatalogEntry>& out) {
  const auto add = [&](const std::string& type, auto build) {
    out.push_back({"field_" + type,
                   [build](BuildingState) { return build(); },
                   {kind_of("roman", type),
                    kind_of("carthage", type),
                    kind_of("iron_sepulcher", type)}});
  };
  add("barricade", FieldDefence::build_barricade_desc);
  add("burning_oil", FieldDefence::build_oil_desc);
  add("snare_trap", FieldDefence::build_snare_desc);
  add("spikes", FieldDefence::build_spikes_desc);
  add("incendiary_barrel", FieldDefence::build_barrel_desc);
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
  out.push_back({std::string(k_colosseum_carcer),
                 &build_colosseum_carcer_desc,
                 {kind_of(std::string(roman_masonry_wall().slug), "wall_gate")}});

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
