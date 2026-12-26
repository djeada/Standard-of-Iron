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
#include "game/core/wall_walk_geometry.h"
#include "game/units/building_body.h"
#include "render/entity/building_archetype_catalog.h"
#include "render/entity/building_archetype_library.h"
#include "render/entity/building_ornaments.h"
#include "render/entity/building_render_common.h"
#include "render/entity/elephant_stables_layout.h"
#include "render/entity/home_activity.h"
#include "render/entity/mercenary_camp_layout.h"
#include "render/entity/nations/carthage/building_palette.h"
#include "render/entity/nations/roman/building_palette.h"
#include "render/entity/roman_nation_buildings_layout.h"
#include "render/entity/tenement_layout.h"
#include "render/entity/town_roof.h"
#include "render/entity/wall_authoring.h"
#include "render/entity/wall_gate_authoring.h"
#include "render/frame/draw_context.h"
#include "render/frame/draw_resources.h"
#include "render/frame/entity_appearance.h"
#include "render/frame/submitter.h"
#include "render/frame/upgrade_transition.h"

namespace Render::GL {
namespace {
namespace Rome = Roman::BuildingPalette;
namespace Punic = Carthage::BuildingPalette;
using Game::Units::SpawnType;
using Parts = BuildingArchetypeDesc;

constexpr std::uint8_t k_team = 0;
constexpr std::uint8_t k_masonry = 1;
constexpr std::uint8_t k_trim = 2;
constexpr QVector3D k_recess{0.12F, 0.095F, 0.085F};
constexpr QVector3D k_lamplight{1.0F, 0.66F, 0.27F};
constexpr float k_floor = 1.06F;
constexpr float k_storey = 1.38F;
constexpr float k_roman_flue = 0.52F;
constexpr float k_punic_flue = 0.43F;

auto ease(float progress, float start, float end) -> float {
  const float t = std::clamp((progress - start) / (end - start), 0.0F, 1.0F);
  return t * t * (3.0F - 2.0F * t);
}

// A socket and a faceted point pick up the diamond on the hangings.
void add_finial(Parts& parts, const QVector3D& foot, float height, float half) {
  const BuildingPartMaterial metal(parts, k_building_material_metal);
  parts.add_tapered_box(foot + QVector3D(0, .15F * height, 0),
                        {half, .15F * height, half},
                        BuildingTaper{.bottom_x = .62F, .bottom_z = .62F},
                        Rome::k_bronze);
  parts.add_tapered_box(foot + QVector3D(0, .65F * height, 0),
                        {half, .35F * height, half},
                        BuildingTaper{.top_x = 0, .top_z = 0},
                        k_gilt);
}

// Use the same woven border and diamond on gallery hangings and field standards.
void add_hanging(Parts& parts,
                 const QVector3D& centre,
                 BuildingFacadePlane plane,
                 float width,
                 float height) {
  const auto size = [plane](float half, float rise, float depth) {
    return Detail::facade_scale(plane, half, rise, depth);
  };
  const BuildingPartMaterial cloth(parts, k_building_material_cloth);
  parts.add_box(centre, size(width, height, .012F), k_gilt);
  parts.add_palette_box(centre, size(width * .91F, height * .90F, .016F), k_team);
  const float diamond = std::min(width, height) * .41F;
  const auto turn = Detail::facade_rotation(plane, 45);
  parts.add_palette_rotated_box(
      centre, size(diamond * .50F, diamond * .50F, .026F), turn, k_team);
  parts.add_rotated_box(centre, size(diamond, diamond, .021F), turn, k_gilt);
}

void add_window(Parts& parts, const QVector3D& centre, bool side, bool lit) {
  const auto face = side ? BuildingFacadePlane::ZY : BuildingFacadePlane::XY;
  const auto plane = [face](float x, float y, float z) {
    return Detail::facade_scale(face, x, y, z);
  };
  const auto normal = side ? centre.x() : centre.z();
  const float out = normal < 0 ? -1.0F : 1.0F;
  const auto at = [&](float x, float y, float depth) {
    return Detail::facade_point(centre, face, x, y, depth, out);
  };
  const BuildingPartMaterial timber(parts, k_building_material_wood);
  parts.add_box(centre, plane(0.157F, 0.225F, 0.016F), Rome::k_cedar_dark);
  parts.add_box(
      at(0, 0, 0.021F), plane(0.128F, 0.192F, 0.008F), lit ? k_lamplight : k_recess);
  parts.add_box(at(0, 0, 0.035F), plane(0.013F, 0.199F, 0.012F), Rome::k_cedar);
  parts.add_box(at(0, 0.042F, 0.039F), plane(0.134F, 0.013F, 0.012F), Rome::k_cedar);
  const BuildingPartMaterial stone(parts, k_building_material_stone);
  parts.add_box(
      at(0, -0.23F, 0.016F), plane(0.184F, 0.022F, 0.058F), Rome::k_marble_shade);
  parts.add_palette_box(at(0, 0.239F, 0.016F), plane(0.19F, 0.025F, 0.036F), k_trim);
}

void add_loggia(Parts& parts, bool punic, float front) {
  parts.add_box({0, 0.618F, 0.96F}, {0.856F, 0.044F, 0.224F}, Rome::k_marble);
  parts.add_palette_box({0, 0.572F, 1.165F}, {0.864F, 0.032F, 0.03F}, k_trim);
  for (float x : {-0.742F, -0.282F, 0.282F, 0.742F}) {
    parts.add_box(
        {x, 0.474F, 0.969F}, {0.052F, 0.08F, 0.153F}, Rome::k_limestone_shade);
    parts.add_box({x, 0.552F, 1.090F}, {0.068F, 0.031F, 0.107F}, Rome::k_marble);
    parts.add_box({x, .690F, 1.094F}, {.071F, .032F, .064F}, Rome::k_marble_shade);
    {
      const BuildingPartMaterial post(
          parts, punic ? k_building_material_wood : k_building_material_stone);
      parts.add_cylinder({x, .71F, 1.094F},
                         {x, 1.265F, 1.094F},
                         .042F,
                         punic ? Punic::k_wood_dark : Rome::k_marble);
    }
    parts.add_box({x, 1.291F, 1.094F}, {0.066F, 0.041F, 0.067F}, Rome::k_marble_shade);
  }
  const BuildingPartMaterial timber(parts, k_building_material_wood);
  parts.add_box({0, 0.964F, front}, {0.177F, 0.308F, 0.02F}, Rome::k_cedar_dark);
  for (float x : {-0.081F, 0.081F}) {
    parts.add_box({x, 0.954F, front + 0.026F}, {0.075F, 0.285F, 0.01F}, Rome::k_cedar);
  }
  for (int i = -5; i <= 5; ++i) {
    parts.add_box({static_cast<float>(i) * 0.15F, 0.786F, 1.14F},
                  {0.016F, 0.132F, 0.025F},
                  Rome::k_cedar);
  }
  parts.add_box({0, 0.932F, 1.14F}, {0.817F, 0.024F, 0.035F}, Rome::k_cedar_dark);
  add_hanging(parts, {0, .816F, 1.181F}, BuildingFacadePlane::XY, .222F, .167F);
}

auto upper_storey(bool punic) -> Parts {
  Parts parts(punic ? "punic_rooftop_rooms" : "roman_loggia");
  const auto plaster = punic ? Punic::k_plaster : Rome::k_plaster;
  const float front = punic ? 0.84F : 0.91F;
  const float depth = front + 0.92F;
  parts.set_material(k_building_material_stone);
  // The deep apron buries the ridges of all six possible lower roofs.
  parts.add_box({0, k_storey * 0.5F, front - depth * 0.5F},
                {0.885F, k_storey * 0.5F, depth * 0.5F},
                plaster);
  parts.add_box({0, 0.52F, 0.0F}, {0.923F, 0.05F, 0.951F}, Rome::k_marble_shade);
  parts.add_palette_box({0, 0.588F, 0.0F}, {0.923F, 0.027F, 0.958F}, k_trim);
  parts.add_palette_box({0, 1.30F, 0.046F}, {0.936F, 0.042F, 1.02F}, k_trim);
  parts.add_box({0, 1.357F, 0.075F}, {0.978F, 0.032F, 1.087F}, Rome::k_marble);
  for (float side : {-1.0F, 1.0F}) {
    for (float z : {-0.872F, front - 0.045F}) {
      parts.add_palette_box(
          {side * 0.855F, 0.94F, z}, {0.053F, 0.331F, 0.067F}, k_masonry);
    }
    add_window(parts, {side * 0.498F, 0.965F, front}, false, side < 0);
    add_window(parts, {side * 0.43F, 0.965F, -0.92F}, false, side > 0);
    for (float z : {-0.48F, 0.0F, 0.48F}) {
      add_window(parts, {side * 0.885F, 0.965F, z}, true, std::abs(z) > 0.1F);
    }
  }
  add_loggia(parts, punic, front);
  return parts;
}

void add_chimney(Parts& parts, float x, float z, float height) {
  parts.add_box({x, (height - 0.05F) * 0.5F, z},
                {0.11F, (height - 0.05F) * 0.5F, 0.11F},
                Rome::k_marble_shade);
  const BuildingPartMaterial clay(parts, k_building_material_ceramic);
  parts.add_tapered_box({x, height - .068F, z},
                        {.135F, .025F, .135F},
                        BuildingTaper{.bottom_x = .75F, .bottom_z = .75F},
                        Rome::k_terracotta_dark);
  parts.add_box({x, height - .023F, z}, {.135F, .023F, .135F}, Rome::k_terracotta);
  parts.add_box({x, height + 0.003F, z}, {0.072F, 0.006F, 0.072F}, k_recess);
}

auto tiled_roof() -> Parts {
  Parts parts("roman_upper_pantiles");
  {
    const BuildingPartMaterial timber(parts, k_building_material_wood);
    parts.add_box({0, .02F, .084F}, {1.F, .036F, 1.092F}, Rome::k_cedar_dark);
  }
  parts.set_material(k_building_material_stone);
  // Close the gable at the pitch of the tiles with a single triangular prism.
  parts.add_tapered_box({0, .247F, .084F},
                        {.898F, .195F, 1.136F},
                        BuildingTaper{.top_z = 0},
                        Rome::k_plaster_shade);
  add_pantile_roof(parts,
                   {.x0 = -1.05F,
                    .x1 = 1.05F,
                    .eave_y = 0.052F,
                    .front_z = 1.22F,
                    .rear_z = -1.052F,
                    .rise = 0.39F,
                    .tile = Rome::k_terracotta,
                    .tile_light = Rome::k_terracotta_light,
                    .tile_dark = Rome::k_terracotta_dark});
  add_chimney(parts, 0, -0.73F, k_roman_flue);
  return parts;
}

auto roof_terrace() -> Parts {
  Parts parts("punic_terrace");
  parts.set_material(k_building_material_stone);
  parts.add_box({0, 0.03F, 0.06F}, {0.973F, 0.034F, 1.044F}, Punic::k_sandstone);
  for (float s : {-1.0F, 1.0F}) {
    parts.add_box({s * 0.89F, 0.16F, 0.057F}, {0.05F, 0.112F, 1.01F}, Punic::k_plaster);
    parts.add_box({s * 0.89F, 0.28F, 0.057F}, {0.06F, 0.022F, 1.02F}, Punic::k_brick);
    parts.add_box(
        {0, 0.16F, s * 0.963F + 0.057F}, {0.84F, 0.112F, 0.05F}, Punic::k_plaster);
    parts.add_box(
        {0, 0.28F, s * 0.963F + 0.057F}, {0.84F, 0.022F, 0.06F}, Punic::k_brick);
    for (float z : {-0.91F, 1.02F}) {
      parts.add_box(
          {s * 0.89F, 0.24F, z}, {0.088F, 0.19F, 0.085F}, Punic::k_sandstone_light);
      const BuildingPartMaterial metal(parts, k_building_material_metal);
      parts.add_box({s * 0.89F, 0.44F, z}, {0.099F, 0.027F, 0.101F}, Punic::k_bronze);
    }
  }
  add_chimney(parts, 0.48F, -0.46F, k_punic_flue);
  // A cloth belvedere over the living terrace, high enough for the line of
  // laundry to sway underneath. The awning picks up the Punic teal and gold.
  for (float x : {-0.75F, 0.235F}) {
    for (float z : {-0.61F, 0.58F}) {
      const BuildingPartMaterial wood(parts, k_building_material_wood);
      parts.add_cylinder({x, 0.05F, z}, {x, 0.869F, z}, 0.032F, Punic::k_wood_dark);
      add_finial(parts, {x, .823F, z}, .162F, .055F);
    }
  }
  const BuildingPartMaterial cloth(parts, k_building_material_cloth);
  constexpr float k_half = .0855F;
  for (int i = 0; i < 7; ++i) {
    const float x = -.771F + static_cast<float>(i) * (2 * k_half);
    const auto color = i % 2 == 0 ? Punic::k_teal : Punic::k_sandstone_light;
    parts.add_box({x, .812F, 0}, {k_half, .022F, .688F}, color);
    parts.add_box({x, .721F, .677F}, {k_half, .082F, .015F}, color);
  }
  parts.add_box({-.258F, .637F, .684F}, {7 * k_half, .014F, .014F}, k_gilt);
  return parts;
}

// A pier is built in receding courses, with arrow slits on all four faces.
// Defenses have overhanging battlements; civic piers have a bronze cap.
void add_pier(Parts& p, float x, float z, float w, float h, bool crenels) {
  const BuildingPartMaterial stone(p, k_building_material_stone);
  const auto course = [&](float bottom, float top, float half, const QVector3D& color) {
    p.add_box({x, h * (bottom + top) * 0.5F, z},
              {w * half, h * (top - bottom) * 0.5F, w * half},
              color);
  };
  course(0, 0.12F, 1.18F, Rome::k_limestone_dark);
  p.add_tapered_box({x, h * .22F, z},
                    {w * 1.12F, h * .10F, w * 1.12F},
                    BuildingTaper{.top_x = .86F, .top_z = .86F},
                    Rome::k_limestone_shade);
  p.add_palette_box({x, h * 0.571F, z}, {w * 0.94F, h * 0.252F, w * 0.94F}, k_masonry);
  course(0.32F, 0.35F, 1.04F, Rome::k_marble);
  course(0.506F, 0.529F, 0.978F, Rome::k_limestone_shade);
  course(0.816F, 0.864F, 1.03F, Rome::k_marble);
  p.add_palette_box({x, h * 0.893F, z}, {w * 1.08F, h * 0.031F, w * 1.08F}, k_trim);
  {
    const BuildingPartMaterial metal(p, k_building_material_metal);
    course(0.924F, 0.94F, 1.1F, k_gilt);
  }
  course(0.94F, 1, 1.18F, Rome::k_marble_shade);
  if (!crenels) {
    const BuildingPartMaterial metal(p, k_building_material_metal);
    p.add_tapered_box({x, h * 1.03F, z},
                      {w * .92F, h * .03F, w * .92F},
                      BuildingTaper{.top_x = .76F, .top_z = .76F},
                      Rome::k_bronze);
    return;
  }
  for (float side : {-1.0F, 1.0F}) {
    p.add_box({x + side * w * 0.95F, h * 0.68F, z},
              {w * 0.024F, h * 0.081F, w * 0.105F},
              k_recess);
    p.add_box({x, h * 0.68F, z + side * w * 0.95F},
              {w * 0.105F, h * 0.081F, w * 0.024F},
              k_recess);
    for (float end : {-1.0F, 1.0F}) {
      p.add_palette_box({x + side * w * 0.811F, h + w * 0.41F, z + end * w * 0.811F},
                        {w * 0.34F, w * 0.41F, w * 0.34F},
                        k_masonry);
    }
  }
}

void add_curtain(Parts& parts,
                 float x,
                 float z,
                 float half,
                 float width,
                 float height,
                 bool across_x,
                 float bottom = 0.0F) {
  const BuildingPartMaterial stone(parts, k_building_material_stone);
  const auto along = [across_x](float length, float y, float depth) {
    return across_x ? QVector3D(length, y, depth) : QVector3D(depth, y, length);
  };
  const QVector3D base(x, 0, z);
  parts.add_palette_box(base + QVector3D(0, (height + bottom) * 0.5F, 0),
                        along(half, (height - bottom) * 0.5F, width),
                        k_masonry);
  parts.add_box(base + QVector3D(0, height, 0),
                along(half, height * 0.062F, width * 1.2F),
                Rome::k_limestone_dark);
  const int count = std::max(2, static_cast<int>(std::lround(half / (2.4F * width))));
  const float step = 2.0F * half / static_cast<float>(count);
  for (int i = 0; i < count; ++i) {
    const float offset = -half + (static_cast<float>(i) + 0.5F) * step;
    parts.add_palette_box(base + along(offset, height * 1.16F, 0),
                          along(step * 0.25F, height * 0.105F, width * 1.1F),
                          k_masonry);
  }
}

auto tower_bastions(bool punic) -> Parts {
  Parts parts("tower_bastions");
  for (float s : {-1.0F, 1.0F}) {
    for (float d : {-1.0F, 1.0F}) {
      add_pier(parts, s * 0.938F, d * 0.938F, 0.319F, 3.54F, true);
      if (punic) {
        add_finial(parts, {s * .938F, 3.53F, d * .938F}, .582F, .139F);
      }
    }
    // Span only the gallery. The torches and national relief remain visible below.
    add_curtain(parts, 0, s * 1.11F, 0.64F, 0.095F, 2.994F, true, 2.73F);
    add_curtain(parts, s * 1.11F, 0, 0.64F, 0.095F, 2.994F, false, 2.73F);
    add_hanging(parts, {s * 1.218F, 2.43F, 0}, BuildingFacadePlane::ZY, .283F, .50F);
  }
  return parts;
}

// A buttress on either outer face of both towers. It stands out a hand's breadth, so
// that whoever walks along the tower does not walk through it.
auto gate_bastions(bool stone_wall) -> Parts {
  Parts parts("gate_bastions");
  constexpr float k_width = 0.26F;
  constexpr float k_z = k_gatehouse.tower_half - 0.14F;
  const float height = k_gatehouse.tower_top * (stone_wall ? 0.70F : 0.62F);
  for (float s : {-1.0F, 1.0F}) {
    for (float d : {-1.0F, 1.0F}) {
      add_pier(parts, k_gatehouse.tower_offset() * s, k_z * d, k_width, height, true);
    }
  }
  return parts;
}

auto reinforcing_post(bool stone_wall) -> Parts {
  namespace Walk = Game::Systems::WallWalk;
  Parts parts("masonry_post");
  // Symmetric at corners and junctions. Keep the inner wall walk unobstructed.
  add_pier(parts,
           0,
           0,
           stone_wall ? 0.475F : 0.288F,
           Walk::k_crest_height - (stone_wall ? 0.22F : 0.56F),
           true);
  return parts;
}

auto ladder_braces() -> Parts {
  namespace Walk = Game::Systems::WallWalk;
  Parts parts("ladder_shoes");
  for (float side : {-1.0F, 1.0F}) {
    const float x = side * Walk::k_ladder_half_width;
    add_pier(parts, x, -Walk::k_ladder_run * 0.49F, 0.123F, 0.417F, false);
    const BuildingPartMaterial metal(parts, k_building_material_metal);
    parts.add_box({x, Walk::k_deck_height, Walk::k_ladder_run * 0.5F},
                  {0.083F, 0.082F, 0.083F},
                  k_gilt);
  }
  return parts;
}

struct Enclosure {
  float edge_x;
  float front_z;
  float back_z;
  float pier_width;
  float pier_height;
  bool fortified;
};

auto strengthen_perimeter(Enclosure e) -> Parts {
  Parts p("masonry_enclosure");
  for (float s : {-1.0F, 1.0F}) {
    for (float z : {e.front_z, e.back_z}) {
      add_pier(p, s * e.edge_x, z, e.pier_width, e.pier_height, e.fortified);
    }
    // Leave the central approach completely open to the passing garrison.
    if (e.fortified) {
      add_curtain(p,
                  s * e.edge_x,
                  (e.front_z + e.back_z) * 0.5F,
                  (e.front_z - e.back_z) * 0.5F,
                  e.pier_width * 0.4F,
                  e.pier_height * 0.39F,
                  false);
      add_curtain(p,
                  s * e.edge_x * 0.768F,
                  e.front_z,
                  e.edge_x * 0.232F,
                  e.pier_width * 0.4F,
                  e.pier_height * 0.51F,
                  true);
    }
  }
  return p;
}

auto farm_boundary() -> Parts {
  Parts p("farm_boundary");
  for (float s : {-1.0F, 1.0F}) {
    for (float z : {-0.94F, 0.94F}) {
      add_pier(p, s * 0.94F, z, 0.062F, 0.24F, false);
    }
    add_curtain(p, 0, s * 0.94F, 0.934F, 0.044F, 0.122F, true);
  }
  add_curtain(p, -0.94F, 0, 0.934F, 0.044F, 0.122F, false);
  // Farm workers enter from the right, between the two runs of masonry.
  add_curtain(p, 0.94F, -0.38F, 0.55F, 0.044F, 0.122F, false);
  add_curtain(p, 0.94F, 0.69F, 0.24F, 0.044F, 0.122F, false);
  return p;
}

// A small gilded standard by the entrance, sized in world units so that a
// farm and a house show the same insignia despite their different model scales.
auto upgrade_standard() -> Parts {
  Parts builder{"building_upgrade_standard"};
  builder.set_material(k_building_material_wood);
  builder.add_cylinder({0, 0, 0}, {0, 2.03F, 0}, .036F, Rome::k_cedar);
  add_finial(builder, {0, 2.02F, 0}, .20F, .073F);
  builder.set_material(k_building_material_metal);
  builder.add_box({0, 1.94F, 0}, {.42F, .036F, .04F}, k_gilt);
  for (float x : {-.26F, .26F}) {
    builder.add_box({x, 1.919F, .045F}, {.025F, .054F, .021F}, Rome::k_bronze);
  }
  add_hanging(builder, {0, 1.50F, .05F}, BuildingFacadePlane::XY, .34F, .41F);
  return builder;
}

// These names are shared with the static mesh pack. Resolve each set just once,
// outside the hot path of the catalog's locked lookup.
auto masonry(SpawnType type, UpgradeArchitecture style) -> const BuildingArchetypeSet* {
  switch (type) {
  case SpawnType::DefenseTower: {
    static const auto& roman = building_archetype_set("roman_upgrade_bastions");
    static const auto& punic = building_archetype_set("carthage_upgrade_bastions");
    return style.carthage ? &punic : &roman;
  }
  case SpawnType::WallSegment: {
    static const auto& stone = building_archetype_set("upgrade_stone_pier");
    static const auto& timber = building_archetype_set("upgrade_timber_pier");
    return style.stone_wall ? &stone : &timber;
  }
  case SpawnType::WallGate: {
    static const auto& stone = building_archetype_set("upgrade_stone_gate");
    static const auto& timber = building_archetype_set("upgrade_timber_gate");
    return style.stone_wall ? &stone : &timber;
  }
  case SpawnType::WallLadder: {
    static const auto& set = building_archetype_set("upgrade_ladder");
    return &set;
  }
  case SpawnType::Farm: {
    static const auto& set = building_archetype_set("upgrade_farm");
    return &set;
  }
  case SpawnType::Barracks: {
    static const auto& set = building_archetype_set("upgrade_barracks");
    return &set;
  }
  case SpawnType::Temple: {
    static const auto& set = building_archetype_set("upgrade_temple");
    return &set;
  }
  case SpawnType::Marketplace: {
    static const auto& set = building_archetype_set("upgrade_marketplace");
    return &set;
  }
  case SpawnType::ElephantStables: {
    static const auto& set = building_archetype_set("upgrade_elephant_stables");
    return &set;
  }
  case SpawnType::MercenaryCamp: {
    static const auto& set = building_archetype_set("upgrade_mercenary_camp");
    return &set;
  }
  case SpawnType::Fabrica: {
    static const auto& set = building_archetype_set("upgrade_fabrica");
    return &set;
  }
  case SpawnType::Castra: {
    static const auto& set = building_archetype_set("upgrade_castra");
    return &set;
  }
  default:
    return nullptr;
  }
}

auto standard_position(Game::Units::SpawnType type) -> QVector3D {
  switch (type) {
  case SpawnType::ElephantStables:
    return {-2.6F, 0, ElephantStables::k_front_z};
  case SpawnType::MercenaryCamp:
    return {-3.1F, 0, MercenaryCamp::k_front_z};
  case SpawnType::Castra:
    return {-2.4F, 0, RomanCastra::k_half + RomanCastra::k_rampart_half_width};
  case SpawnType::Fabrica:
    return {-2.6F, 0, RomanFabrica::k_front_z};
  case SpawnType::DefenseTower:
    return {-0.51F, 0, 1.335F};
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
  const auto add = [&](const std::string& name, Kinds kinds, auto describe) {
    out.push_back({name,
                   [name, describe](BuildingState) {
                     auto desc = describe();
                     desc.set_name(name);
                     return desc;
                   },
                   std::move(kinds)});
  };
  Kinds standard;
  const auto civic = [&](const std::string& type, Parts (*describe)()) {
    Kinds kinds;
    for (const auto* nation : {"roman", "carthage"}) {
      kinds.push_back(building_renderer_key(nation, type));
      if (type == "marketplace") {
        for (const auto* style : {"portico", "basilica", "dock"}) {
          kinds.push_back(building_renderer_key(nation, type + "_" + style));
        }
      }
    }
    standard.insert(standard.end(), kinds.begin(), kinds.end());
    add("upgrade_" + type, std::move(kinds), describe);
  };
  for (const std::string nation : {"roman", "carthage"}) {
    const bool punic = nation == "carthage";
    const Kinds homes{building_renderer_key(nation, "home"),
                      building_renderer_key(nation, "home_tenement")};
    const auto tower = building_renderer_key(nation, "defense_tower");
    standard.insert(standard.end(), homes.begin(), homes.end());
    standard.push_back(tower);
    add(nation + "_upgrade_rooms", homes, [punic] { return upper_storey(punic); });
    add(nation + "_upgrade_roof", homes, punic ? roof_terrace : tiled_roof);
    add(nation + "_upgrade_bastions", {tower}, [punic] {
      return tower_bastions(punic);
    });
  }
  Kinds ladders;
  for (bool stone : {false, true}) {
    Kinds segments;
    Kinds gates;
    const auto wall = [&](std::string_view slug) {
      for (const auto& variant : wall_renderer_variants()) {
        segments.push_back(building_renderer_key(slug, variant.first));
      }
      gates.push_back(building_renderer_key(slug, "wall_gate"));
      ladders.push_back(building_renderer_key(slug, "wall_ladder"));
    };
    wall(stone ? "roman_masonry" : "roman");
    wall(stone ? "carthage_masonry" : "carthage");
    if (stone) {
      wall("iberians");
    }
    add(stone ? "upgrade_stone_pier" : "upgrade_timber_pier",
        std::move(segments),
        [stone] { return reinforcing_post(stone); });
    add(stone ? "upgrade_stone_gate" : "upgrade_timber_gate",
        std::move(gates),
        [stone] { return gate_bastions(stone); });
  }
  add("upgrade_ladder", std::move(ladders), ladder_braces);
  civic("farm", farm_boundary);
  civic("barracks", [] {
    return strengthen_perimeter({1.645F, 1.473F, -1.594F, 0.225F, 2.15F, true});
  });
  civic("temple", [] {
    return strengthen_perimeter({2.424F, 1.973F, -1.973F, 0.275F, 2.34F, false});
  });
  civic("marketplace", [] {
    return strengthen_perimeter({1.242F, 1.231F, -1.237F, 0.14F, 1.33F, false});
  });
  civic("elephant_stables", [] {
    return strengthen_perimeter(
        {ElephantStables::k_half_x - 0.31F, 4.6F, -4.71F, 0.356F, 2.78F, false});
  });
  civic("mercenary_camp", [] {
    return strengthen_perimeter(
        {MercenaryCamp::k_half_x - 0.25F, 3.58F, -3.56F, 0.286F, 2.13F, true});
  });
  civic("fabrica", [] {
    return strengthen_perimeter(
        {RomanFabrica::k_half_x - 0.18F, 2.665F, -2.712F, 0.216F, 2.04F, false});
  });
  civic("castra", [] {
    return strengthen_perimeter({RomanCastra::k_half,
                                 RomanCastra::k_half,
                                 -RomanCastra::k_half,
                                 0.428F,
                                 2.95F,
                                 true});
  });
  add("upgrade_standard", std::move(standard), upgrade_standard);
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
  const std::array<QVector3D, 3> palette{team_color(unit.owner_id),
                                         punic ? Punic::k_sandstone_light
                                               : Rome::k_limestone,
                                         punic ? Punic::k_teal : Rome::k_blue_accent};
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
      roof_model.translate(0, rise.base + k_storey * rise.walls, rise.centre_z);
      roof_model.scale(rise.width, rise.roof, rise.depth);
      place(punic ? punic_roof : roman_roof, roof_model);
    }
  } else if (const auto* model = masonry(unit.spawn_type, style)) {
    auto world = ctx.model;
    const float growth = ease(progress, 0.0F, 0.668F);
    const float health_height = state == BuildingState::Damaged ? 0.84F : 1.0F;
    const float height =
        (unit.spawn_type == SpawnType::DefenseTower && punic) ? 0.87F : 1.0F;
    world.scale(1, growth * health_height * height, 1);
    place(*model, world);
  }

  if (unit.spawn_type == SpawnType::WallSegment ||
      unit.spawn_type == SpawnType::WallGate ||
      unit.spawn_type == SpawnType::WallLadder) {
    return;
  }
  const float unfurl = ease(progress, 0.55F, 0.91F);
  if (unfurl > 0.0F) {
    auto standard = ctx.model;
    standard.translate(standard_position(unit.spawn_type));
    for (int axis = 0; axis < 3; ++axis) {
      standard.setColumn(axis, standard.column(axis).normalized());
    }
    standard.scale(unfurl, unfurl, unfurl);
    static const auto& pennant = building_archetype_set("upgrade_standard");
    place(pennant, standard);
  }
}

void raise_home_anchors(const DrawContext& ctx,
                        UpgradeArchitecture style,
                        HomeSmokeAnchor& anchor) {
  const auto progress = Render::upgrade_progress(ctx.entity);
  const auto rise =
      home_rise(ctx, progress, resolve_building_state(ctx), style.tenement);
  const float eaves = rise.base + k_storey * rise.walls;
  const float chimney =
      eaves + rise.roof * (style.carthage ? k_punic_flue : k_roman_flue);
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
