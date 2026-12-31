#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <gtest/gtest.h>
#include <regex>
#include <string>

#include "render/entity/classical_column.h"
#include "render/frame/draw_commands.h"
#include "render/geom/mesh.h"
#include "render/geom/props/plant_mesh.h"
#include "tests/render/shader_source/shader_test_support.h"

namespace {

using TestSupport::Shaders::collapse_whitespace;
using TestSupport::Shaders::find_repo_root;
using TestSupport::Shaders::parse_glsl_float;
using TestSupport::Shaders::read_text;

auto parse_vec3(const std::string& source,
                const std::string& pattern) -> std::array<float, 3> {
  std::smatch match;
  const std::regex declaration(pattern);
  if (!std::regex_search(source, match, declaration)) {
    return {-1.0F, -1.0F, -1.0F};
  }
  return {parse_glsl_float(match[1].str()),
          parse_glsl_float(match[2].str()),
          parse_glsl_float(match[3].str())};
}

auto glsl_vec3_constant(const std::string& glsl,
                        const std::string& name) -> std::array<float, 3> {
  return parse_vec3(
      glsl,
      R"(const\s+vec3\s+)" + name +
          R"(\s*=\s*vec3\(\s*([0-9.]+)\s*,\s*([0-9.]+)\s*,\s*([0-9.]+)\s*\)\s*;)");
}

auto cpp_vec3_constant(const std::string& source,
                       const std::string& name) -> std::array<float, 3> {
  return parse_vec3(source,
                    R"(QVector3D\s+)" + name +
                        R"(\{\s*([0-9.]+)F\s*,\s*([0-9.]+)F\s*,\s*([0-9.]+)F\s*\})");
}

auto glsl_float_constant(const std::string& glsl, const std::string& name) -> float {
  std::smatch match;
  const std::regex declaration(R"(const\s+float\s+)" + name +
                               R"(\s*=\s*([0-9.]+)\s*;)");
  if (!std::regex_search(glsl, match, declaration)) {
    return -1.0F;
  }
  return parse_glsl_float(match[1].str());
}

auto cpp_float_constant(const std::string& source, const std::string& name) -> float {
  std::smatch match;
  const std::regex declaration(R"(float\s+)" + name + R"(\s*=\s*([0-9.]+)F\s*;)");
  if (!std::regex_search(source, match, declaration)) {
    return -1.0F;
  }
  return parse_glsl_float(match[1].str());
}

TEST(ShaderSource, TheWaterShaderHoldsEveryNeighbourItIsGiven) {
  const auto source = read_text(find_repo_root() / "assets" / "shaders" / "river.frag");
  const auto most =
      "[" + std::to_string(Render::GL::TerrainFeatureCmd::k_max_water_neighbors) + "]";
  EXPECT_NE(source.find("u_water_neighbor_segment" + most), std::string::npos);
  EXPECT_NE(source.find("u_water_neighbor_radius" + most), std::string::npos);
}

TEST(ShaderSource, RiversAndBasinsAreTheSameWater) {
  const auto shaders = find_repo_root() / "assets" / "shaders";
  const auto surface = read_text(shaders / "include" / "water_surface.glsl");
  EXPECT_NE(surface.find("vec3 water_surface_color("), std::string::npos);
  EXPECT_NE(surface.find("void water_waves("), std::string::npos);
  for (const auto& path :
       {shaders / "river.frag", shaders / "include" / "basin_water.glsl"}) {
    const auto source = read_text(path);
    EXPECT_NE(source.find("#include \"water_surface.glsl\""), std::string::npos)
        << path;
    EXPECT_NE(source.find("water_surface_color("), std::string::npos) << path;
    EXPECT_NE(source.find("water_waves("), std::string::npos) << path;
  }
  for (const auto* name : {"basic.frag", "basic_instanced.frag"}) {
    const auto source = read_text(shaders / name);
    EXPECT_NE(source.find("== k_material_water"), std::string::npos) << name;
    EXPECT_NE(source.find("basin_water("), std::string::npos) << name;
  }
}

TEST(ShaderSource, PlantShadersReadTheKindsOfLeafTheirMeshesWrite) {
  const auto source = read_text(find_repo_root() / "assets" / "shaders" / "include" /
                                "foliage_surface.glsl");
  ASSERT_FALSE(source.empty());
  using namespace Render::GL::BackendPipelines;
  EXPECT_FLOAT_EQ(glsl_float_constant(source, "k_leaf_dry"), k_dry);
  EXPECT_FLOAT_EQ(glsl_float_constant(source, "k_leaf_bloom"), k_bloom);

  const auto plant =
      read_text(find_repo_root() / "assets" / "shaders" / "plant_instanced.frag");
  EXPECT_FLOAT_EQ(glsl_float_constant(plant, "k_shrub"),
                  static_cast<float>(PlantKind::Shrub));
  EXPECT_FLOAT_EQ(glsl_float_constant(plant, "k_acanthus"),
                  static_cast<float>(PlantKind::Acanthus));
  EXPECT_FLOAT_EQ(glsl_float_constant(plant, "k_fern"),
                  static_cast<float>(PlantKind::Fern));
}

TEST(ShaderSource, MergedBuildingsDarkenTheirFootAndPartsDoNot) {
  const auto root = find_repo_root();
  const auto merged = read_text(root / "assets" / "shaders" / "building_merged.vert");
  const auto parts = read_text(root / "assets" / "shaders" / "basic_instanced.vert");
  const auto frag = read_text(root / "assets" / "shaders" / "basic_instanced.frag");
  ASSERT_FALSE(merged.empty());
  ASSERT_FALSE(parts.empty());
  ASSERT_FALSE(frag.empty());
  EXPECT_NE(merged.find("v_ground_height = a_instance_model_col1.w;"),
            std::string::npos)
      << "a merged building's instance origin is its ground contact";
  EXPECT_NE(parts.find("v_ground_height = k_no_ground_contact;"), std::string::npos)
      << "per-part instances have no ground origin and must not grow a dirty foot";
  EXPECT_NE(frag.find("flat in float v_ground_height;"), std::string::npos);
}

TEST(ShaderSource, UnscoutedGroundIsTheSameGroundGreyedOut) {
  const auto root = find_repo_root();
  const auto terrain = read_text(root / "assets" / "shaders" / "terrain_chunk.frag");
  ASSERT_FALSE(terrain.empty());

  const auto main_at = terrain.find("void main()");
  ASSERT_NE(main_at, std::string::npos);
  const auto facet_at = terrain.find("geom_normal()", main_at);
  ASSERT_NE(facet_at, std::string::npos);
  // The arena floor returns before that, but for the whole map at once: no fragment
  // there stands beside a stopped one.
  EXPECT_NE(collapse_whitespace(terrain).find(
                "apply_visibility_world_shading( mix(street, floor_color, "
                "floor_amount), visibility)"),
            std::string::npos)
      << "the arena floor follows the same rule of what has been scouted";
  const auto scouting_at = terrain.find("float scouting_step", main_at);
  ASSERT_NE(scouting_at, std::string::npos);
  const auto stop_at = terrain.find("return;", scouting_at);
  ASSERT_NE(stop_at, std::string::npos);
  const auto until_stop = terrain.substr(scouting_at, stop_at - scouting_at);
  EXPECT_NE(until_stop.find("unseen_surface_color(plain_ground())"), std::string::npos)
      << "unscouted land shows its own fields, woods and roads, greyed out";
  EXPECT_NE(until_stop.find("visibility.known + 2.0 * scouting_step <= "
                            "k_visibility_unseen_cutoff"),
            std::string::npos)
      << "a fragment may only stop where its whole neighbourhood is unscouted: "
         "derivatives next to a stopped one are undefined, and NaN normals once "
         "reached "
         "the bloom and spread into black squares";
  EXPECT_NE(collapse_whitespace(terrain).find("lit_color = scouted > 0.0 ? mix("),
            std::string::npos)
      << "a fragment beside a stopped one must drop its full painting, not blend it";
  EXPECT_EQ(terrain.find("geom_normal()", facet_at + 1), std::string::npos)
      << "the facet normal must be computed once, before any divergent branch";

  const auto helper_at = terrain.find("vec3 geom_normal()");
  ASSERT_NE(helper_at, std::string::npos);
  const auto helper =
      terrain.substr(helper_at, terrain.find('}', helper_at) - helper_at);
  EXPECT_EQ(helper.find("normalize(cross("), std::string::npos)
      << "a degenerate cross product must fall back instead of normalising to NaN";
}

TEST(ShaderSource, FallbackCurvatureIsNotTrustedForGullies) {
  const auto root = find_repo_root();
  const auto terrain = read_text(root / "assets" / "shaders" / "terrain_chunk.frag");
  ASSERT_FALSE(terrain.empty());
  EXPECT_NE(
      collapse_whitespace(terrain).find("curvature_from_normal_field(smooth_normal) * "
                                        "k_soi_normal_field_curvature_trust"),
      std::string::npos)
      << "screen-space curvature is constant per triangle on the coarse boundary "
         "mesh and shades every concave triangle as a dark streak";
}

TEST(ShaderSource, VegetationAndClothShareWorldSpaceGusts) {
  const auto shaders = find_repo_root() / "assets" / "shaders";
  for (const auto* name : {"banner.vert", "include/cloak_motion.glsl"}) {
    const auto source = read_text(shaders / name);
    EXPECT_NE(source.find("wind_gust("), std::string::npos) << name;
  }
  for (const auto* name : {"grass_instanced.vert",
                           "plant_instanced.vert",
                           "pine_instanced.vert",
                           "olive_instanced.vert",
                           "palm_instanced.vert"}) {
    const auto source = read_text(shaders / name);
    EXPECT_NE(source.find("wind_gust("), std::string::npos) << name;
    EXPECT_NE(source.find("surface_wind_direction()"), std::string::npos) << name;
  }
}

TEST(ShaderSource, TreeCrownsCarrySecondaryWindMotion) {
  const auto root = find_repo_root();
  const auto pine = read_text(root / "assets" / "shaders" / "pine_instanced.vert");
  const auto olive = read_text(root / "assets" / "shaders" / "olive_instanced.vert");
  ASSERT_FALSE(pine.empty());
  ASSERT_FALSE(olive.empty());
  const auto flat_pine = collapse_whitespace(pine);
  const auto flat_olive = collapse_whitespace(olive);

  EXPECT_NE(flat_pine.find("float branch_flutter ="), std::string::npos);
  EXPECT_NE(flat_pine.find("branch_flutter * branch_flex * gust"), std::string::npos);
  // Olive twigs and blades sample the same spatial wind field at their joints.
  EXPECT_NE(flat_olive.find("dot(model_pos.xz, vec2(8.2, 5.6))"), std::string::npos);
  EXPECT_NE(flat_olive.find("float ripple = sin(wind_time"), std::string::npos);
  EXPECT_NE(
      flat_olive.find("wind_offset += surface_wind_cross() * ripple * reach * gust"),
      std::string::npos);
  EXPECT_NE(flat_olive.find("local_pos.y += (ripple * reach * u_wind_strength"),
            std::string::npos);
  const auto palm = read_text(root / "assets" / "shaders" / "palm_instanced.vert");
  ASSERT_FALSE(palm.empty());
  const auto flat_palm = collapse_whitespace(palm);
  EXPECT_NE(flat_palm.find("float frond_flutter ="), std::string::npos);
  EXPECT_NE(flat_palm.find("frond_flutter * flutter_flex * gust"), std::string::npos);
}

TEST(ShaderSource, GrassTuftsCarryBladeDirectionAndClearBuiltGround) {
  const auto root = find_repo_root();
  const auto vert = read_text(root / "assets" / "shaders" / "grass_instanced.vert");
  ASSERT_FALSE(vert.empty());
  EXPECT_NE(vert.find("layout(location = 1) in vec4 a_uv;"), std::string::npos)
      << "the tuft mesh packs each blade's splay direction beside its uv";
  EXPECT_NE(vert.find("u_cover_tex"), std::string::npos)
      << "grass and flowers must give way to yards and wall feet";
  EXPECT_FLOAT_EQ(glsl_float_constant(vert, "k_kind_stride"), 4.0F)
      << "BiomeRenderer packs the flower kind into the sway strength with this stride";

  const auto frag = read_text(root / "assets" / "shaders" / "grass_instanced.frag");
  const auto shadow = frag.find("apply_directional_shadow(");
  const auto ultra = frag.find("#if SOI_ULTRA_EFFECTS");
  ASSERT_NE(shadow, std::string::npos);
  ASSERT_NE(ultra, std::string::npos);
  EXPECT_LT(shadow, ultra)
      << "a dense sward that ignores cast shadows glows inside every building shadow";
}

TEST(ShaderSource, ValleyFogStaysAThinPatchyBank) {
  const auto root = find_repo_root();
  const auto post = read_text(root / "assets" / "shaders" / "post_composite.frag");
  ASSERT_FALSE(post.empty());
  EXPECT_LE(glsl_float_constant(post, "k_ground_fog_max_opacity"), 0.16F)
      << "a quarter-opaque blanket over all low ground washed river maps teal";
  EXPECT_LE(glsl_float_constant(post, "k_ground_fog_gain"), 0.08F);
}

TEST(ShaderSource, WaterShadersReadTexCoordsFromTheMeshVertexLayout) {
  const auto root = find_repo_root();
  for (const char* name : {"river.vert", "riverbank.vert"}) {
    const auto source = read_text(root / "assets" / "shaders" / name);
    ASSERT_FALSE(source.empty()) << name;
    EXPECT_NE(source.find("layout(location = 2) in vec2 a_tex_coord;"),
              std::string::npos)
        << name << " must read tex_coord where Render::GL::Vertex puts it";
  }
}

TEST(ShaderSource, RiverbankCarriesBiomeMaterialsToTheWaterEdge) {
  const auto root = find_repo_root();
  const auto frag = read_text(root / "assets" / "shaders" / "riverbank.frag");
  ASSERT_FALSE(frag.empty());
  const auto flat = collapse_whitespace(frag);

  for (const auto* uniform : {"uniform vec3 u_grass_secondary;",
                              "uniform vec3 u_grass_dry;",
                              "uniform vec3 u_soil_color;",
                              "uniform vec3 u_rock_low;",
                              "uniform vec3 u_rock_high;",
                              "uniform vec3 u_snow_color;",
                              "uniform int u_ground_type;",
                              "uniform float u_moisture_level;",
                              "uniform float u_rock_exposure;",
                              "uniform float u_snow_coverage;"}) {
    EXPECT_NE(frag.find(uniform), std::string::npos);
  }

  EXPECT_NE(flat.find("float mud_weight = biome_forest * 0.70"), std::string::npos);
  EXPECT_NE(flat.find("float sand_weight = biome_forest * 0.12"), std::string::npos);
  EXPECT_NE(flat.find("float stone_weight = biome_forest * 0.18"), std::string::npos);
  EXPECT_NE(flat.find("float broken_transition ="), std::string::npos);
  EXPECT_NE(flat.find("max(core_alpha, max(broken_transition"), std::string::npos);
  EXPECT_NE(flat.find("mix(earth, map_ground"), std::string::npos);
  EXPECT_EQ(flat.find("if (shore_t > edge_limit)"), std::string::npos);
  EXPECT_EQ(flat.find("float ground_blend"), std::string::npos);
}

TEST(ShaderSource, TerrainGroundUsesCoherentBiomeMaterialPatches) {
  const auto root = find_repo_root();
  const auto frag = read_text(root / "assets" / "shaders" / "terrain_chunk.frag");
  ASSERT_FALSE(frag.empty());
  const auto flat = collapse_whitespace(frag);

  EXPECT_NE(flat.find("float meadow_field = (HAS_NOISE_ATLAS) ? baked_noise.a "
                      ": clamp("),
            std::string::npos);
  EXPECT_NE(flat.find("float thatch_field = (HAS_NOISE_ATLAS) ? "
                      "baked_noise_detail.r : clamp("),
            std::string::npos);
  EXPECT_NE(flat.find("float lush_patch = smoothstep("), std::string::npos);
  EXPECT_NE(flat.find("float drainage_field ="), std::string::npos);
  EXPECT_NE(flat.find("float exposure_field ="), std::string::npos);
  EXPECT_NE(flat.find("float material_patch ="), std::string::npos);
  EXPECT_NE(flat.find("float deposited_soil ="), std::string::npos);
  EXPECT_NE(flat.find("uniform int u_ground_type;"), std::string::npos);
  EXPECT_EQ(flat.find("u_terrain_type"), std::string::npos)
      << "a per-section landform uniform steps along grid squares at every hill rim";
  EXPECT_NE(flat.find("float mountain_surface = clamp(v_landform.y, 0.0, 1.0);"),
            std::string::npos);
  EXPECT_NE(flat.find("float mountain_face ="), std::string::npos);
  EXPECT_NE(flat.find("float snowline ="), std::string::npos);
  EXPECT_NE(flat.find("mountain_surface * altitude_snow"), std::string::npos);
  EXPECT_NE(flat.find("float soil_mix = bare_patch * 0.70;"), std::string::npos);
  EXPECT_NE(flat.find("float litter_patch = smoothstep("), std::string::npos);
  EXPECT_NE(flat.find("fertile_sward * biome_fertile"), std::string::npos);
  EXPECT_NE(
      flat.find(
          "uniform float u_tile_size, u_macro_noise_scale, u_detail_noise_scale;"),
      std::string::npos);
  EXPECT_NE(flat.find("float detail_scale = max(u_detail_noise_scale, 0.045);"),
            std::string::npos);
  EXPECT_NE(flat.find("u_soil_blend_height - soil_width"), std::string::npos);
  EXPECT_NE(flat.find("u_soil_roughness * 0.48"), std::string::npos);
  EXPECT_NE(flat.find("if (u_has_height_tex == 1)"), std::string::npos);
}

TEST(ShaderSource, TerrainReadsTheBakedNoiseAtlasWithAProceduralFallback) {
  const auto root = find_repo_root();
  const auto frag = read_text(root / "assets" / "shaders" / "terrain_chunk.frag");
  const auto bake = read_text(root / "assets" / "shaders" / "terrain_field_bake.frag");
  ASSERT_FALSE(frag.empty());
  ASSERT_FALSE(bake.empty());

  const auto flat = collapse_whitespace(frag);
  const auto flat_bake = collapse_whitespace(bake);

  for (const auto* uniform : {"uniform int u_has_noise_atlas;",
                              "uniform sampler2D u_noise_atlas;",
                              "uniform vec2 u_noise_atlas_world_size;"}) {
    EXPECT_NE(frag.find(uniform), std::string::npos);
  }

  EXPECT_NE(flat.find("#ifdef SOI_TERRAIN_BAKED #define HAS_NOISE_ATLAS true "
                      "#define HAS_MICRODETAIL true #else #define HAS_NOISE_ATLAS "
                      "(u_has_noise_atlas == 1) #define HAS_MICRODETAIL "
                      "(u_has_microdetail == 1) #endif"),
            std::string::npos);

  EXPECT_NE(flat.find("#include \"terrain_noise.glsl\""), std::string::npos);
  EXPECT_NE(flat_bake.find("#include \"terrain_noise.glsl\""), std::string::npos);

  EXPECT_NE(flat.find("baked_noise = texture(u_noise_atlas, atlas_uv);"),
            std::string::npos);

  for (const auto* field : {"float regional_field = (HAS_NOISE_ATLAS) ? "
                            "baked_noise.r : clamp(",
                            "float soil_field = (HAS_NOISE_ATLAS) ? "
                            "baked_noise.g : clamp(",
                            "float moisture_field = (HAS_NOISE_ATLAS) ? "
                            "baked_noise.b : clamp(",
                            "float meadow_field = (HAS_NOISE_ATLAS) ? "
                            "baked_noise.a : clamp("}) {
    EXPECT_NE(flat.find(field), std::string::npos);
  }
}

TEST(ShaderSource, AlpineSnowPatchesRenderAcrossTerrain) {
  const auto root = find_repo_root();
  const auto terrain = read_text(root / "assets" / "shaders" / "terrain_chunk.frag");
  ASSERT_FALSE(terrain.empty());

  const auto flat_terrain = collapse_whitespace(terrain);

  EXPECT_NE(
      flat_terrain.find("if (u_ground_type == k_alpine_mix && u_snow_coverage > 0.01)"),
      std::string::npos);
  EXPECT_NE(flat_terrain.find("alpine_snow_accumulation * alpine_snow_depth"),
            std::string::npos);
  EXPECT_NE(flat_terrain.find("0.60 - alpine_snow_shift, 0.74 - alpine_snow_shift"),
            std::string::npos)
      << "heavy snow cover must widen the patches, not only brighten them";
  EXPECT_NE(flat_terrain.find("mountain_surface * altitude_snow"), std::string::npos);
}

TEST(ShaderSource, TerrainGroundShadesFromInterpolatedNormals) {
  const auto root = find_repo_root();
  const auto frag = read_text(root / "assets" / "shaders" / "terrain_chunk.frag");
  ASSERT_FALSE(frag.empty());
  const auto flat = collapse_whitespace(frag);

  EXPECT_NE(flat.find("vec3 smooth_normal = normalize(v_normal);"), std::string::npos);
  EXPECT_NE(flat.find("mix(smooth_normal, facet_normal, facet_weight)"),
            std::string::npos);

  EXPECT_NE(flat.find("curvature_from_normal_field(smooth_normal)"), std::string::npos);

  EXPECT_NE(flat.find("float band_limit("), std::string::npos);
  EXPECT_NE(flat.find("relief_octave("), std::string::npos);
}

TEST(ShaderSource, TerrainGroundOccludesHollowsFromTheHeightField) {
  const auto root = find_repo_root();
  const auto frag = read_text(root / "assets" / "shaders" / "terrain_chunk.frag");
  ASSERT_FALSE(frag.empty());
  const auto flat = collapse_whitespace(frag);

  EXPECT_NE(flat.find("float terrain_sky_openness(vec2 uv, float center_height)"),
            std::string::npos);
  EXPECT_NE(flat.find("const float k_openness_radii[3]"), std::string::npos);
  EXPECT_NE(flat.find("inversesqrt(highest_tangent * highest_tangent + 1.0)"),
            std::string::npos);

  EXPECT_NE(flat.find("float sheltered_ground = smoothstep(0.35, 0.92, sky_openness);"),
            std::string::npos);
  EXPECT_NE(flat.find("float terrain_cavity = 1.0 - sheltered_ground;"),
            std::string::npos);
  EXPECT_NE(flat.find("ambient_occlusion *= mix(1.0, max(sheltered_ground, 0.38)"),
            std::string::npos);

  EXPECT_NE(flat.find("terrain_cavity * 0.20 - slope * 0.24"), std::string::npos);
  EXPECT_NE(flat.find("terrain_cavity * 0.14"), std::string::npos);
  EXPECT_NE(flat.find("wind_deposit *= 0.92 + terrain_cavity"), std::string::npos);
}

TEST(ShaderSource, TerrainGroundCarriesDetailAtTheBattleCameraScale) {
  const auto root = find_repo_root();
  const auto frag = read_text(root / "assets" / "shaders" / "terrain_chunk.frag");
  ASSERT_FALSE(frag.empty());
  const auto flat = collapse_whitespace(frag);

  EXPECT_NE(flat.find("const float k_mosaic_frequency = 0.24;"), std::string::npos);
  EXPECT_NE(flat.find("const float k_fleck_frequency = 1.15;"), std::string::npos);
  EXPECT_NE(flat.find("float mosaic_fade = band_limit(coord_footprint"),
            std::string::npos);
  EXPECT_NE(flat.find("float fleck_fade = band_limit(coord_footprint"),
            std::string::npos);
  EXPECT_NE(flat.find("mix(grass_color, u_grass_dry, mosaic_dry"), std::string::npos);
  EXPECT_NE(flat.find("mix(grass_color, deep_sward, mosaic_lush"), std::string::npos);
  EXPECT_NE(flat.find("soil_mix = max(soil_mix, ground_scuff"), std::string::npos);
}

TEST(ShaderSource, TerrainGroundErodesAlongTheFallLine) {
  const auto root = find_repo_root();
  const auto frag = read_text(root / "assets" / "shaders" / "terrain_chunk.frag");
  ASSERT_FALSE(frag.empty());
  const auto flat = collapse_whitespace(frag);

  EXPECT_NE(flat.find("vec2 flow_down = normal.xz;"), std::string::npos);
  EXPECT_NE(flat.find("vec2 flow_across = vec2(-flow_down.y, flow_down.x);"),
            std::string::npos);
  EXPECT_NE(flat.find("const float k_rill_elongation"), std::string::npos);
  EXPECT_NE(flat.find("float rill_incision ="), std::string::npos);
  EXPECT_NE(flat.find("soil_mix = max(soil_mix, rill_incision"), std::string::npos);
  EXPECT_NE(flat.find("relief_gradient += rill_gradient * rill_strength"),
            std::string::npos);

  EXPECT_NE(flat.find("float micro_rise = dot(relief_gradient, sun_ground_dir)"),
            std::string::npos);
  EXPECT_NE(flat.find("float micro_shadow = smoothstep(sun_tangent"),
            std::string::npos);
  EXPECT_NE(flat.find("ndl * direct_occlusion * 0.76"), std::string::npos);
}

TEST(ShaderSource, RoadsKeepPackedEarthSeparateFromPaving) {
  const auto root = find_repo_root();
  const auto frag = read_text(root / "assets" / "shaders" / "road.frag");
  ASSERT_FALSE(frag.empty());
  const auto flat = collapse_whitespace(frag);

  EXPECT_NE(flat.find("if (u_surface_kind == 2)"), std::string::npos);
  EXPECT_NE(flat.find("else if (u_surface_kind == 1)"), std::string::npos);
  EXPECT_NE(flat.find("vec3 aggregate_cells = worley_f("), std::string::npos);
  EXPECT_NE(flat.find("float rut_left ="), std::string::npos);
  EXPECT_NE(flat.find("vec4(lit_color, edge.cover)"), std::string::npos);
}

TEST(ShaderSource, BridgesShadeIntoTheFogInsteadOfPoppingIn) {
  const auto root = find_repo_root();
  const auto frag = read_text(root / "assets" / "shaders" / "bridge.frag");
  ASSERT_FALSE(frag.empty());
  const auto flat = collapse_whitespace(frag);

  EXPECT_NE(flat.find("#include \"fog_reveal.glsl\""), std::string::npos)
      << "bridge.frag must resolve the fog per fragment; a bridge spans further than "
         "one sight radius, so a whole-segment visibility test pops the span in at "
         "once";
  EXPECT_NE(flat.find("fog_reveal_sample(v_world_pos.xz)"), std::string::npos);
  EXPECT_NE(flat.find("fog_reveal_alpha(reveal_sample.x)"), std::string::npos);
  EXPECT_NE(flat.find("frag_color = vec4(lit_color, 1.0)"), std::string::npos)
      << "a bridge is a landmark, not a unit: unexplored ground darkens the deck "
         "rather than deleting it, so the crossing never appears out of nowhere";
  EXPECT_EQ(flat.find("discard"), std::string::npos)
      << "fading the deck out to alpha 0 leaves a hole where the river should have a "
         "crossing";
  EXPECT_NE(flat.find("fog_reveal_haze(lit_color, reveal_alpha)"), std::string::npos);
}

TEST(ShaderSource, FogRevealShadesWhateverStoneItStarted) {
  const auto root = find_repo_root();
  const auto glsl =
      read_text(root / "assets" / "shaders" / "include" / "fog_reveal.glsl");
  ASSERT_FALSE(glsl.empty());
  const auto flat = collapse_whitespace(glsl);

  EXPECT_NE(flat.find("k_fog_reveal_lift"), std::string::npos)
      << "the haze must lift as well as darken, or dark stone under the fog crushes "
         "to a hole in the map instead of reading as a shaded landmark";

  EXPECT_NE(flat.find("smoothstep(0.04, 0.94, reveal)"), std::string::npos)
      << "the fade must reach full brightness before the tile is completely clear, or "
         "a settled fog frontier leaves the far end permanently dimmed";
}

TEST(ShaderSource, UnexploredGroundShadesTheMapInsteadOfPaintingItBlue) {
  const auto root = find_repo_root();
  const auto glsl =
      read_text(root / "assets" / "shaders" / "include" / "visibility_mask.glsl");
  ASSERT_FALSE(glsl.empty());

  const auto shade = glsl_vec3_constant(glsl, "k_visibility_unseen_shade");
  const auto lift = glsl_vec3_constant(glsl, "k_visibility_unseen_lift");
  const float chroma = glsl_float_constant(glsl, "k_visibility_unseen_chroma");
  ASSERT_GE(shade[0], 0.0F);
  ASSERT_GE(lift[0], 0.0F);
  ASSERT_GE(chroma, 0.0F);

  const float darkest = *std::min_element(shade.begin(), shade.end());
  EXPECT_GE(darkest, 0.35F)
      << "unexplored ground is the map's own terrain dimmed, not a slab: crushing it "
         "below a third of its lit value hides the grass, rock and soil underneath";

  const float shade_spread = *std::max_element(shade.begin(), shade.end()) - darkest;
  EXPECT_LE(shade_spread, 0.05F)
      << "the dimming must be neutral; a cool-biased shade is what turned fogged "
         "ground into a blue floor";

  const float lift_spread = *std::max_element(lift.begin(), lift.end()) -
                            *std::min_element(lift.begin(), lift.end());
  EXPECT_LE(lift_spread, 0.01F)
      << "the black lift keeps dark stone off zero; a blue-heavy lift tints every "
         "unexplored tile instead";
  EXPECT_LE(*std::max_element(lift.begin(), lift.end()), 0.05F)
      << "a large lift washes the terrain out into flat haze";

  EXPECT_LE(chroma, 0.40F)
      << "land nobody has scouted is greyed out, so that it cannot be taken for land "
         "in sight";
  EXPECT_GE(chroma, 0.10F) << "a trace of colour still tells meadow from bare rock";
}

TEST(ShaderSource, LandscapeScatterDarkensIntoTheFogAtTheExploredEdge) {
  const auto root = find_repo_root();
  const auto mask =
      read_text(root / "assets" / "shaders" / "include" / "visibility_mask.glsl");
  ASSERT_FALSE(mask.empty());
  const auto flat_mask = collapse_whitespace(mask);
  const auto shading_begin = flat_mask.find("vec3 apply_visibility_world_shading(");
  ASSERT_NE(shading_begin, std::string::npos);
  const auto revealed_begin = flat_mask.find("vec3 apply_visibility_revealed(");
  ASSERT_NE(revealed_begin, std::string::npos);
  ASSERT_LT(shading_begin, revealed_begin);
  const auto world_shading =
      flat_mask.substr(shading_begin, revealed_begin - shading_begin);
  EXPECT_EQ(world_shading.find("discard"), std::string::npos)
      << "world shading darkens what the player has not explored; a discard there "
         "deletes the landscape and leaves the explored area floating on nothing";

  const std::array<const char*, 7> landscape = {
      "stone", "pine", "olive", "plant", "grass", "dead_tree", "iron_ore"};
  for (const auto* name : landscape) {
    const auto frag = read_text(root / "assets" / "shaders" /
                                (std::string(name) + "_instanced.frag"));
    ASSERT_FALSE(frag.empty()) << name;
    const auto flat = collapse_whitespace(frag);
    EXPECT_NE(flat.find("apply_visibility_world_shading(color, v_world_pos.xz)"),
              std::string::npos)
        << name
        << " is shaded by the visibility mask, so a tree standing on the explored edge "
           "darkens into the fog instead of being sliced in half";
    EXPECT_EQ(flat.find("apply_visibility_revealed("), std::string::npos) << name;
  }

  const std::array<const char*, 3> camp_dressing = {
      "tent", "supply_cart", "weapon_rack"};
  for (const auto* name : camp_dressing) {
    const auto frag = read_text(root / "assets" / "shaders" /
                                (std::string(name) + "_instanced.frag"));
    ASSERT_FALSE(frag.empty()) << name;
    const auto flat = collapse_whitespace(frag);
    EXPECT_NE(flat.find("apply_visibility_revealed(color, v_world_pos.xz)"),
              std::string::npos)
        << name
        << " is encampment dressing, which is activity: it stays hidden until the "
           "ground it stands on has been explored";
  }
}

TEST(ShaderSource, EveryUnexploredSurfaceUsesTheSameShading) {
  const auto root = find_repo_root();
  const auto mask =
      read_text(root / "assets" / "shaders" / "include" / "visibility_mask.glsl");
  const auto reveal =
      read_text(root / "assets" / "shaders" / "include" / "fog_reveal.glsl");
  const auto submitter = read_text(root / "render" / "frame" / "unseen_submitter.h");
  ASSERT_FALSE(mask.empty());
  ASSERT_FALSE(reveal.empty());
  ASSERT_FALSE(submitter.empty());

  const auto ground_shade = glsl_vec3_constant(mask, "k_visibility_unseen_shade");
  const auto ground_lift = glsl_vec3_constant(mask, "k_visibility_unseen_lift");
  const float ground_chroma = glsl_float_constant(mask, "k_visibility_unseen_chroma");

  EXPECT_EQ(glsl_vec3_constant(reveal, "k_fog_reveal_shade"), ground_shade)
      << "a bridge deck in the fog must dim exactly as far as the ground it crosses";
  EXPECT_EQ(glsl_vec3_constant(reveal, "k_fog_reveal_lift"), ground_lift);
  EXPECT_EQ(glsl_float_constant(reveal, "k_fog_reveal_chroma"), ground_chroma);

  EXPECT_EQ(cpp_vec3_constant(submitter, "k_unseen_shade"), ground_shade)
      << "meshes shaded on the CPU for unexplored ground must match the terrain "
         "shader, or a remembered building sits at a different brightness than the "
         "tile it stands on";
  EXPECT_EQ(cpp_vec3_constant(submitter, "k_unseen_lift"), ground_lift);
  EXPECT_EQ(cpp_float_constant(submitter, "k_unseen_chroma"), ground_chroma);
}

TEST(ShaderSource, OpaqueMergedBuildingsCompileWithoutTheGhostDiscard) {
  const auto root = find_repo_root();
  const auto frag = read_text(root / "assets" / "shaders" / "basic_instanced.frag");
  ASSERT_FALSE(frag.empty());
  const auto opaque_branch = frag.find("#ifdef SOI_OPAQUE_ONLY");
  ASSERT_NE(opaque_branch, std::string::npos);
  const auto ghost_branch = frag.find("#else", opaque_branch);
  const auto branch_end = frag.find("#endif", opaque_branch);
  ASSERT_NE(ghost_branch, std::string::npos);
  ASSERT_NE(branch_end, std::string::npos);
  const auto discard = frag.find("discard");
  ASSERT_NE(discard, std::string::npos);
  EXPECT_GT(discard, ghost_branch);
  EXPECT_LT(discard, branch_end)
      << "a discard anywhere in the opaque building program turns off early depth "
         "testing for every building pixel; only the ghost variant may dither";
  EXPECT_EQ(frag.find("discard", discard + 1), std::string::npos);
}

TEST(ShaderSource, ColumnFramesKeepTheLastFacetOnOneTurn) {
  const auto check = [](const Render::GL::Mesh& mesh, float offset) {
    const auto& vertices = mesh.get_vertices();
    for (const auto& vertex : vertices) {
      EXPECT_NEAR(vertex.tex_coord[1] - offset, vertex.position[1] + 0.5F, 0.00001F);
    }
    const auto& indices = mesh.get_indices();
    for (std::size_t i = 0; i < indices.size(); i += 3) {
      const auto& a = vertices[indices[i]];
      const auto& b = vertices[indices[i + 1]];
      const auto& c = vertices[indices[i + 2]];
      if (std::abs(a.normal[1]) == 1.0F) {
        continue; // flat cap
      }
      const auto [low, high] =
          std::minmax({a.tex_coord[0], b.tex_coord[0], c.tex_coord[0]});
      EXPECT_LE(high - low, 1.0F / 12.0F + 0.00001F);
    }
  };
  check(*Render::GL::Column::shaft(), Render::GL::Column::k_shaft_v);
  check(*Render::GL::Column::echinus(), Render::GL::Column::k_moulding_v);
}

TEST(ShaderSource, ShadedBuildingWallsTakeTheStreetBounce) {
  const auto root = find_repo_root();
  const auto frag = read_text(root / "assets" / "shaders" / "basic_instanced.frag");
  ASSERT_FALSE(frag.empty());
  const auto shadow = frag.find("directional_shadow_amount(");
  const auto bounce = frag.find("environment_sun_bounce()");
  ASSERT_NE(shadow, std::string::npos);
  ASSERT_NE(bounce, std::string::npos)
      << "a wall the sun does not reach is lit by the sunlit street; with only "
         "the sky and the cool shadow tint, shaded plaster turns slate blue";
  EXPECT_LT(shadow, bounce) << "the fill follows the shadow it fills";
  EXPECT_GT(glsl_float_constant(frag, "k_street_bounce_gain"), 0.0F);

  const auto shadows =
      read_text(root / "assets" / "shaders" / "include" / "directional_shadows.glsl");
  EXPECT_NE(shadows.find("float directional_shadow_amount("), std::string::npos);
}

TEST(ShaderSource, MergedBuildingsReadFourPaletteSlots) {
  const auto root = find_repo_root();
  const auto vert = read_text(root / "assets" / "shaders" / "building_merged.vert");
  ASSERT_FALSE(vert.empty());

  EXPECT_NE(vert.find("layout(location = 8) in vec4 a_instance_state;"),
            std::string::npos);
  EXPECT_NE(vert.find("layout(location = 9) in vec4 a_instance_palette2;"),
            std::string::npos);
  EXPECT_NE(vert.find("layout(location = 10) in vec4 a_instance_palette3;"),
            std::string::npos);
  EXPECT_NE(vert.find("layout(location = 11) in vec3 a_part_color;"),
            std::string::npos);
  EXPECT_NE(vert.find("layout(location = 12) in vec4 a_part_material;"),
            std::string::npos);
}

TEST(ShaderSource, CrowdedBuildingGroundBecomesTownEarth) {
  const auto root = find_repo_root();
  const auto terrain = read_text(root / "assets" / "shaders" / "terrain_chunk.frag");
  ASSERT_FALSE(terrain.empty());
  EXPECT_NE(
      terrain.find("float town_ground = clamp(ground_ecology.g - 2.0, 0.0, 1.0);"),
      std::string::npos)
      << "TerrainRenderer::stamp_building_ground encodes town density above the "
         "yard range of the cover mask's green channel";
  EXPECT_GT(glsl_float_constant(terrain, "k_soi_town_ground_amount"), 0.8F);
}

// docs/RENDERING_ARCHITECTURE.md: ground follows use, paving has joints that
// read near and go uniform far, and nothing on the ground shimmers in motion.
TEST(ShaderSource, DenseTownGroundIsPavedAndTheJointsFadeWithDistance) {
  const auto root = find_repo_root();
  const auto terrain = read_text(root / "assets" / "shaders" / "terrain_chunk.frag");
  ASSERT_FALSE(terrain.empty());

  const auto block_start = terrain.find("if (town_ground > 0.002) {");
  const auto block_end = terrain.find("if (wall_foot > 0.002) {");
  ASSERT_NE(block_start, std::string::npos);
  ASSERT_NE(block_end, std::string::npos);
  ASSERT_LT(block_start, block_end);
  const auto town = terrain.substr(block_start, block_end - block_start);

  EXPECT_NE(town.find("float paved = smoothstep("), std::string::npos)
      << "paving follows the town density the cover mask carries";
  EXPECT_NE(town.find("float paving = paved * (1.0 - drift"), std::string::npos)
      << "dust lies over the stones in drifts, so a quarter is not one sheet";

  const auto cells = town.find("soi_paving_cells(");
  const auto resolved = town.find("float resolved = 1.0 - smoothstep(");
  const auto guard = town.find("if (resolved > 0.002) {");
  ASSERT_NE(cells, std::string::npos);
  ASSERT_NE(resolved, std::string::npos);
  ASSERT_NE(guard, std::string::npos);
  EXPECT_LT(resolved, guard);
  EXPECT_LT(guard, cells)
      << "stones the pixel cannot resolve are not sampled: they would shimmer";
  const auto detail = town.rfind("#if SOI_SURFACE_DETAIL", cells);
  ASSERT_NE(detail, std::string::npos);
  EXPECT_GT(town.find("#endif", detail), cells)
      << "the cell lookup stays behind the surface-detail switch";
  EXPECT_NE(town.find("float stone_mask = 0.84;"), std::string::npos)
      << "far away, and with surface detail off, paving is its average tone";

  auto luma = [](const std::array<float, 3>& c) {
    return 0.2126F * c[0] + 0.7152F * c[1] + 0.0722F * c[2];
  };
  const float earth = luma(glsl_vec3_constant(terrain, "k_soi_town_earth"));
  EXPECT_GE(earth, 0.30F);
  EXPECT_LE(earth, 0.45F);
  const float stone = luma(glsl_vec3_constant(terrain, "k_soi_paving_stone"));
  const float dry_stone = luma(glsl_vec3_constant(terrain, "k_soi_paving_stone_dry"));
  EXPECT_GE(stone, 0.40F);
  EXPECT_LE(dry_stone, 0.60F);
  EXPECT_GT(dry_stone, stone) << "Punic limestone is paler than Roman tufa";
  EXPECT_GT(stone, earth) << "stone reads lighter than the earth in its joints";
}

TEST(ShaderSource, BatchingPropsKeepsTheirSingleDrawLighting) {
  const auto render = find_repo_root() / "render";
  const auto cache = collapse_whitespace(read_text(render / "gl" / "shader_cache.h"));
  const auto bindings =
      collapse_whitespace(read_text(render / "backend" / "shader_uniform_cache.cpp"));
  EXPECT_NE(cache.find(R"(load(QStringLiteral("basic"), basic_vert, basic_frag))"),
            std::string::npos);
  const auto start = cache.find(R"(load(QStringLiteral("basic_instanced"),)");
  ASSERT_NE(start, std::string::npos);
  const auto end = cache.find(';', start);
  ASSERT_NE(end, std::string::npos);
  const auto instanced = cache.substr(start, end - start);
  EXPECT_NE(instanced.find("basic_inst_vert, basic_frag,"), std::string::npos)
      << "a nearby prop entering view must not give another prop window glow";
  EXPECT_NE(instanced.find("#define SOI_PER_INSTANCE 1"), std::string::npos);
  EXPECT_NE(bindings.find("basic.instanced_blend_variant = basic.instanced_variant;"),
            std::string::npos);
}

} // namespace
