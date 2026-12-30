#include "render/entity/lot_building_renderer.h"

#include <QVector3D>

#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "game/core/entity.h"
#include "game/map/terrain_service.h"
#include "game/units/landmark_walk.h"
#include "game/visuals/building_asset_key.h"
#include "game/visuals/town_layout.h"
#include "game/visuals/vessels.h"
#include "render/entity/building_archetype_library.h"
#include "render/entity/city_landmark_authoring.h"
#include "render/entity/colosseum_banners.h"
#include "render/entity/entity_presentation.h"
#include "render/entity/home_renderer_common.h"
#include "render/entity/market_lot.h"
#include "render/entity/plaza_authoring.h"
#include "render/entity/registry.h"
#include "render/entity/settlement_birds.h"
#include "render/entity/stable_authoring.h"
#include "render/frame/entity_appearance.h"
#include "render/frame/submitter.h"

namespace Render::GL {
namespace {

// The shopkeeper, where the trade is done: the simulation measures from here.
const std::array<QVector3D, 1> k_shop_counter{
    QVector3D(MarketLot::k_keeper_x, MarketLot::k_floor, MarketLot::k_keeper_z)};
const std::array<AmbientPerson, 1> k_shopkeeper{
    AmbientPerson{.role = AmbientRole::Haggle,
                  .route = k_shop_counter,
                  .facing = QVector3D(MarketLot::k_keeper_x, 0.0F, 3.0F),
                  .serves = true}};

// The groom takes hay from the heap to each of the stalls, behind the horses.
namespace StableLot = Game::Visuals::Town::StableLot;
constexpr float k_behind_the_horses = -0.24F;
const std::array<QVector3D, 4> k_grooms_round{
    QVector3D(StableLot::k_hay.x + 0.12F, StableLot::k_yard, k_behind_the_horses),
    QVector3D(-0.45F, StableLot::k_yard, k_behind_the_horses),
    QVector3D(0.30F, StableLot::k_yard, k_behind_the_horses),
    QVector3D(1.05F, StableLot::k_yard, k_behind_the_horses)};
const std::array<AmbientPerson, 1> k_groom{
    AmbientPerson{.role = AmbientRole::Porter,
                  .route = k_grooms_round,
                  .facing = QVector3D(0.0F, 0.0F, -3.0F)}};

// The landmarks are authored in metres, then reduced to market-lot units.
namespace Walk = Game::Units::LandmarkWalk;

auto place(float x, float y, float z) -> QVector3D {
  return QVector3D(x, y, z) / Walk::k_scale.horizontal;
}

auto visitor(const QVector3D& spot,
             const QVector3D& facing,
             AmbientRole role = AmbientRole::Stand) -> AmbientPerson {
  return {.role = role, .route = {&spot, 1}, .facing = facing, .on_structure = true};
}

// A discussion at the end of the benches leaves the whole central aisle free.
const std::array<QVector3D, 7> k_curia_places{
    place(-5.65F, Walk::Senate::k_floor, 3.10F),
    place(-4.30F, Walk::Senate::k_floor, 3.10F),
    place(4.35F, Walk::Senate::k_floor, 3.10F),
    place(-5.10F, Walk::Senate::k_floor, 5.46F),
    place(5.10F, Walk::Senate::k_floor, 5.46F),
    place(4.65F, Walk::Senate::k_floor, -5.42F),
    place(-4.65F, Walk::Senate::k_floor, -5.42F)};
const std::array<AmbientPerson, 7> k_assembly{
    visitor(k_curia_places[0], k_curia_places[1], AmbientRole::Haggle),
    visitor(k_curia_places[1], k_curia_places[0]),
    visitor(k_curia_places[2], place(0.F, 0.F, -2.95F)),
    visitor(k_curia_places[3], place(0.F, 0.F, 12.F)),
    visitor(k_curia_places[4], place(0.F, 0.F, 12.F)),
    visitor(k_curia_places[5], k_curia_places[2], AmbientRole::Weave),
    visitor(k_curia_places[6], k_curia_places[0])};

// The attendant follows the outer aisle and pauses to speak by the dais.
const std::array<QVector3D, 2> k_palace_round{
    place(-6.60F, Walk::Palace::k_floor, 1.55F),
    place(-6.60F, Walk::Palace::k_floor, -5.95F)};
const QVector3D k_auditor = place(-5.35F, Walk::Palace::k_floor, -5.95F);
const QVector3D k_petitioner = place(2.90F, Walk::Palace::k_floor, -4.10F);
const QVector3D k_usher = place(6.20F, Walk::Palace::k_floor, 1.F);
const QVector3D k_envoy = place(6.55F, Walk::Palace::k_floor, -0.30F);
const std::array<AmbientPerson, 5> k_court{
    AmbientPerson{.role = AmbientRole::Stroll,
                  .route = k_palace_round,
                  .facing = k_auditor,
                  .linger = AmbientRole::Haggle,
                  .on_structure = true},
    visitor(k_auditor, k_palace_round.back()),
    visitor(k_petitioner, place(0.F, 0.F, -8.20F)),
    visitor(k_usher, k_envoy, AmbientRole::Haggle),
    visitor(k_envoy, k_usher)};

// The priest and a visitor approach different shrines around the rotunda.
namespace Pantheon = Walk::Pantheon;
const std::array<QVector3D, 2> k_priest_route{
    place(2.40F, Pantheon::k_floor, 1.10F),
    place(4.28F, Pantheon::k_floor, Pantheon::k_center_z)};
const std::array<QVector3D, 2> k_pilgrim_route{
    place(-2.10F, Pantheon::k_floor, 0.75F),
    place(-3.02F, Pantheon::k_floor, Pantheon::k_center_z - 3.02F)};
const std::array<AmbientPerson, 2> k_worshippers{
    AmbientPerson{.role = AmbientRole::Stroll,
                  .route = k_priest_route,
                  .facing = place(5.90F, 0.F, Pantheon::k_center_z),
                  .linger = AmbientRole::Kneel,
                  .priest = true,
                  .on_structure = true},
    AmbientPerson{.role = AmbientRole::Stroll,
                  .route = k_pilgrim_route,
                  .facing = place(-4.17F, 0.F, Pantheon::k_center_z - 4.17F),
                  .linger = AmbientRole::Kneel,
                  .on_structure = true}};

auto terrace(float x, int row) -> QVector3D {
  return place(x,
               Colosseum::row_top(row),
               Colosseum::row_front(row) + 0.5F * Colosseum::k_row_depth);
}

// Leave the stairs and the mouths of the tunnels clear. Vary the group
// along the oval using the same stable seed as the stonework.
const std::array<QVector3D, 6> k_stands{terrace(-0.96F, 2),
                                        terrace(1.20F, 8),
                                        terrace(-1.23F, 12),
                                        terrace(1.12F, 4),
                                        terrace(-1.28F, 7),
                                        terrace(1.46F, 13)};
const QVector3D k_arena = place(0.F, 0.F, -20.F);
const std::array<AmbientPerson, 6> k_spectators{
    visitor(k_stands[0], k_arena, AmbientRole::Spectator),
    visitor(k_stands[1], k_arena, AmbientRole::Spectator),
    visitor(k_stands[2], k_arena, AmbientRole::Spectator),
    visitor(k_stands[3], k_arena, AmbientRole::Spectator),
    visitor(k_stands[4], k_arena, AmbientRole::Spectator),
    visitor(k_stands[5], k_arena, AmbientRole::Spectator)};

auto landmark_people(std::string_view style,
                     std::uint32_t seed) -> std::span<const AmbientPerson> {
  if (style == "curia_julia") {
    return k_assembly;
  }
  if (style == "byrsa_palace") {
    return k_court;
  }
  if (style == "pantheon") {
    return k_worshippers;
  }
  if (style.starts_with("colosseum")) {
    const auto first = seed % (k_spectators.size() - 1);
    return std::span(k_spectators).subspan(first, 1 + ((seed >> 8U) & 1U));
  }
  return {};
}

} // namespace

void register_lot_building_renderer(EntityRendererRegistry& registry,
                                    const LotBuildingConfig& config) {
  auto sets = std::make_shared<std::vector<const BuildingArchetypeSet*>>();
  for (int variant = 0; variant < config.variant_count; ++variant) {
    sets->push_back(&building_archetype_set(std::string(config.archetype_prefix) +
                                            std::to_string(variant)));
  }
  register_building_renderer(
      registry,
      config.nation_slug,
      Game::Visuals::styled_building_type(config.building_type, config.style),
      [config, sets](const DrawContext& ctx,
                     const EntityPresentation& presentation,
                     ISubmitter& out) {
        if (ctx.entity == nullptr) {
          return;
        }
        const float x = ctx.model(0, 3);
        const float z = ctx.model(2, 3);
        const bool run = config.run_variant != nullptr;
        const std::uint32_t seed =
            run ? lot_run_seed(x, z, ctx.model(0, 2), ctx.model(2, 2))
                : home_placement_seed(
                      x, z, static_cast<std::uint32_t>(ctx.entity->get_id()));
        const int variant =
            std::clamp(run ? config.run_variant(seed)
                           : (config.variant != nullptr ? config.variant(x, z) : 0),
                       0,
                       config.variant_count - 1);
        const BuildingState state = presented_building_state(presentation, ctx);
        const TownPalette palette =
            config.palette(Render::entity_color(*ctx.entity), seed, state);
        submit_building_instance(
            out,
            ctx,
            (*sets)[static_cast<std::size_t>(variant)]->for_state(state),
            palette,
            run ? 1.0F + static_cast<float>(seed & 0xFFFU) : 0.0F);
        if (state == BuildingState::Normal && config.nation_slug == "carthage") {
          if (config.style == "dock") {
            submit_settlement_birds(ctx, out, BirdHabitat::Quay, seed);
          } else if (config.style == "stalls") {
            submit_settlement_birds(ctx, out, BirdHabitat::Market, seed);
          }
        }
        const bool grandstand =
            state == BuildingState::Normal && config.style.starts_with("colosseum");
        if (grandstand && ctx.world_view.terrain_or_empty().arena_games()) {
          submit_colosseum_banners(ctx, out, config.style);
          submit_arena_spectators(ctx, out, seed);
        } else {
          auto people = config.people;
          if (people.empty() && state == BuildingState::Normal) {
            people = landmark_people(config.style, seed);
          }
          submit_ambient_people(ctx,
                                out,
                                config.nation_slug == "carthage",
                                people,
                                {},
                                config.building_type);
        }
        draw_building_selection_overlay(out, ctx, config.selection);
      });
}

void register_market_lot_renderers(EntityRendererRegistry& registry) {
  for (const auto& landmark : k_city_landmarks) {
    register_lot_building_renderer(
        registry,
        LotBuildingConfig{
            .nation_slug = landmark.nation,
            .building_type = landmark.type,
            .style = landmark.style,
            .archetype_prefix = landmark.prefix,
            .palette = landmark.nation == "roman" ? &roman_town_palette
                                                  : &carthage_town_palette,
            .selection = {landmark.selection_radius, landmark.selection_radius}});
  }
  for (const auto& bay : k_colosseum_bays) {
    register_lot_building_renderer(registry,
                                   LotBuildingConfig{.nation_slug = "roman",
                                                     .building_type = "marketplace",
                                                     .style = bay.style,
                                                     .archetype_prefix = bay.prefix,
                                                     .palette = &roman_town_palette,
                                                     .selection = {7.4F, 7.4F}});
  }

  struct Nation {
    std::string_view slug;
    TownPaletteResolver palette;
  };
  for (const Nation& nation : {Nation{"roman", &roman_town_palette},
                               Nation{"carthage", &carthage_town_palette}}) {
    static const std::string k_roman_portico = "roman_portico_variant_";
    static const std::string k_punic_portico = "carthage_portico_variant_";
    static const std::string k_roman_dock = "roman_dock_variant_";
    static const std::string k_punic_dock = "carthage_dock_variant_";
    const bool roman = nation.slug == "roman";
    register_lot_building_renderer(
        registry,
        LotBuildingConfig{.nation_slug = nation.slug,
                          .building_type = "marketplace",
                          .style = "portico",
                          .archetype_prefix = roman ? k_roman_portico : k_punic_portico,
                          .variant_count = k_portico_variant_count,
                          .run_variant = &portico_run_variant,
                          .palette = nation.palette,
                          .people = k_shopkeeper,
                          .selection = BuildingSelectionStyle{3.1F, 3.1F}});
    register_lot_building_renderer(
        registry,
        LotBuildingConfig{
            .nation_slug = nation.slug,
            .building_type = "marketplace",
            .style = "basilica",
            .archetype_prefix = roman ? k_roman_portico : k_punic_portico,
            .variant_count = k_portico_variant_count,
            .run_variant = [](std::uint32_t) { return k_portico_basilica_variant; },
            .palette = nation.palette,
            .people = k_shopkeeper,
            .selection = BuildingSelectionStyle{3.1F, 3.1F}});
    register_lot_building_renderer(
        registry,
        LotBuildingConfig{.nation_slug = nation.slug,
                          .building_type = "marketplace",
                          .style = "dock",
                          .archetype_prefix = roman ? k_roman_dock : k_punic_dock,
                          .variant_count = Game::Visuals::Vessels::k_dock_trades,
                          .variant = &Game::Visuals::Vessels::dock_trade,
                          .palette = nation.palette,
                          .selection = BuildingSelectionStyle{3.1F, 3.1F}});
    const PlazaLook& plaza = roman ? roman_plaza_look() : carthage_plaza_look();
    register_lot_building_renderer(
        registry,
        LotBuildingConfig{.nation_slug = nation.slug,
                          .building_type = "marketplace",
                          .style = "stalls",
                          .archetype_prefix = plaza.stalls_prefix,
                          .variant_count =
                              Game::Visuals::Town::StallsLot::k_variant_count,
                          .variant = &Game::Visuals::Town::StallsLot::visual_variant,
                          .palette = nation.palette,
                          .selection = BuildingSelectionStyle{3.1F, 3.1F}});
    register_lot_building_renderer(
        registry,
        LotBuildingConfig{.nation_slug = nation.slug,
                          .building_type = "marketplace",
                          .style = "fountain",
                          .archetype_prefix = plaza.fountain_prefix,
                          .palette = nation.palette,
                          .selection = BuildingSelectionStyle{2.6F, 2.6F}});
    register_lot_building_renderer(
        registry,
        LotBuildingConfig{
            .nation_slug = nation.slug,
            .building_type = "marketplace",
            .style = "stable",
            .archetype_prefix =
                (roman ? roman_stable_look() : carthage_stable_look()).name_prefix,
            .palette = nation.palette,
            .people = k_groom,
            .selection = BuildingSelectionStyle{3.1F, 3.1F}});
  }
}

} // namespace Render::GL
