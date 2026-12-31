#include <QByteArray>
#include <QMatrix4x4>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QOpenGLFunctions>
#include <QOpenGLFunctions_3_3_Core>
#include <QSurfaceFormat>
#include <QVector2D>
#include <QVector3D>
#include <QVector4D>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <locale>
#include <map>
#include <ranges>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

#include "render/backend/creature_frame.h"
#include "render/backend/directional_shadow_block.h"
#include "render/backend/frame_data.h"
#include "render/creature/humanoid/asset/humanoid_face_mesh.h"
#include "render/entity/classical_column.h"
#include "render/equipment/armor/cloak_renderer.h"
#include "render/frame/draw_commands.h"
#include "render/frame/local_lighting.h"
#include "render/frame/portrait_lens.h"
#include "render/geom/packed_pose.h"
#include "render/geom/props/plant_mesh.h"
#include "render/gl/shader.h"
#include "render/gl/ubo_bindings.h"
#include "scene/environment_lighting.h"

namespace {

auto find_repo_root() -> std::filesystem::path {
  auto has_repo_markers = [](const std::filesystem::path& path) {
    return std::filesystem::exists(path / "CMakeLists.txt") &&
           std::filesystem::exists(path / "assets" / "shaders" / "combat_dust.frag") &&
           std::filesystem::exists(path / "render" / "backend" /
                                   "combat_dust_pipeline.cpp");
  };

  auto path = std::filesystem::path(__FILE__).parent_path();
  while (!path.empty()) {
    if (has_repo_markers(path)) {
      return path;
    }
    const auto parent = path.parent_path();
    if (parent == path) {
      break;
    }
    path = parent;
  }
  return std::filesystem::current_path();
}

auto read_text(const std::filesystem::path& path) -> std::string {
  std::ifstream input(path);
  if (!input.is_open()) {
    return {};
  }
  std::ostringstream buffer;
  buffer << input.rdbuf();
  return buffer.str();
}

auto inline_shader_includes(const std::filesystem::path& shader_dir,
                            const std::string& source,
                            std::vector<std::string>& already_included) -> std::string {
  std::istringstream input(source);
  std::string line;
  std::string resolved;
  while (std::getline(input, line)) {
    const auto include_at = line.find("#include \"");
    if (include_at != std::string::npos) {
      const auto start = line.find('"', include_at);
      const auto end = line.find('"', start + 1);
      if (start != std::string::npos && end != std::string::npos) {
        const std::string included = line.substr(start + 1, end - start - 1);
        if (std::find(already_included.begin(), already_included.end(), included) !=
            already_included.end()) {
          continue;
        }
        already_included.push_back(included);
        resolved += inline_shader_includes(
            shader_dir, read_text(shader_dir / "include" / included), already_included);
        resolved += '\n';
        continue;
      }
    }
    resolved += line;
    resolved += '\n';
  }
  return resolved;
}

auto read_shader_with_includes(const std::filesystem::path& repo_root,
                               const std::string& name) -> std::string {
  const auto shader_dir = repo_root / "assets" / "shaders";
  std::vector<std::string> already_included;
  return inline_shader_includes(
      shader_dir, read_text(shader_dir / name), already_included);
}

auto collapse_whitespace(const std::string& text) -> std::string {
  std::string collapsed;
  collapsed.reserve(text.size());
  bool in_space = false;
  for (const char character : text) {
    if (std::isspace(static_cast<unsigned char>(character)) != 0) {
      in_space = true;
      continue;
    }
    if (in_space && !collapsed.empty()) {
      collapsed.push_back(' ');
    }
    in_space = false;
    collapsed.push_back(character);
  }
  return collapsed;
}

auto parse_glsl_float(const std::string& text) -> float {
  std::istringstream stream(text);
  stream.imbue(std::locale::classic());
  float value = 0.0F;
  stream >> value;
  return value;
}

void expect_literal_smoothstep_edges_are_ordered(const std::string& shader_source,
                                                 const char* shader_name) {
  const std::regex literal_call(
      R"(\bsmoothstep\s*\(\s*(-?[0-9]+(?:\.[0-9]+)?)\s*,\s*(-?[0-9]+(?:\.[0-9]+)?)\s*,)");
  for (auto it = std::sregex_iterator(
           shader_source.begin(), shader_source.end(), literal_call);
       it != std::sregex_iterator();
       ++it) {
    const float edge0 = parse_glsl_float((*it)[1].str());
    const float edge1 = parse_glsl_float((*it)[2].str());
    EXPECT_LT(edge0, edge1) << shader_name
                            << " contains reversed smoothstep edges: " << it->str();
  }
}

struct Std140Block {
  std::vector<std::string> member_names;
  std::size_t float_count = 0;
};

auto parse_std140_block(const std::string& glsl,
                        const std::string& block_name,
                        const std::map<std::string, std::size_t>& array_extents)
    -> Std140Block {
  Std140Block parsed;
  const std::regex block(R"(layout\(std140\)\s+uniform\s+)" + block_name +
                         R"(\s*\{([^}]*)\})");
  std::smatch match;
  if (!std::regex_search(glsl, match, block)) {
    return parsed;
  }
  const std::string body = match[1].str();

  const std::regex member(
      R"((mat4|uvec4|vec4|vec3|vec2|float|int)\s+([A-Za-z_][A-Za-z0-9_]*)\s*(?:\[\s*([A-Za-z0-9_]+)\s*\])?\s*;)");
  for (auto it = std::sregex_iterator(body.begin(), body.end(), member);
       it != std::sregex_iterator();
       ++it) {
    const std::string type = (*it)[1].str();
    parsed.member_names.push_back((*it)[2].str());

    std::size_t elements = 1;
    if ((*it)[3].matched) {
      const std::string extent = (*it)[3].str();
      const auto named = array_extents.find(extent);
      elements = named != array_extents.end()
                     ? named->second
                     : static_cast<std::size_t>(std::stoul(extent));
    }

    const std::size_t slots_per_element = type == "mat4" ? 4U : 1U;
    parsed.float_count += elements * slots_per_element * 4U;
  }
  return parsed;
}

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

auto glsl_int_constant(const std::string& glsl, const std::string& name) -> int {
  std::smatch match;
  const std::regex declaration(R"(const\s+int\s+)" + name + R"(\s*=\s*([0-9]+)\s*;)");
  if (!std::regex_search(glsl, match, declaration)) {
    return -1;
  }
  return std::stoi(match[1].str());
}

} // namespace

TEST(ShaderSource, CombatDustAvoidsUndefinedSmoothstepEdges) {
  const auto root = find_repo_root();
  const auto vert = read_text(root / "assets" / "shaders" / "combat_dust.vert");
  const auto frag = read_text(root / "assets" / "shaders" / "combat_dust.frag");
  ASSERT_FALSE(vert.empty());
  ASSERT_FALSE(frag.empty());

  expect_literal_smoothstep_edges_are_ordered(vert, "combat_dust.vert");
  expect_literal_smoothstep_edges_are_ordered(frag, "combat_dust.frag");

  EXPECT_NE(vert.find("float inv_smoothstep("), std::string::npos);
  EXPECT_NE(frag.find("float inv_smoothstep("), std::string::npos);
}

TEST(ShaderSource, SmoothstepLiteralEdgesAreOrderedAcrossAllShaders) {
  const auto shaders = find_repo_root() / "assets" / "shaders";
  ASSERT_TRUE(std::filesystem::is_directory(shaders));
  for (const auto& entry : std::filesystem::recursive_directory_iterator(shaders)) {
    if (!entry.is_regular_file()) {
      continue;
    }
    const auto name = entry.path().filename().string();
    const auto source = read_text(entry.path());
    ASSERT_FALSE(source.empty()) << name;
    expect_literal_smoothstep_edges_are_ordered(source, name.c_str());
  }
}

TEST(ShaderSource, ACreatureReadsOnlyTheColoursItHas) {
  const auto shaders = find_repo_root() / "assets" / "shaders";
  const auto vert = read_text(shaders / "creature.vert");
  const auto frag = read_text(shaders / "creature.frag");
  ASSERT_FALSE(vert.empty());
  ASSERT_FALSE(frag.empty());

  EXPECT_NE(vert.find("role > 0 && role <= v_role_color_count"), std::string::npos);
  EXPECT_NE(vert.find("flat out int v_role_color_count;"), std::string::npos);
  EXPECT_NE(frag.find("flat in int v_role_color_count;"), std::string::npos);
}

TEST(ShaderSource, TheShadersReadTheCreatureBufferAsItIsWritten) {
  const auto shaders = find_repo_root() / "assets" / "shaders";
  const auto data = read_text(shaders / "include" / "creature_data.glsl");
  EXPECT_NE(data.find("const int k_bone_texels = " +
                      std::to_string(Render::GL::k_bone_texels) + ";"),
            std::string::npos);
  EXPECT_NE(data.find("const int k_baked_bones_per_row = " +
                      std::to_string(Render::GL::k_baked_bones_per_row) + ";"),
            std::string::npos);
  EXPECT_NE(data.find("const float k_longest_move = " +
                      std::to_string(static_cast<int>(Render::GL::k_longest_move)) +
                      ".0;"),
            std::string::npos);
}

TEST(ShaderSource, ACreaturesLidClosureReachesItsFace) {
  const auto shaders = find_repo_root() / "assets" / "shaders";
  const auto vert = read_text(shaders / "creature.vert");
  const auto frag = read_text(shaders / "creature.frag");
  EXPECT_NE(vert.find("v_eyelid_closure = traits.w;"), std::string::npos);
  EXPECT_NE(frag.find("v_tex, v_eyelid_closure, v_mouth_gap)"), std::string::npos);
}

TEST(ShaderSource, ASpokenWordOpensTheLipsByTheGapThatIsPaintedAsHisMouth) {
  const auto shaders = find_repo_root() / "assets" / "shaders";
  const auto vert = read_text(shaders / "creature.vert");
  const auto motion = read_text(shaders / "include" / "character_motion.glsl");
  const auto shading = read_text(shaders / "include" / "character_shading.glsl");
  EXPECT_NE(vert.find("v_mouth_gap = spoken_gap(traits.z);"), std::string::npos);
  EXPECT_NE(motion.find("float gap = spoken_gap(motion);"), std::string::npos);

  const auto lips = Render::Humanoid::humanoid_face_layout().mouth_extent.y();
  const std::string name = "const float k_lip_height = ";
  const auto at = shading.find(name);
  ASSERT_NE(at, std::string::npos);
  EXPECT_NEAR(std::stof(shading.substr(at + name.size())), lips, 1.0e-5F)
      << "the shader tells the inside of the mouth from the lower lip by its height";
}

TEST(ShaderSource, CharacterMotionIsSharedAcrossClothShadowsAndPaintedUnits) {
  const auto shaders = find_repo_root() / "assets" / "shaders";
  const auto body = read_text(shaders / "creature.vert");
  EXPECT_NE(body.find("character_motion.glsl"), std::string::npos);
  EXPECT_NE(body.find("character_position("), std::string::npos);

  const auto paint = read_text(shaders / "creature.frag");
  EXPECT_LT(paint.find("shade_skeleton("), paint.find("if (color_role > 0"));
  EXPECT_NE(paint.find("finish_close_surface("), std::string::npos);

  const auto shadow = read_text(shaders / "creature_shadow.vert");
  EXPECT_NE(
      shadow.find("cloak_position(a_position, a_tex, matrix_origin(world).xz, motion)"),
      std::string::npos)
      << "a cloak and its shadow must swing together";
}

TEST(ShaderSource, HealerAuraKeepsTheUnitReadable) {
  const auto root = find_repo_root();
  const auto frag = read_text(root / "assets" / "shaders" / "healing_aura.frag");
  ASSERT_FALSE(frag.empty());
  const auto flat = collapse_whitespace(frag);

  EXPECT_NE(flat.find("float perimeter_mask = smoothstep(0.56, 0.94"),
            std::string::npos);
  EXPECT_NE(flat.find("clamp(aura_alpha, 0.0, 0.12)"), std::string::npos);
  EXPECT_NE(flat.find("veil * (0.018 + filament * 0.082) * u_intensity"),
            std::string::npos);
  EXPECT_EQ(flat.find("shell_fade * u_intensity * 0.7"), std::string::npos);
  EXPECT_EQ(flat.find("clamp(alpha, 0.0, 0.85)"), std::string::npos);
}

TEST(ShaderSource, RiggedCharactersUseSceneLightingAndCameraAwareReadability) {
  const auto root = find_repo_root();
  const auto source = read_shader_with_includes(root, "creature.frag");
  ASSERT_FALSE(source.empty());

  EXPECT_NE(source.find("layout(std140) uniform EnvironmentLighting"),
            std::string::npos);
  EXPECT_NE(source.find("uniform vec3 u_camera_position;"), std::string::npos);
  EXPECT_NE(source.find("shade_readable_character"), std::string::npos);
  EXPECT_NE(source.find("environment_primary_direction()"), std::string::npos);
  EXPECT_NE(source.find("environment_ambient_intensity()"), std::string::npos);
  EXPECT_NE(source.find("float readable_ambient = max(scene_ambient, 0.29);"),
            std::string::npos);
  EXPECT_NE(source.find("k_readable_shadow_floor"), std::string::npos);
  EXPECT_NE(source.find("float rim = pow("), std::string::npos);

  EXPECT_NE(source.find("color_role == k_humanoid_role_metal"), std::string::npos);
  EXPECT_NE(source.find("color_role == k_humanoid_role_leather"), std::string::npos);
  EXPECT_NE(source.find("color_role == k_humanoid_role_skin"), std::string::npos);
  EXPECT_EQ(source.find("normalize(vec3(0.65, 0.50, 0.40))"), std::string::npos);
}

TEST(ShaderSource, EveryWorldLightingVariantUsesSharedEnvironmentBlock) {
  const auto root = find_repo_root();
  const std::vector<std::string> shaders{
      "basic.frag",
      "basic_instanced.frag",
      "creature.frag",
      "catapult.frag",
      "catapult_instanced.frag",
      "terrain_chunk.frag",
      "grass_instanced.vert",
      "stone_instanced.frag",
      "plant_instanced.frag",
      "pine_instanced.frag",
      "olive_instanced.frag",
      "palm_instanced.frag",
      "tent_instanced.frag",
      "supply_cart_instanced.frag",
      "weapon_rack_instanced.frag",
      "ruins_instanced.frag",
      "dead_tree_instanced.frag",
      "iron_ore_instanced.frag",
      "magic_shrine_instanced.frag",
      "cursed_gold_vein_instanced.frag",
      "statue_instanced.frag",
      "primitive_instanced.frag",
      "cylinder_instanced.frag",
      "banner.frag",
      "bridge.frag",
      "road.frag",
      "river.frag",
      "riverbank.frag",
  };

  for (const auto& name : shaders) {
    const auto source = read_text(root / "assets" / "shaders" / name);
    ASSERT_FALSE(source.empty()) << name;
    EXPECT_NE(source.find("#include \"environment_lighting.glsl\""), std::string::npos)
        << name;
  }

  const auto common =
      read_text(root / "assets" / "shaders" / "include" / "environment_lighting.glsl");
  ASSERT_FALSE(common.empty());
  EXPECT_NE(common.find("layout(std140) uniform EnvironmentLighting"),
            std::string::npos);
  for (const auto* field : {"u_env_primary_direction_intensity",
                            "u_env_primary_color_ambient_intensity",
                            "u_env_sky_color_exposure",
                            "u_env_ground_bounce_color_fog_density",
                            "u_env_fog_color_cloud_cover",
                            "u_env_shadow_tint_strength",
                            "u_env_shadow_softness_wetness",
                            "u_env_surface_wind"}) {
    EXPECT_NE(common.find(field), std::string::npos) << field;
  }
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

TEST(ShaderSource, EveryFireIsTheSameFire) {
  const auto shaders = find_repo_root() / "assets" / "shaders";
  const auto surface = read_text(shaders / "include" / "fire_surface.glsl");
  EXPECT_NE(surface.find("float fire_soul(vec3 color)"), std::string::npos)
      << "an effect tells soul fire from common fire by its color";
  for (const auto* name : {"combat_dust.frag", "firecamp.frag"}) {
    const auto source = read_text(shaders / name);
    EXPECT_NE(source.find("#include \"fire_surface.glsl\""), std::string::npos) << name;
    EXPECT_NE(source.find("fire_tongue("), std::string::npos) << name;
    EXPECT_NE(source.find("fire_ramp("), std::string::npos) << name;
  }
}

TEST(ShaderSource, WorldShadersLeaveGradingToThePostProcessPass) {
  const auto root = find_repo_root();
  const std::vector<std::string> shaders{
      "basic.frag",
      "basic_instanced.frag",
      "creature.frag",
      "terrain_chunk.frag",
      "stone_instanced.frag",
      "pine_instanced.frag",
      "olive_instanced.frag",
      "palm_instanced.frag",
      "road.frag",
      "river.frag",
      "riverbank.frag",
      "bridge.frag",
  };

  for (const auto& name : shaders) {
    const auto source = read_text(root / "assets" / "shaders" / name);
    ASSERT_FALSE(source.empty()) << name;
    EXPECT_EQ(source.find("soi_finalize("), std::string::npos)
        << name << " must write linear radiance; the post pass owns the tone curve";
  }

  const auto grade =
      read_text(root / "assets" / "shaders" / "include" / "tonemap.glsl");
  ASSERT_FALSE(grade.empty());
  EXPECT_NE(grade.find("vec3 soi_tonemap(vec3 linear_color)"), std::string::npos);
  EXPECT_NE(grade.find("vec3 soi_grade(vec3 mapped_color)"), std::string::npos);
  EXPECT_NE(grade.find("vec3 soi_finalize(vec3 linear_color)"), std::string::npos);
  EXPECT_NE(grade.find("k_soi_grade_shadow_lift"), std::string::npos);

  const auto composite = read_text(root / "assets" / "shaders" / "post_composite.frag");
  ASSERT_FALSE(composite.empty());
  EXPECT_NE(composite.find("#include \"tonemap.glsl\""), std::string::npos);
  EXPECT_NE(composite.find("soi_finalize(combined)"), std::string::npos);
  EXPECT_NE(grade.find("vec3 soi_display_encode(vec3 graded_color)"),
            std::string::npos);
  EXPECT_LT(composite.find("soi_time_of_day_grade(graded, night, dusk)"),
            composite.find("soi_display_encode(graded)"))
      << "the display encode runs last, after every grade that reads luma bands";
  EXPECT_NE(composite.find("u_bloom"), std::string::npos);
  EXPECT_NE(composite.find("u_vignette_strength"), std::string::npos);

  const auto fxaa = read_text(root / "assets" / "shaders" / "post_fxaa.frag");
  ASSERT_FALSE(fxaa.empty());
  EXPECT_NE(fxaa.find("u_inverse_resolution"), std::string::npos);
}

TEST(PortraitLens, LeavesWideTacticalAndOrthographicViewsSharp) {
  EXPECT_FLOAT_EQ(Render::portrait_aperture(1.6F, 4.2F, false), 0.0F);
  EXPECT_FLOAT_EQ(Render::portrait_aperture(1.6F, 2.414F, true), 0.0F);
  EXPECT_FLOAT_EQ(Render::portrait_aperture(22.0F, 9.0F, true), 0.0F);
  EXPECT_FLOAT_EQ(Render::portrait_aperture(0.0F, 4.2F, true), 0.0F);
}

TEST(PortraitLens, OpensForCloseSubjectsAndFallsOffWithDistance) {
  float const close = Render::portrait_aperture(1.6F, 4.2F, true);
  float const middle = Render::portrait_aperture(4.5F, 4.2F, true);
  EXPECT_FLOAT_EQ(close, 1.0F);
  EXPECT_LT(middle, close);
  EXPECT_GT(middle, 0.0F);
  EXPECT_GT(middle, Render::portrait_aperture(6.5F, 4.2F, true));
}

TEST(ShaderSource, OcclusionFollowsTheSurfaceAndSparesTheSky) {
  const auto root = find_repo_root() / "assets" / "shaders";
  const auto shade = read_text(root / "post_occlusion.frag");
  auto const start = shade.find("void main()");
  ASSERT_NE(start, std::string::npos);
  auto const sky = shade.find("k_sky_share", start);
  auto const taps = shade.find("place_at(pixel + offset)", start);
  ASSERT_NE(taps, std::string::npos);
  EXPECT_LT(sky, taps) << "the open sky has nothing to stand in its light";
  EXPECT_NE(shade.find("dot(ahead, normal)", taps), std::string::npos);

  const auto composite = read_text(root / "post_composite.frag");
  EXPECT_NE(composite.find("u_occlusion_strength > 0.0"), std::string::npos);
}

TEST(ShaderSource, WorldSurfacesTakeTheirKeyLightFromTheSharedModel) {
  const auto root = find_repo_root();
  const std::vector<std::string> shaders{
      "bridge.frag",
      "road.frag",
      "riverbank.frag",
      "banner.frag",
      "dead_tree_instanced.frag",
      "stone_instanced.frag",
      "tent_instanced.frag",
      "ruins_instanced.frag",
      "weapon_rack_instanced.frag",
      "supply_cart_instanced.frag",
      "statue_instanced.frag",
      "magic_shrine_instanced.frag",
      "cursed_gold_vein_instanced.frag",
      "iron_ore_instanced.frag",
      "pine_instanced.frag",
      "olive_instanced.frag",
      "palm_instanced.frag",
  };

  for (const auto& name : shaders) {
    const auto source = read_text(root / "assets" / "shaders" / name);
    ASSERT_FALSE(source.empty()) << name;
    const bool routed = source.find("soi_key_light(") != std::string::npos ||
                        source.find("soi_surface_lighting") != std::string::npos;
    EXPECT_TRUE(routed)
        << name
        << " multiplies the sun in by hand, so its terminator no longer matches the "
           "wrapped-and-banded curve every other surface shades with";
  }

  const auto common =
      read_text(root / "assets" / "shaders" / "include" / "environment_lighting.glsl");
  ASSERT_FALSE(common.empty());
  EXPECT_LT(common.find("vec3 soi_key_light(vec3 normal)"),
            common.find("vec3 environment_direct_light("))
      << "GLSL has no forward declarations: the shared shading helpers must stay "
         "above their first caller in this include";
}

TEST(ShaderSource, WorldSurfacesShareTheSunBounceAndCanopyScatter) {
  const auto root = find_repo_root();
  const auto common =
      read_text(root / "assets" / "shaders" / "include" / "environment_lighting.glsl");
  ASSERT_FALSE(common.empty());
  const auto flat_common = collapse_whitespace(common);
  EXPECT_NE(
      flat_common.find(
          "return dome + horizon + environment_sun_bounce() * (1.0 - hemisphere);"),
      std::string::npos)
      << "walls and rocks facing away from the sun go black without the bounce off "
         "the sunlit ground";
  EXPECT_NE(flat_common.find("float horizon_view = 1.0 - abs(normal.y);"),
            std::string::npos)
      << "walls facing away from the sun see the bright horizon, not only the zenith";
  EXPECT_LT(common.find("vec3 environment_sun_bounce()"),
            common.find("vec3 environment_ambient_light(vec3 normal)"));
  EXPECT_LT(common.find("vec3 soi_canopy_scatter(vec3 normal)"),
            common.find("vec3 soi_surface_lighting_scaled("));

  const auto foliage =
      read_text(root / "assets" / "shaders" / "include" / "foliage_surface.glsl");
  EXPECT_NE(foliage.find("soi_canopy_scatter("), std::string::npos)
      << "leaves pass light on to each other; without that the shaded side of every "
         "crown reads black";
  for (const auto* name : {"pine", "olive", "palm", "plant"}) {
    const auto source = read_text(root / "assets" / "shaders" /
                                  (std::string(name) + "_instanced.frag"));
    EXPECT_NE(source.find("#include \"foliage_surface.glsl\""), std::string::npos)
        << name;
    EXPECT_NE(source.find("foliage_light("), std::string::npos)
        << name << " must take the light like every other plant";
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

TEST(ShaderSource, WorldMaterialHighlightsFollowTheCamera) {
  const auto root = find_repo_root();
  const std::vector<std::string> shaders{
      "bridge.frag",
      "road.frag",
      "stone_instanced.frag",
      "tent_instanced.frag",
      "supply_cart_instanced.frag",
      "weapon_rack_instanced.frag",
      "ruins_instanced.frag",
      "dead_tree_instanced.frag",
      "statue_instanced.frag",
      "pine_instanced.frag",
      "olive_instanced.frag",
      "palm_instanced.frag",
  };

  for (const auto& name : shaders) {
    const auto source = read_text(root / "assets" / "shaders" / name);
    ASSERT_FALSE(source.empty()) << name;
    EXPECT_NE(source.find("uniform vec3 u_camera_pos;"), std::string::npos) << name;
    EXPECT_NE(source.find("normalize(u_camera_pos - v_world_pos)"), std::string::npos)
        << name;
    EXPECT_EQ(source.find("normalize(vec3(0.0, 0.8"), std::string::npos)
        << name << " still anchors its specular or rim light to a fake eye vector";
    EXPECT_EQ(source.find("normalize(vec3(0.0, 0.9"), std::string::npos)
        << name << " still anchors its specular or rim light to a fake eye vector";
  }

  for (const auto* name : {"basic.frag", "basic_instanced.frag"}) {
    const auto source = read_shader_with_includes(root, name);
    ASSERT_FALSE(source.empty()) << name;
    EXPECT_NE(source.find("uniform vec3 u_camera_pos;"), std::string::npos) << name;
    EXPECT_NE(source.find("normalize(u_camera_pos - world_pos)"), std::string::npos)
        << name;
    EXPECT_EQ(source.find("normalize(vec3(0.0, 1.0, 0."), std::string::npos)
        << name << " still anchors shared material sheen to a fake eye vector";
  }
}

TEST(ShaderSource, WetStoneCarriesWeatherIntoItsMaterialResponse) {
  const auto root = find_repo_root();
  const auto bridge = read_text(root / "assets" / "shaders" / "bridge.frag");
  const auto stone = read_text(root / "assets" / "shaders" / "stone_instanced.frag");
  ASSERT_FALSE(bridge.empty());
  ASSERT_FALSE(stone.empty());
  const auto flat_bridge = collapse_whitespace(bridge);
  const auto flat_stone = collapse_whitespace(stone);

  EXPECT_NE(flat_bridge.find("float wetness = environment_wetness();"),
            std::string::npos);
  EXPECT_NE(flat_bridge.find("float joint_pool ="), std::string::npos);
  EXPECT_NE(flat_bridge.find("vec3 wet_normal ="), std::string::npos);
  EXPECT_NE(flat_stone.find("float rain_damp = environment_wetness()"),
            std::string::npos);
  EXPECT_NE(flat_stone.find("float wet_surface = max(ground_damp, rain_damp);"),
            std::string::npos);
}

TEST(ShaderSource, PeltCloaksAreMarkedByTheirUvOffset) {
  const auto root = find_repo_root();
  const auto shading =
      read_text(root / "assets" / "shaders" / "include" / "character_shading.glsl");
  ASSERT_FALSE(shading.empty());
  EXPECT_FLOAT_EQ(Render::GL::k_cloak_pelt_uv_offset, -16.0F);
  EXPECT_FLOAT_EQ(Render::GL::k_cloak_cloth_uv_offset, 16.0F);
  EXPECT_NE(shading.find("const float k_cloth_uv_offset = 16.0;"), std::string::npos);
  EXPECT_NE(shading.find("const float k_pelt_uv_offset = -16.0;"), std::string::npos)
      << "the shader must look for pelt cloaks at the offset the cloak mesh writes";
  const auto source = read_text(root / "assets" / "shaders" / "creature.frag");
  ASSERT_FALSE(source.empty());
  EXPECT_NE(source.find("base = apply_pelt_pattern(base, v_tex);"), std::string::npos);
  EXPECT_NE(source.find("base = apply_cloak_trim(base, v_tex);"), std::string::npos);
  EXPECT_NE(source.find("base = apply_garment_detail(base, v_tex);"),
            std::string::npos);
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

TEST(ShaderSource, GeneralWorldShadersDoNotHardCodeDaylightColors) {
  const auto root = find_repo_root();
  for (const auto* name :
       {"basic.frag", "basic_instanced.frag", "creature.frag", "terrain_chunk.frag"}) {
    const auto source = read_text(root / "assets" / "shaders" / name);
    ASSERT_FALSE(source.empty()) << name;
    EXPECT_EQ(source.find("vec3 sun_color = vec3("), std::string::npos) << name;
    EXPECT_EQ(source.find("vec3 sky_color = vec3("), std::string::npos) << name;
    EXPECT_EQ(source.find("vec3 sun_light = vec3("), std::string::npos) << name;
    EXPECT_EQ(source.find("vec3 sky_light = vec3("), std::string::npos) << name;
  }
}

TEST(ShaderSource, MainWorldReceiversUseDirectionalAndLocalLighting) {
  const auto root = find_repo_root();
  for (const auto* name :
       {"basic.frag", "basic_instanced.frag", "creature.frag", "terrain_chunk.frag"}) {
    const auto source = read_text(root / "assets" / "shaders" / name);
    ASSERT_FALSE(source.empty()) << name;
    EXPECT_NE(source.find("#include \"local_lighting.glsl\""), std::string::npos)
        << name;
    EXPECT_NE(source.find("#include \"directional_shadows.glsl\""), std::string::npos)
        << name;

    EXPECT_TRUE(source.find("apply_directional_shadow(") != std::string::npos ||
                source.find("directional_shadow_amount(") != std::string::npos)
        << name;
  }

  const auto shadow =
      read_text(root / "assets" / "shaders" / "include" / "directional_shadows.glsl");
  EXPECT_NE(shadow.find("u_shadow_light_vp[SOI_MAX_SHADOW_CASCADES]"),
            std::string::npos);
  EXPECT_NE(shadow.find("texture(u_directional_shadow_map"), std::string::npos);
  EXPECT_NE(shadow.find("uniform sampler2DArrayShadow u_directional_shadow_map;"),
            std::string::npos)
      << "receivers rely on hardware depth-compare PCF; the backend sets "
         "GL_TEXTURE_COMPARE_MODE on the cascade array to match";
  EXPECT_NE(shadow.find("#define SOI_SHADOW_PCF_RADIUS 2"), std::string::npos);
  EXPECT_NE(shadow.find("u_shadow_cascade_texel_world[cascade]"), std::string::npos)
      << "biases and the penumbra are authored in world metres per cascade";
}

TEST(ShaderSource, OnlyTheShaderClassTalksToGlUniform) {

  const auto root = find_repo_root();
  std::vector<std::string> offenders;
  for (const auto* subdir : {"render", "ui", "app", "tools"}) {
    for (const auto& entry :
         std::filesystem::recursive_directory_iterator(root / subdir)) {
      if (!entry.is_regular_file()) {
        continue;
      }
      const auto ext = entry.path().extension().string();
      if (ext != ".cpp" && ext != ".h") {
        continue;
      }
      const auto relative =
          std::filesystem::relative(entry.path(), root).generic_string();
      if (relative == "render/gl/shader.cpp" || relative == "render/gl/shader.h") {
        continue;
      }
      const auto source = read_text(entry.path());
      if (source.find("glUniform") != std::string::npos) {
        offenders.push_back(relative);
      }
    }
  }
  EXPECT_TRUE(offenders.empty()) << offenders.front();
}

TEST(ShaderSource, EveryShaderFileIsEmbeddedInTheResourceBundle) {

  const auto root = find_repo_root();
  const auto qrc = read_text(root / "assets.qrc");
  ASSERT_FALSE(qrc.empty());
  std::vector<std::string> missing;
  for (const auto& entry :
       std::filesystem::recursive_directory_iterator(root / "assets" / "shaders")) {
    if (!entry.is_regular_file()) {
      continue;
    }
    const auto ext = entry.path().extension().string();
    if (ext != ".frag" && ext != ".vert" && ext != ".glsl" && ext != ".comp") {
      continue;
    }
    const auto relative =
        std::filesystem::relative(entry.path(), root).generic_string();
    if (qrc.find("<file>" + relative + "</file>") == std::string::npos) {
      missing.push_back(relative);
    }
  }
  EXPECT_TRUE(missing.empty()) << "not in assets.qrc: " << missing.front();
}

TEST(ShaderSource, QualityTierIsCompiledNotBranched) {
  const auto root = find_repo_root();
  const auto quality =
      read_text(root / "assets" / "shaders" / "include" / "quality.glsl");
  ASSERT_FALSE(quality.empty());

  EXPECT_NE(quality.find("#ifndef SOI_QUALITY_TIER"), std::string::npos);
  EXPECT_NE(quality.find("#define SOI_TERRAIN_NOISE_OCTAVES"), std::string::npos);
  EXPECT_NE(quality.find("#define SOI_SURFACE_DETAIL"), std::string::npos);
  EXPECT_NE(quality.find("#define SOI_ULTRA_EFFECTS"), std::string::npos);

  const auto environment =
      read_text(root / "assets" / "shaders" / "include" / "environment_lighting.glsl");
  EXPECT_NE(environment.find("#include \"quality.glsl\""), std::string::npos)
      << "every lit shader reaches the tier macros through environment_lighting";

  for (const auto& entry :
       std::filesystem::directory_iterator(root / "assets" / "shaders")) {
    const auto ext = entry.path().extension().string();
    if (ext != ".frag" && ext != ".vert") {
      continue;
    }
    const auto source = read_text(entry.path());
    EXPECT_EQ(source.find("u_noise_octaves"), std::string::npos) << entry.path();
    EXPECT_EQ(source.find("u_shader_quality"), std::string::npos) << entry.path();
  }

  const auto terrain = read_text(root / "assets" / "shaders" / "terrain_chunk.frag");
  EXPECT_NE(terrain.find("SOI_TERRAIN_NOISE_OCTAVES"), std::string::npos);
  EXPECT_NE(terrain.find("#if SOI_SURFACE_DETAIL"), std::string::npos);
  const auto shadows =
      read_text(root / "assets" / "shaders" / "include" / "directional_shadows.glsl");
  EXPECT_NE(shadows.find("#if SOI_SHADOW_PCSS"), std::string::npos);
  EXPECT_NE(shadows.find("SOI_SHADOW_PCF_RADIUS"), std::string::npos);
  const auto grass = read_text(root / "assets" / "shaders" / "grass_instanced.frag");
  EXPECT_NE(grass.find("#if SOI_ULTRA_EFFECTS"), std::string::npos);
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

TEST(ShaderSource, NoCallerCompilesAShaderFileWithoutResolvingIncludes) {
  const auto root = find_repo_root();
  std::vector<std::string> offenders;

  for (const auto* subdir : {"app", "game", "render", "tools", "ui", "utils"}) {
    const auto directory = root / subdir;
    if (!std::filesystem::exists(directory)) {
      continue;
    }
    for (const auto& entry : std::filesystem::recursive_directory_iterator(directory)) {
      if (!entry.is_regular_file()) {
        continue;
      }
      const auto extension = entry.path().extension().string();
      if (extension != ".cpp" && extension != ".h") {
        continue;
      }
      if (read_text(entry.path()).find("addShaderFromSourceFile") !=
          std::string::npos) {
        offenders.push_back(
            std::filesystem::relative(entry.path(), root).generic_string());
      }
    }
  }

  ASSERT_TRUE(offenders.empty()) << offenders.front();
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

TEST(ShaderSource, DirectionalShadowBlockMatchesTheUploadedStruct) {
  const auto root = find_repo_root();
  const auto glsl =
      read_text(root / "assets" / "shaders" / "include" / "directional_shadows.glsl");
  ASSERT_FALSE(glsl.empty());

  const int declared_cascades = glsl_int_constant(glsl, "SOI_MAX_SHADOW_CASCADES");
  EXPECT_EQ(declared_cascades, Render::GL::k_max_shadow_cascades);
  ASSERT_GT(declared_cascades, 0);

  const auto block = parse_std140_block(
      glsl,
      "DirectionalShadows",
      {{"SOI_MAX_SHADOW_CASCADES", static_cast<std::size_t>(declared_cascades)}});
  ASSERT_FALSE(block.member_names.empty()) << "DirectionalShadows block not found";

  EXPECT_EQ(block.float_count, Render::GL::DirectionalShadowBlock::k_float_count)
      << "the shader block and DirectionalShadowBlock no longer agree on size";

  const std::vector<std::string> expected_order{"u_shadow_light_vp",
                                                "u_shadow_split_distances",
                                                "u_shadow_params",
                                                "u_shadow_camera_position",
                                                "u_shadow_bias",
                                                "u_shadow_cascade_texel_world",
                                                "u_shadow_cascade_depth_span"};
  EXPECT_EQ(block.member_names, expected_order)
      << "DirectionalShadowBlock::packed_std140 writes these in declaration order";
}

TEST(ShaderSource, LocalLightingBlockMatchesTheUploadedStruct) {
  const auto root = find_repo_root();
  const auto glsl =
      read_text(root / "assets" / "shaders" / "include" / "local_lighting.glsl");
  ASSERT_FALSE(glsl.empty());

  const int declared_lights = glsl_int_constant(glsl, "SOI_MAX_LOCAL_LIGHTS");
  EXPECT_EQ(static_cast<std::size_t>(declared_lights), Render::k_max_local_lights);
  ASSERT_GT(declared_lights, 0);

  const auto block = parse_std140_block(
      glsl,
      "LocalLighting",
      {{"SOI_MAX_LOCAL_LIGHTS", static_cast<std::size_t>(declared_lights)},
       {"SOI_LIGHT_SQUARE_WORDS",
        static_cast<std::size_t>(glsl_int_constant(glsl, "SOI_LIGHT_SQUARE_WORDS"))}});
  ASSERT_FALSE(block.member_names.empty()) << "LocalLighting block not found";

  EXPECT_EQ(block.float_count * sizeof(float), sizeof(Render::LocalLightingBlock));
  EXPECT_EQ(static_cast<std::size_t>(glsl_int_constant(glsl, "SOI_LIGHT_SQUARES")),
            Render::LocalLightingBlock::k_squares);

  const std::vector<std::string> expected_order{"u_local_position_radius",
                                                "u_local_color_intensity",
                                                "u_local_light_squares",
                                                "u_local_lights_near"};
  EXPECT_EQ(block.member_names, expected_order)
      << "LocalLightingBlock lists these in the same order";
}

TEST(ShaderSource, FrameDataBlockMatchesTheUploadedSize) {
  const auto root = find_repo_root();
  const auto glsl =
      read_text(root / "assets" / "shaders" / "include" / "frame_data.glsl");
  ASSERT_FALSE(glsl.empty());

  const auto block = parse_std140_block(glsl, "FrameData", {});
  ASSERT_FALSE(block.member_names.empty()) << "FrameData block not found";
  EXPECT_EQ(block.float_count * sizeof(float), Render::GL::k_frame_data_bytes)
      << "Backend::upload_frame_data fills k_frame_data_bytes; the block must match";
  const std::vector<std::string> expected_order{
      "u_frame_view_proj", "u_frame_depth", "u_lens_eye", "u_lens_focus"};
  EXPECT_EQ(block.member_names, expected_order);

  for (const auto& entry :
       std::filesystem::directory_iterator(root / "assets" / "shaders")) {
    if (!entry.is_regular_file()) {
      continue;
    }
    EXPECT_EQ(read_text(entry.path()).find("uniform FrameData"), std::string::npos)
        << entry.path().filename()
        << " declares its own FrameData block; include frame_data.glsl so every "
           "program sees the same layout";
  }
}

TEST(ShaderSource, FrameDataPacksCameraAndShadowPasses) {
  const QVector3D eye(160.5F, 1.65F, 167.5F);
  const QVector3D focus(164.0F, 0.3F, 177.5F);
  QMatrix4x4 view;
  view.lookAt(eye, focus, {0, 1, 0});
  QMatrix4x4 perspective;
  perspective.perspective(75.0F, 16.0F / 9.0F, 0.05F, 2000.0F);
  QMatrix4x4 ortho;
  ortho.ortho(-8.0F, 5.0F, -7.0F, 5.0F, -10.0F, 100.0F);

  const auto check = [&](const Render::GL::FrameData& block,
                         const QMatrix4x4& view_proj,
                         const QVector4D& depth,
                         const QVector4D& lens_focus) {
    EXPECT_TRUE(std::equal(block.begin(), block.begin() + 16, view_proj.constData()));
    EXPECT_EQ(QVector4D(block[16], block[17], block[18], block[19]), depth);
    EXPECT_EQ(QVector4D(block[20], block[21], block[22], block[23]), QVector4D(eye, 0));
    EXPECT_EQ(QVector4D(block[24], block[25], block[26], block[27]), lens_focus);
  };
  const auto camera = perspective * view;
  check(Render::GL::pack_frame_data(camera, &perspective, eye, focus),
        camera,
        {0, 0, -perspective(2, 2), perspective(2, 3)},
        QVector4D(focus, 1));
  const auto map = ortho * view;
  check(Render::GL::pack_frame_data(map, &ortho, eye, {}), map, {}, {});
  check(Render::GL::pack_frame_data(ortho, nullptr, eye, {}), ortho, {1, 0, 0, 0}, {});
}

TEST(ShaderSource, ShadowCastingScatterSkipsLightingInTheDepthPass) {
  const auto root = find_repo_root();
  const std::array<const char*, 14> casters = {"stone",
                                               "plant",
                                               "pine",
                                               "olive",
                                               "palm",
                                               "tent",
                                               "supply_cart",
                                               "weapon_rack",
                                               "ruins",
                                               "dead_tree",
                                               "iron_ore",
                                               "magic_shrine",
                                               "statue",
                                               "cursed_gold_vein"};
  for (const auto* name : casters) {
    const auto frag = read_text(root / "assets" / "shaders" /
                                (std::string(name) + "_instanced.frag"));
    ASSERT_FALSE(frag.empty()) << name;
    const auto flat = collapse_whitespace(frag);
    const auto depth_pass = flat.find("soi_depth_only_pass()");
    const auto colour_output = flat.rfind("frag_color =");
    ASSERT_NE(depth_pass, std::string::npos)
        << name
        << " is drawn into every shadow cascade with its colour shader; without the "
           "depth-only early return it runs its full lighting per shadow texel";
    ASSERT_NE(colour_output, std::string::npos) << name;
    EXPECT_LT(depth_pass, colour_output) << name;
  }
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

TEST(ShaderSource, BothSkiesShareOneGradientSoTheRpgCrossFadeStaysClean) {
  const auto root = find_repo_root();
  const auto shader_dir = root / "assets" / "shaders";

  for (const auto* name : {"sky.frag", "sky_box.frag"}) {
    const auto source = read_text(shader_dir / name);
    ASSERT_FALSE(source.empty()) << name;
    EXPECT_NE(
        read_shader_with_includes(root, name).find("const float k_sky_horizon_lift"),
        std::string::npos)
        << name;
    EXPECT_NE(source.find("sky_dome(ray)"), std::string::npos) << name;
    EXPECT_NE(source.find("sky_celestial(ray"), std::string::npos) << name;

    EXPECT_EQ(source.find("const float k_sky_horizon_lift"), std::string::npos)
        << name << " must take the shared gradient constants from sky_common.glsl";
  }

  const auto common = read_text(shader_dir / "include" / "sky_common.glsl");
  ASSERT_FALSE(common.empty());
  EXPECT_NE(common.find("#include \"environment_lighting.glsl\""), std::string::npos);
  EXPECT_NE(common.find("vec3 sky = sky_gradient(ray);"), std::string::npos);
  for (const auto* helper : {"vec3 sky_dome(vec3 ray)",
                             "vec3 sky_gradient(vec3 ray)",
                             "vec3 sky_cloud_tint(vec3 ray)",
                             "vec3 sky_celestial(vec3 ray, float cloud_occlusion)"}) {
    EXPECT_NE(common.find(helper), std::string::npos) << helper;
  }
}

TEST(ShaderSource, SkyBoxCloudMarchIsBoundedAndQualityScaled) {
  const auto root = find_repo_root();
  EXPECT_NE(read_text(root / "assets" / "shaders" / "sky_box.frag")
                .find("uniform float u_sky_box_blend"),
            std::string::npos)
      << "the RPG sky needs an alpha to cross-fade over the RTS sky";
  const auto source = read_text(root / "assets" / "shaders" / "sky_box_clouds.frag");
  ASSERT_FALSE(source.empty());
  EXPECT_NE(source.find("SOI_QUALITY_TIER"), std::string::npos)
      << "the cloud march must shrink on lower shader tiers";
  EXPECT_NE(source.find("k_box_transmittance_cutoff"), std::string::npos)
      << "the march must bail out once the clouds are opaque";
  EXPECT_NE(source.find("if (ray.y <= k_box_min_upward)"), std::string::npos)
      << "rays below the horizon must skip the march entirely";

  for (const auto* steps : {"SOI_SKY_BOX_STEPS", "SOI_SKY_BOX_LIGHT_STEPS"}) {
    const auto defined_at = source.find(std::string("#define ") + steps);
    EXPECT_NE(defined_at, std::string::npos) << steps;
  }
}

TEST(ShaderColor, ShadedWhiteWoolStaysNeutralAtEveryZoom) {
  QSurfaceFormat format;
  format.setVersion(3, 3);
  format.setProfile(QSurfaceFormat::CoreProfile);
  QOffscreenSurface surface;
  surface.setFormat(format);
  surface.create();
  QOpenGLContext context;
  context.setFormat(format);
  if (!surface.isValid() || !context.create() || !context.makeCurrent(&surface)) {
    GTEST_SKIP() << "No OpenGL 3.3 context available";
  }
  QOpenGLFunctions_3_3_Core gl;
  ASSERT_TRUE(gl.initializeOpenGLFunctions());

  std::vector<std::string> includes;
  const auto fragment = inline_shader_includes(find_repo_root() / "assets" / "shaders",
                                               R"(#version 330 core
#define SOI_CHARACTER_VARIANT 3
#include "character_shading.glsl"
uniform vec3 u_base;
uniform float u_coat_height;
out vec4 frag_color;
void main() {
  vec3 base = apply_wildlife_coat(u_base, vec3(0.0, u_coat_height, 0.0));
  vec3 color = soi_finish_character(base * vec3(0.70, 0.60, 0.40), base,
      vec3(0.0, 0.0, 1.0), vec3(0.0), u_camera_position,
      k_wildlife_material, 1, readable_zoom(vec3(0.0)));
  frag_color = vec4(color, 1.0);
}
)",
                                               includes);
  Render::GL::Shader shader;
  ASSERT_TRUE(shader.load_from_source(QStringLiteral(R"(#version 330 core
void main() {
  vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
  gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)"),
                                      QString::fromStdString(fragment)));

  GLuint buffer = 0;
  gl.glGenBuffers(1, &buffer);
  gl.glBindBuffer(GL_UNIFORM_BUFFER, buffer);
  gl.glBindBufferBase(
      GL_UNIFORM_BUFFER, Render::GL::k_environment_lighting_binding_point, buffer);
  const auto upload_environment = [&](const Render::EnvironmentLightingState& env) {
    const auto packed = env.packed_std140();
    gl.glBufferData(GL_UNIFORM_BUFFER, sizeof(packed), packed.data(), GL_DYNAMIC_DRAW);
  };
  Render::EnvironmentLightingState environment;
  upload_environment(environment);
  GLuint vao = 0;
  gl.glGenVertexArrays(1, &vao);
  gl.glBindVertexArray(vao);
  QOpenGLFramebufferObjectFormat target_format;
  target_format.setInternalTextureFormat(GL_RGBA32F);
  QOpenGLFramebufferObject target(1, 1, target_format);
  ASSERT_TRUE(target.bind());
  gl.glViewport(0, 0, 1, 1);
  shader.use();
  const auto sample = [&](const QVector3D& base, float height, float distance) {
    shader.set_uniform("u_base", base);
    shader.set_uniform("u_coat_height", height);
    shader.set_uniform("u_camera_position", QVector3D(0.0F, 0.0F, distance));
    gl.glDrawArrays(GL_TRIANGLES, 0, 3);
    std::array<float, 4> pixel{};
    gl.glReadPixels(0, 0, 1, 1, GL_RGBA, GL_FLOAT, pixel.data());
    return QVector3D(pixel[0], pixel[1], pixel[2]);
  };

  for (const float value : {0.30F, 0.50F, 0.82F}) {
    for (const float height : {0.20F, 1.0F}) {
      const auto near_color = sample(QVector3D(value, value, value), height, 10.0F);
      for (const float distance : {10.0F, 45.0F, 90.0F}) {
        SCOPED_TRACE(::testing::Message() << "wool=" << value << " height=" << height
                                          << " distance=" << distance);
        const auto color = sample(QVector3D(value, value, value), height, distance);
        EXPECT_NEAR(color.x(), color.y(), 0.00001F);
        EXPECT_NEAR(color.y(), color.z(), 0.00001F);
        EXPECT_NEAR((color - near_color).length(), 0.0F, 0.00001F);
      }
    }
  }

  const auto brown = sample(QVector3D(0.50F, 0.35F, 0.20F), 1.0F, 90.0F);
  EXPECT_GT(brown.x(), brown.z() + 0.05F) << "colored coats should retain their hue";
  environment.primary_color = QVector3D(0.30F, 0.45F, 0.90F);
  upload_environment(environment);
  const auto firelit = sample(QVector3D(0.82F, 0.82F, 0.82F), 1.0F, 90.0F);
  const auto near_firelit = sample(QVector3D(0.82F, 0.82F, 0.82F), 1.0F, 10.0F);
  EXPECT_NEAR((firelit - near_firelit).length(), 0.0F, 0.00001F);
  EXPECT_GT(firelit.x(), firelit.z() + 0.05F)
      << "warm illumination must still color white wool at night";
  EXPECT_EQ(gl.glGetError(), static_cast<GLenum>(GL_NO_ERROR));

  shader.release();
  target.release();
  gl.glDeleteVertexArrays(1, &vao);
  gl.glDeleteBuffers(1, &buffer);
}

namespace {

class ShaderGeometry : public ::testing::Test {
protected:
  void SetUp() override {
    QSurfaceFormat format;
    format.setVersion(3, 3);
    format.setProfile(QSurfaceFormat::CoreProfile);
    surface.setFormat(format);
    surface.create();
    context.setFormat(format);
    if (!surface.isValid() || !context.create() || !context.makeCurrent(&surface)) {
      GTEST_SKIP() << "No OpenGL 3.3 context available";
    }
    ASSERT_TRUE(gl.initializeOpenGLFunctions());
    gl.glGenVertexArrays(1, &vao);
    gl.glBindVertexArray(vao);
  }

  void TearDown() override {
    if (vao != 0) {
      gl.glDeleteBuffers(1, &frame_buffer);
      EXPECT_EQ(gl.glGetError(), static_cast<GLenum>(GL_NO_ERROR));
      gl.glDeleteVertexArrays(1, &vao);
    }
    context.doneCurrent();
  }

  void upload_frame(const QMatrix4x4& view_projection,
                    const QMatrix4x4* projection,
                    const QVector3D& eye = {}) {
    const auto frame =
        Render::GL::pack_frame_data(view_projection, projection, eye, {});
    if (frame_buffer == 0) {
      gl.glGenBuffers(1, &frame_buffer);
    }
    gl.glBindBuffer(GL_UNIFORM_BUFFER, frame_buffer);
    gl.glBufferData(GL_UNIFORM_BUFFER, sizeof(frame), frame.data(), GL_DYNAMIC_DRAW);
    gl.glBindBufferBase(
        GL_UNIFORM_BUFFER, Render::GL::k_frame_data_binding_point, frame_buffer);
  }

  auto
  load_probe(Render::GL::Shader& shader, const char* file, const char* probe) -> bool {
    auto source = read_shader_with_includes(find_repo_root(), file);
    const auto main = source.rfind("void main()");
    if (main == std::string::npos) {
      return false;
    }

    source.replace(main, std::string::npos, probe);
    return shader.load_from_source(QStringLiteral(R"(#version 330 core
void main() {
  vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
  gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)"),
                                   QString::fromStdString(source));
  }

  auto sample() -> std::array<float, 4> {
    gl.glDrawArrays(GL_TRIANGLES, 0, 3);
    std::array<float, 4> pixel{};
    gl.glReadPixels(4, 4, 1, 1, GL_RGBA, GL_FLOAT, pixel.data());
    return pixel;
  }

  QOffscreenSurface surface;
  QOpenGLContext context;
  QOpenGLFunctions_3_3_Core gl;
  GLuint vao = 0;
  GLuint frame_buffer = 0;
};

} // namespace

TEST_F(ShaderGeometry, PerspectiveDepthKeepsStoneFacingInFrontOfTheWall) {
  Render::GL::Shader shader;
  ASSERT_TRUE(load_probe(shader, "basic_instanced.frag", R"(
void main() {
  // Two millimetres apart at ten metres. Opposite rounding errors in the
  // translated matrix's z row have reversed the order after division by w.
  vec4 wall = soi_stable_depth(vec4(0.0, 0.0, 9.90248, 10.002));
  vec4 facing = soi_stable_depth(vec4(0.0, 0.0, 9.90051, 10.0));
  frag_color = vec4(wall.z / wall.w - facing.z / facing.w,
                    wall.z, facing.z, facing.w);
}
)"));
  QOpenGLFramebufferObjectFormat format;
  format.setInternalTextureFormat(GL_RGBA32F);
  QOpenGLFramebufferObject target(8, 8, format);
  ASSERT_TRUE(target.bind());
  gl.glViewport(0, 0, 8, 8);
  shader.use();
  QMatrix4x4 ortho;
  ortho.ortho(-5.0F, 5.0F, -5.0F, 5.0F, -10.0F, 100.0F);
  // Orthographic and light passes keep the original clip coordinates.
  for (const bool depth_only : {false, true}) {
    upload_frame(ortho, depth_only ? nullptr : &ortho);
    const auto pixel = sample();
    EXPECT_FLOAT_EQ(pixel[1], 9.90248F);
    EXPECT_FLOAT_EQ(pixel[2], 9.90051F);
  }
  QMatrix4x4 projection;
  projection.perspective(75.0F, 16.0F / 9.0F, 0.05F, 2000.0F);
  upload_frame(projection, &projection);
  const auto pixel = sample();
  EXPECT_GT(pixel[0], 0.0F);
  EXPECT_NEAR(pixel[2], 9.9004975F, 2.0e-6F);
  EXPECT_FLOAT_EQ(pixel[3], 10.0F);
}

TEST_F(ShaderGeometry, MergedBuildingPlinthStaysInFrontWhilePanning) {
  const auto source =
      read_shader_with_includes(find_repo_root(), "building_merged.vert");
  Render::GL::Shader shader;
  ASSERT_TRUE(shader.load_from_source(QString::fromStdString(source),
                                      QStringLiteral(R"(#version 330 core
uniform float u_marker;
out vec4 frag_color;
void main() { frag_color = vec4(u_marker, 0.0, 0.0, 1.0); }
)")));
  QOpenGLFramebufferObjectFormat format;
  format.setAttachment(QOpenGLFramebufferObject::CombinedDepthStencil);
  QOpenGLFramebufferObject target(192, 108, format);
  ASSERT_TRUE(target.bind());
  GLint depth_bits = 0;
  gl.glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER,
                                           GL_DEPTH_ATTACHMENT,
                                           GL_FRAMEBUFFER_ATTACHMENT_DEPTH_SIZE,
                                           &depth_bits);
  if (depth_bits < 24) {
    GTEST_SKIP() << "Requires at least 24 bits of depth";
  }
  gl.glViewport(0, 0, target.size().width(), target.size().height());
  gl.glEnable(GL_DEPTH_TEST);
  gl.glDepthFunc(GL_LESS);
  shader.use();

  // Two overlapping parts of one building by the Carthage harbour. The
  // stone facing projects 1 mm beyond the wall and should win every pixel
  // well inside its silhouette, whichever part is drawn first.
  constexpr std::array<float, 24> points{
      -4, -1, 0,       12, -1, 0,       -4, 3,    0,       12, 3,    0,
      1,  0,  -0.001F, 7,  0,  -0.001F, 1,  0.6F, -0.001F, 7,  0.6F, -0.001F};
  std::array<GLuint, 2> buffers{};
  gl.glGenBuffers(2, buffers.data());
  const auto sky = Render::EnvironmentLightingState{}.packed_std140();
  gl.glBindBuffer(GL_UNIFORM_BUFFER, buffers[0]);
  gl.glBufferData(GL_UNIFORM_BUFFER, sizeof(sky), sky.data(), GL_STATIC_DRAW);
  gl.glBindBufferBase(
      GL_UNIFORM_BUFFER, Render::GL::k_environment_lighting_binding_point, buffers[0]);
  gl.glBindBuffer(GL_ARRAY_BUFFER, buffers[1]);
  gl.glBufferData(GL_ARRAY_BUFFER, sizeof(points), points.data(), GL_STATIC_DRAW);
  gl.glEnableVertexAttribArray(0);
  gl.glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
  // Qt exposes constant vertex attributes through its common GL functions.
  auto* functions = context.functions();
  functions->glVertexAttrib4f(3, 1, 0, 0, 160.0F);
  functions->glVertexAttrib4f(4, 0, 1, 0, 0);
  functions->glVertexAttrib4f(5, 0, 0, 1, 177.5F);
  const QVector3D eye(160.5F, 1.65F, 167.5F);
  QMatrix4x4 projection;
  projection.perspective(75.0F, 16.0F / 9.0F, 0.05F, 2000.0F);
  for (int step = 0; step < 16; ++step) {
    QMatrix4x4 view;
    const float sweep = 0.34F + 0.003F * static_cast<float>(step);
    view.lookAt(eye, eye + QVector3D(sweep, -0.135F, 1.0F), {0, 1, 0});
    upload_frame(projection * view, &projection, eye);
    for (const int first : {0, 1}) {
      gl.glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
      for (const int part : {first, 1 - first}) {
        shader.set_uniform("u_marker", static_cast<float>(part));
        gl.glDrawArrays(GL_TRIANGLE_STRIP, 4 * part, 4);
      }
      std::array<float, 16> pixels{};
      gl.glReadPixels(92, 53, 8, 2, GL_RED, GL_FLOAT, pixels.data());
      EXPECT_EQ(*std::min_element(pixels.begin(), pixels.end()), 1.0F)
          << "pan step " << step << ", first part " << first;
    }
  }
  gl.glDeleteBuffers(2, buffers.data());
}

TEST_F(ShaderGeometry, PostDepthMatchesPerspectiveAndOrthographicCameras) {
  Render::GL::Shader shader;
  ASSERT_TRUE(load_probe(shader, "post_composite.frag", R"(
uniform vec3 u_test_world;
void main() {
  vec4 clip = soi_stable_depth(u_frame_view_proj * vec4(u_test_world, 1.0));
  vec3 ndc = clip.xyz / clip.w;
  vec3 offset = soi_camera_offset(ndc.xy * 0.5 + 0.5, ndc.z * 0.5 + 0.5);
  frag_color = vec4(offset, soi_clip_depth(clip));
}
)"));
  QOpenGLFramebufferObjectFormat format;
  format.setInternalTextureFormat(GL_RGBA32F);
  QOpenGLFramebufferObject target(8, 8, format);
  ASSERT_TRUE(target.bind());
  gl.glViewport(0, 0, 8, 8);
  shader.use();
  const QVector3D eye(160.5F, 1.65F, 167.5F);
  const QVector3D world(164.0F, 0.3F, 177.5F);
  QMatrix4x4 view;
  view.lookAt(eye, eye + QVector3D(0.34F, -0.135F, 1.0F), {0, 1, 0});
  for (const bool perspective : {true, false}) {
    const float near_plane = perspective ? 0.05F : -10.0F;
    const float far_plane = 2000.0F;
    QMatrix4x4 projection;
    if (perspective) {
      projection.perspective(75.0F, 16.0F / 9.0F, near_plane, far_plane);
    } else {
      projection.ortho(-8.0F, 5.0F, -7.0F, 5.0F, near_plane, far_plane);
    }
    const auto vp = projection * view;
    upload_frame(vp, &projection, eye);
    shader.set_uniform("u_inverse_view_proj", vp.inverted());
    shader.set_uniform("u_depth_range", QVector2D(near_plane, far_plane));
    shader.set_uniform("u_test_world", world);
    const auto pixel = sample();
    const auto expected = world - eye;
    EXPECT_NEAR(pixel[0], expected.x(), 0.001F);
    EXPECT_NEAR(pixel[1], expected.y(), 0.001F);
    EXPECT_NEAR(pixel[2], expected.z(), 0.001F);
    EXPECT_NEAR(pixel[3], -view.map(world).z(), 0.001F);
  }
}

TEST_F(ShaderGeometry, AshlarRepeatsAcrossTheLastCourse) {
  Render::GL::Shader shader;
  ASSERT_TRUE(load_probe(shader, "surface_bake.frag", R"(
void main() {
  vec2 uv = gl_FragCoord.xy / vec2(32.0, 8.0);
  frag_surface = vec4(ashlar(uv), ashlar(uv + vec2(0.0, 1.0)));
}
)"));
  QOpenGLFramebufferObjectFormat format;
  format.setInternalTextureFormat(GL_RGBA32F);
  QOpenGLFramebufferObject target(8, 8, format);
  ASSERT_TRUE(target.bind());
  gl.glViewport(0, 0, 8, 8);
  shader.use();
  gl.glDrawArrays(GL_TRIANGLES, 0, 3);
  std::array<std::array<float, 4>, 64> pixels{};
  gl.glReadPixels(0, 0, 8, 8, GL_RGBA, GL_FLOAT, pixels.data());
  for (const auto& pixel : pixels) {
    EXPECT_NEAR(pixel[0], pixel[2], 0.0001F) << "height";
    EXPECT_NEAR(pixel[1], pixel[3], 0.0001F) << "tone";
  }
}

TEST_F(ShaderGeometry, StoneCoursesStayInPlaceAsAColumnTurns) {
  Render::GL::Shader shader;
  ASSERT_TRUE(load_probe(shader, "basic_instanced.frag", R"(
uniform vec3 u_test_normal;
void main() {
  vec3 p = vec3(128.25, 16.25, 93.0);
  SoiSurface a = soi_lay_surface(soi_place(p), u_test_normal, 0, 1.0, 1.0);
  SoiSurface b = soi_lay_surface(soi_place(p + vec3(0.5, 0.5, 0.0)),
                                  u_test_normal, 0, 1.0, 1.0);
  frag_color = vec4(a.tone, a.height, b.tone, b.height);
}
)"));
  QOpenGLFramebufferObjectFormat format;
  format.setInternalTextureFormat(GL_RGBA32F);
  QOpenGLFramebufferObject target(8, 8, format);
  ASSERT_TRUE(target.bind());
  gl.glViewport(0, 0, 8, 8);
  shader.use();
  shader.set_uniform("u_surface_textures", 0);

  // The tone marks the column of the texel and its height marks the row.
  const std::array<float, 16> texels{0.25F,
                                     0.5F,
                                     0.5F,
                                     0.0F,
                                     0.75F,
                                     0.5F,
                                     0.5F,
                                     0.0F,
                                     0.25F,
                                     0.5F,
                                     0.5F,
                                     1.0F,
                                     0.75F,
                                     0.5F,
                                     0.5F,
                                     1.0F};
  GLuint texture = 0;
  gl.glGenTextures(1, &texture);
  gl.glBindTexture(GL_TEXTURE_2D_ARRAY, texture);
  gl.glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  gl.glTexImage3D(
      GL_TEXTURE_2D_ARRAY, 0, GL_RGBA32F, 2, 2, 1, 0, GL_RGBA, GL_FLOAT, texels.data());
  // Constant UVs used to return NaNs on an anisotropic sampler on Mesa.
  if (context.hasExtension(QByteArrayLiteral("GL_EXT_texture_filter_anisotropic"))) {
    constexpr GLenum k_texture_max_anisotropy = 0x84FE;
    constexpr GLenum k_max_anisotropy = 0x84FF;
    GLfloat maximum = 1.0F;
    gl.glGetFloatv(k_max_anisotropy, &maximum);
    gl.glTexParameterf(
        GL_TEXTURE_2D_ARRAY, k_texture_max_anisotropy, std::min(maximum, 8.0F));
    gl.glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
    gl.glTexParameteri(
        GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
  }
  for (const float turn : {-0.20F, -0.01F, 0.0F, 0.01F, 0.20F}) {
    shader.set_uniform("u_test_normal", QVector3D(turn, 0.04F, 1.0F).normalized());
    const auto pixel = sample();
    EXPECT_NEAR(pixel[0], 0.5F, 0.001F);
    EXPECT_NEAR(pixel[1], 0.0F, 0.001F);
    EXPECT_NEAR(pixel[2], 1.5F, 0.001F);
    EXPECT_NEAR(pixel[3], 1.0F, 0.001F);
  }
  gl.glDeleteTextures(1, &texture);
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

TEST_F(ShaderGeometry, ColumnFlutesAndClothBandsFadeBelowPixelSize) {
  Render::GL::Shader shader;
  ASSERT_TRUE(load_probe(shader, "basic_instanced.frag", R"(
uniform vec3 u_test_frame;
void main() {
  vec2 frame = vec2(u_test_frame.x + (gl_FragCoord.x - 4.5) * u_test_frame.z,
                    u_test_frame.y + 0.5);
  SoiSurface stone = soi_carved_stone(soi_place(vec3(0.0)), vec3(0,0,1), frame);
  frag_color = vec4(stone.tone, stone.normal.x, float(soi_is_column(frame)),
                    soi_cloth_band(0.1, 0.095, 0.105, 0.5));
}
)"));
  QOpenGLFramebufferObjectFormat format;
  format.setInternalTextureFormat(GL_RGBA32F);
  QOpenGLFramebufferObject target(8, 8, format);
  ASSERT_TRUE(target.bind());
  gl.glViewport(0, 0, 8, 8);
  shader.use();
  shader.set_uniform("u_surface_textures", 0);
  GLuint texture = 0;
  gl.glGenTextures(1, &texture);
  gl.glBindTexture(GL_TEXTURE_2D_ARRAY, texture);
  gl.glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  const std::array<float, 4> flat{0.5F, 0.5F, 0.5F, 1.0F};
  gl.glTexImage3D(
      GL_TEXTURE_2D_ARRAY, 0, GL_RGBA32F, 1, 1, 1, 0, GL_RGBA, GL_FLOAT, flat.data());

  const auto probe = [&](float offset, float turn, float width) {
    shader.set_uniform("u_test_frame", QVector3D(turn, offset, width));
    return sample();
  };
  using Render::GL::Column::k_moulding_v;
  using Render::GL::Column::k_shaft_v;
  const auto close = probe(k_shaft_v, 0.0125F, 0.001F);
  EXPECT_EQ(close[2], 1.0F);
  EXPECT_GT(std::abs(close[1]), 0.10F);
  const auto distant = probe(k_shaft_v, 0.0125F, 0.05F);
  EXPECT_NEAR(distant[1], 0.0F, 0.0001F);
  EXPECT_NEAR(distant[0], probe(k_shaft_v, 0.025F, 0.05F)[0], 0.0001F);
  EXPECT_LT(distant[3], 0.02F);
  const auto moulding = probe(k_moulding_v, 0.0125F, 0.001F);
  EXPECT_EQ(moulding[2], 1.0F);
  EXPECT_NEAR(moulding[1], 0.0F, 0.0001F);
  EXPECT_EQ(probe(0.0F, 0.0F, 0.0F)[2], 0.0F);
  gl.glDeleteTextures(1, &texture);
}

TEST_F(ShaderGeometry, ColosseumSandRunsThroughAllFourBreaksInThePodium) {
  Render::GL::Shader shader;
  ASSERT_TRUE(load_probe(shader, "terrain_chunk.frag", R"(
float passage(vec2 axis) {
  vec2 rim = axis * k_arena_radii;
  return arena_floor_amount(1.3 * rim) - arena_wall_foot(rim);
}
void main() {
  vec2 east = vec2(1.0, 0.0);
  vec2 south = vec2(0.0, 1.0);
  frag_color = vec4(min(passage(east), passage(-east)),
                    min(passage(south), passage(-south)),
                    arena_wall_foot(vec2(0.8, 0.6) * k_arena_radii),
                    arena_floor_amount(vec2(0.8, 0.6) * k_arena_radii * 1.3));
}
)"));
  QOpenGLFramebufferObjectFormat format;
  format.setInternalTextureFormat(GL_RGBA32F);
  QOpenGLFramebufferObject target(8, 8, format);
  ASSERT_TRUE(target.bind());
  gl.glViewport(0, 0, 8, 8);
  shader.use();
  const auto floor = sample();
  EXPECT_FLOAT_EQ(floor[0], 1.0F);
  EXPECT_FLOAT_EQ(floor[1], 1.0F);
  EXPECT_FLOAT_EQ(floor[2], 1.0F);
  EXPECT_FLOAT_EQ(floor[3], 0.0F);
}

TEST_F(ShaderGeometry, CanalDepthContinuesAcrossTheBasinRim) {
  Render::GL::Shader shader;
  ASSERT_TRUE(load_probe(shader, "river.frag", R"(
void main() {
  frag_color = vec4(neighbor_shore_distance(vec2(0.0, 0.0)),
                    neighbor_shore_distance(vec2(0.0, 3.0)),
                    neighbor_shore_distance(vec2(0.0, 5.5)),
                    neighbor_shore_distance(vec2(0.0, 7.0)));
}
)"));
  QOpenGLFramebufferObjectFormat format;
  format.setInternalTextureFormat(GL_RGBA32F);
  QOpenGLFramebufferObject target(8, 8, format);
  ASSERT_TRUE(target.bind());
  gl.glViewport(0, 0, 8, 8);
  shader.use();
  shader.set_uniform("u_water_neighbor_count", 1);
  shader.set_uniform("u_water_neighbor_segment[0]", QVector4D(-8.0F, 0.0F, 6.0F, 0.0F));
  shader.set_uniform("u_water_neighbor_radius[0]", 6.75F);
  const auto depth = sample();
  EXPECT_FLOAT_EQ(depth[0], 0.5F);
  EXPECT_NEAR(depth[1], 0.5F - 3.0F / 13.5F, 0.0001F);
  EXPECT_NEAR(depth[2], 0.5F - 5.5F / 13.5F, 0.0001F);
  EXPECT_FLOAT_EQ(depth[3], 0.0F);
}

TEST_F(ShaderGeometry, RiverCurrentCrossesItsLastCycleWithoutAFlash) {
  Render::GL::Shader shader;
  ASSERT_TRUE(load_probe(shader, "river.frag", R"(
void main() {
  vec2 p = vec2(3.43, -1.26) + gl_FragCoord.xy * 0.05;
  vec2 flow = vec2(0.7, 0.2);
  mat2 basis = water_turn(1.17) * 2.65;
  vec4 a = water_current(p, basis, flow, 63.99999, 0.05);
  vec4 b = water_current(p, basis, flow, 64.00001, 0.05);
  // A small flow error after an hour must not travel an hour downstream.
  vec4 c = water_current(p, basis, flow, 3600.25, 0.05);
  vec4 d = water_current(p, basis, flow + vec2(0.0001, 0.0), 16.25, 0.05);
  frag_color = vec4(abs(a.x - b.x), length(a.yz - b.yz),
                    length(c.yz - d.yz), length(c.yz));
}
)"));
  QOpenGLFramebufferObjectFormat format;
  format.setInternalTextureFormat(GL_RGBA32F);
  QOpenGLFramebufferObject target(8, 8, format);
  ASSERT_TRUE(target.bind());
  gl.glViewport(0, 0, 8, 8);
  shader.use();
  gl.glDrawArrays(GL_TRIANGLES, 0, 3);
  std::array<std::array<float, 4>, 64> pixels{};
  gl.glReadPixels(0, 0, 8, 8, GL_RGBA, GL_FLOAT, pixels.data());
  float peak = 0.0F;
  for (const auto& pixel : pixels) {
    EXPECT_LT(pixel[0], 0.001F);
    EXPECT_LT(pixel[1], 0.01F);
    EXPECT_LT(pixel[2], 0.01F);
    peak = std::max(peak, pixel[3]);
  }
  EXPECT_GT(peak, 0.1F);
}

TEST_F(ShaderGeometry, BloomIncludesEverySourceTexelExactlyOnce) {
  const auto root = find_repo_root();
  Render::GL::Shader shader;
  ASSERT_TRUE(shader.load_from_source(
      QString::fromStdString(read_shader_with_includes(root, "post_fullscreen.vert")),
      QString::fromStdString(read_shader_with_includes(root, "post_bright.frag"))));

  QOpenGLFramebufferObjectFormat format;
  format.setInternalTextureFormat(GL_RGBA32F);
  QOpenGLFramebufferObject target(1, 1, format);
  ASSERT_TRUE(target.bind());
  gl.glViewport(0, 0, 1, 1);
  shader.use();
  shader.set_uniform("u_scene", 0);
  shader.set_uniform("u_threshold", 1.0F);
  shader.set_uniform("u_knee", 0.35F);
  GLuint texture = 0;
  gl.glGenTextures(1, &texture);
  gl.glBindTexture(GL_TEXTURE_2D, texture);
  gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);

  // The target is a third of each source dimension, rounded down.
  // Move one glint through the block, including a partial final row.
  for (const int height : {3, 4}) {
    std::array<std::array<float, 4>, 12> texels{};
    const auto count = static_cast<std::size_t>(3 * height);
    for (std::size_t i = 0; i < count; ++i) {
      texels[i] = {10.0F, 10.0F, 10.0F, 1.0F};
      gl.glTexImage2D(
          GL_TEXTURE_2D, 0, GL_RGBA32F, 3, height, 0, GL_RGBA, GL_FLOAT, texels.data());
      gl.glDrawArrays(GL_TRIANGLES, 0, 3);
      float red = 0.0F;
      gl.glReadPixels(0, 0, 1, 1, GL_RED, GL_FLOAT, &red);
      EXPECT_NEAR(red, 9.0F / static_cast<float>(count), 0.0001F) << i;
      texels[i] = {};
    }
  }
  gl.glDeleteTextures(1, &texture);
}

TEST_F(ShaderGeometry, FoliageHueIsContinuousAtTheSaturationKnee) {
  Render::GL::Shader shader;
  ASSERT_TRUE(load_probe(shader, "grass_instanced.frag", R"(
void main() {
  vec3 limit = vec3(0.65, 1.0, 1.0 - k_ground_chroma_knee);
  vec3 below = ground_vegetation_chroma(limit + vec3(0.0, 0.0, 0.0001));
  vec3 above = ground_vegetation_chroma(limit - vec3(0.0, 0.0, 0.0001));
  frag_color = vec4(abs(above - below), below.g);
}
)"));
  QOpenGLFramebufferObjectFormat format;
  format.setInternalTextureFormat(GL_RGBA32F);
  QOpenGLFramebufferObject target(8, 8, format);
  ASSERT_TRUE(target.bind());
  gl.glViewport(0, 0, 8, 8);
  shader.use();
  const auto delta = sample();
  EXPECT_LT(delta[0], 0.001F);
  EXPECT_LT(delta[1], 0.001F);
  EXPECT_LT(delta[2], 0.001F);
  EXPECT_NEAR(delta[3], 1.0F, 0.001F);
}

TEST_F(ShaderGeometry, DisplayDitherIsStableAndSmallerThanOneCodeValue) {
  Render::GL::Shader shader;
  ASSERT_TRUE(load_probe(shader, "post_composite.frag", R"(
void main() {
  frag_color = vec4(display_dither(vec3(0.5)), u_time);
}
)"));
  QOpenGLFramebufferObjectFormat format;
  format.setInternalTextureFormat(GL_RGBA32F);
  QOpenGLFramebufferObject target(8, 8, format);
  ASSERT_TRUE(target.bind());
  gl.glViewport(0, 0, 8, 8);
  shader.use();
  auto draw = [&](float time) {
    shader.set_uniform("u_time", time);
    gl.glDrawArrays(GL_TRIANGLES, 0, 3);
    std::array<float, 64> red{};
    gl.glReadPixels(0, 0, 8, 8, GL_RED, GL_FLOAT, red.data());
    return red;
  };
  const auto still = draw(0.0F);
  EXPECT_EQ(still, draw(0.125F));
  EXPECT_EQ(still, draw(300.0F));
  const auto [low, high] = std::minmax_element(still.begin(), still.end());
  EXPECT_GT(*high - *low, 0.8F / 255.0F);
  EXPECT_NEAR(*high, 0.5F, 0.501F / 255.0F);
  EXPECT_NEAR(*low, 0.5F, 0.501F / 255.0F);
}

TEST_F(ShaderGeometry, ModelGrainStaysInPlaceAcrossAnEighthTurnBoundary) {
  Render::GL::Shader shader;
  ASSERT_TRUE(load_probe(shader, "basic_instanced.frag", R"(
float model_tone(float turn) {
  vec3 n = normalize(vec3(sin(turn), 0.4, cos(turn)));
  vec3 u = vec3(n.z, 0.0, -n.x);
  vec3 p = vec3(4.7, 0.13, 5.1) + vec3(gl_FragCoord.xy * 0.01, 0.0);
  SoiPlace at = SoiPlace(p, u * 0.004, cross(n, u) * 0.004);
  return soi_clothe_surface(at, at, n, 0, 1.6, 0.85).tone;
}
void main() {
  // A face on either side of the old 22.5-degree rounding boundary.
  frag_color = vec4(model_tone(0.3926), model_tone(0.3928), 0.0, 1.0);
}
)"));
  QOpenGLFramebufferObjectFormat format;
  format.setInternalTextureFormat(GL_RGBA32F);
  QOpenGLFramebufferObject target(8, 8, format);
  ASSERT_TRUE(target.bind());
  gl.glViewport(0, 0, 8, 8);
  shader.use();
  shader.set_uniform("u_surface_textures", 0);
  const std::array<float, 4> ramp{0.25F, 0.75F, 0.25F, 0.75F};
  GLuint texture = 0;
  gl.glGenTextures(1, &texture);
  gl.glBindTexture(GL_TEXTURE_2D_ARRAY, texture);
  gl.glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  gl.glTexImage3D(
      GL_TEXTURE_2D_ARRAY, 0, GL_R32F, 2, 2, 1, 0, GL_RED, GL_FLOAT, ramp.data());
  const auto pixel = sample();
  EXPECT_NEAR(pixel[0], pixel[1], 0.002F);
  EXPECT_GT(pixel[0], 0.5F);
  gl.glDeleteTextures(1, &texture);
}

// The ground is not painted where a road says so.
TEST_F(ShaderGeometry, NothingShowsThroughTheSolidPartOfARoad) {
  Render::GL::Shader shader;
  ASSERT_TRUE(load_probe(shader, "road.frag", R"(
void main() {
  float solid = 1.0;
  float ragged = 1.0;
  for (int i = 0; i < 64; ++i) {
    vec2 uv = gl_FragCoord.xy * vec2(17.31, 23.77) + float(i) * vec2(1.37, 3.91);
    solid = min(solid, road_edge(uv, 0.0, road_solid_from(u_surface_kind)).cover);
    ragged = min(ragged, road_edge(uv, 0.0, 0.4).cover);
  }
  frag_color = vec4(solid, ragged, 0.0, 1.0);
}
)"));
  QOpenGLFramebufferObjectFormat format;
  format.setInternalTextureFormat(GL_RGBA32F);
  QOpenGLFramebufferObject target(32, 32, format);
  ASSERT_TRUE(target.bind());
  gl.glViewport(0, 0, 32, 32);
  // The thickest clump of the meadow, everywhere.
  constexpr GLsizei k_layers = 32;
  const std::vector<float> thick(static_cast<std::size_t>(k_layers) * 4U, 1.0F);
  GLuint texture = 0;
  gl.glGenTextures(1, &texture);
  gl.glBindTexture(GL_TEXTURE_2D_ARRAY, texture);
  gl.glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  gl.glTexImage3D(GL_TEXTURE_2D_ARRAY,
                  0,
                  GL_RGBA32F,
                  1,
                  1,
                  k_layers,
                  0,
                  GL_RGBA,
                  GL_FLOAT,
                  thick.data());
  shader.use();
  shader.set_uniform("u_surface_textures", 0);
  for (const int kind : {0, 1, 2}) {
    SCOPED_TRACE(kind);
    shader.set_uniform("u_surface_kind", kind);
    gl.glDrawArrays(GL_TRIANGLES, 0, 3);
    std::vector<std::array<float, 4>> pixels(32U * 32U);
    gl.glReadPixels(0, 0, 32, 32, GL_RGBA, GL_FLOAT, pixels.data());
    float solid = 1.0F;
    float ragged = 1.0F;
    for (const auto& pixel : pixels) {
      solid = std::min(solid, pixel[0]);
      ragged = std::min(ragged, pixel[1]);
    }
    EXPECT_GE(solid, 0.9999F);
    EXPECT_LT(ragged, 0.5F) << "the edge runs further in than this in places";
  }
  gl.glDeleteTextures(1, &texture);
}

// The first time only its depth is drawn. Were the second a hair behind it, there would
// be holes.
TEST_F(ShaderGeometry, TheGroundIsPaintedWhereItsDepthLies) {
  const auto root = find_repo_root();
  const auto vertices =
      QString::fromStdString(read_shader_with_includes(root, "terrain_chunk.vert"));
  Render::GL::Shader depth;
  Render::GL::Shader paint;
  ASSERT_TRUE(depth.load_from_source(vertices,
                                     QString::fromStdString(read_shader_with_includes(
                                         root, "directional_shadow_depth.frag"))));
  // Needs all there is to know of a vertex, like the real one.
  ASSERT_TRUE(paint.load_from_source(vertices, QStringLiteral(R"(#version 330 core
in vec3 v_world_pos;
in vec3 v_normal;
in vec2 v_uv;
in float v_vertex_displacement;
in float v_entry_mask;
in float v_feature_foot;
in vec2 v_landform;
out vec4 frag_color;
void main() {
  frag_color = vec4(v_world_pos + v_normal, v_vertex_displacement) +
               vec4(v_uv + v_landform, v_entry_mask, v_feature_foot);
}
)")));

  constexpr int k_cells = 48;
  std::vector<std::array<float, 8>> corners;
  std::vector<std::uint32_t> indices;
  for (int z = 0; z <= k_cells; ++z) {
    for (int x = 0; x <= k_cells; ++x) {
      const float px = static_cast<float>(x) - 24.0F;
      const float pz = static_cast<float>(z) - 24.0F;
      corners.push_back(
          {px, 1.5F * std::sin(px * 0.4F) * std::cos(pz * 0.3F), pz, 0, 1, 0, 0, 0});
      if (x < k_cells && z < k_cells) {
        const auto at = static_cast<std::uint32_t>(z * (k_cells + 1) + x);
        const auto below = at + k_cells + 1U;
        indices.insert(indices.end(), {at, below, at + 1U, at + 1U, below, below + 1U});
      }
    }
  }
  std::array<GLuint, 2> buffers{};
  gl.glGenBuffers(2, buffers.data());
  gl.glBindBuffer(GL_ARRAY_BUFFER, buffers[0]);
  gl.glBufferData(GL_ARRAY_BUFFER,
                  static_cast<GLsizeiptr>(corners.size() * sizeof(corners[0])),
                  corners.data(),
                  GL_STATIC_DRAW);
  gl.glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, buffers[1]);
  gl.glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                  static_cast<GLsizeiptr>(indices.size() * sizeof(std::uint32_t)),
                  indices.data(),
                  GL_STATIC_DRAW);
  for (const GLuint attribute : {0U, 1U, 2U}) {
    gl.glEnableVertexAttribArray(attribute);
    gl.glVertexAttribPointer(
        attribute,
        attribute == 2U ? 2 : 3,
        GL_FLOAT,
        GL_FALSE,
        sizeof(corners[0]),
        reinterpret_cast<const void*>(attribute * 3U * sizeof(float)));
  }

  QOpenGLFramebufferObject target(256, 256, QOpenGLFramebufferObject::Depth);
  ASSERT_TRUE(target.bind());
  gl.glViewport(0, 0, 256, 256);
  gl.glEnable(GL_DEPTH_TEST);
  QMatrix4x4 view_proj;
  view_proj.perspective(50.0F, 1.0F, 0.5F, 200.0F);
  view_proj.lookAt({7.0F, 9.0F, 21.0F}, {0.0F, 0.0F, 0.0F}, {0.0F, 1.0F, 0.0F});
  const auto draw = [&](Render::GL::Shader& shader) {
    shader.use();
    shader.set_uniform("u_mvp", view_proj);
    shader.set_uniform("u_model", QMatrix4x4());
    shader.set_uniform("u_noise_offset", QVector2D(13.7F, -4.2F));
    shader.set_uniform("u_height_noise_strength", 0.12F);
    shader.set_uniform("u_height_noise_frequency", 0.21F);
    gl.glDrawElements(
        GL_TRIANGLES, static_cast<GLsizei>(indices.size()), GL_UNSIGNED_INT, nullptr);
  };
  gl.glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  draw(depth);
  std::vector<float> depths(256U * 256U);
  gl.glReadPixels(0, 0, 256, 256, GL_DEPTH_COMPONENT, GL_FLOAT, depths.data());
  const auto covered = std::ranges::count_if(depths, [](float d) { return d < 1.0F; });

  GLuint query = 0;
  gl.glGenQueries(1, &query);
  gl.glDepthMask(GL_FALSE);
  gl.glDepthFunc(GL_EQUAL);
  gl.glBeginQuery(GL_SAMPLES_PASSED, query);
  draw(paint);
  gl.glEndQuery(GL_SAMPLES_PASSED);
  GLuint painted = 0;
  gl.glGetQueryObjectuiv(query, GL_QUERY_RESULT, &painted);
  EXPECT_GT(covered, 20000);
  EXPECT_GE(painted, static_cast<GLuint>(covered));

  gl.glDepthMask(GL_TRUE);
  gl.glDepthFunc(GL_LESS);
  gl.glDisable(GL_DEPTH_TEST);
  gl.glDeleteQueries(1, &query);
  gl.glDeleteBuffers(2, buffers.data());
}

TEST_F(ShaderGeometry, WetStoneHasFiniteGrazingHighlights) {
  Render::GL::Shader shader;
  ASSERT_TRUE(load_probe(shader, "road.frag", R"(
uniform float u_cosine;
void main() {
  vec3 n = vec3(0.0, 1.0, 0.0);
  vec3 l = vec3(sqrt(1.0 - u_cosine * u_cosine), u_cosine, 0.0);
  vec3 v = vec3(-l.x, l.y, 0.0);
  frag_color = vec4(soi_wet_highlight(n, v, l, 0.27, 0.05),
                    soi_wet_highlight(n, v, -v, 0.10, 0.05),
                    length(soi_specular_half(v, -v)), 1.0);
}
)"));
  QOpenGLFramebufferObjectFormat format;
  format.setInternalTextureFormat(GL_RGBA32F);
  QOpenGLFramebufferObject target(8, 8, format);
  ASSERT_TRUE(target.bind());
  gl.glViewport(0, 0, 8, 8);
  shader.use();
  for (const float cosine : {0.0F, 0.0001F, 0.01F, 0.15F, 0.5F, 1.0F}) {
    shader.set_uniform("u_cosine", cosine);
    const auto pixel = sample();
    EXPECT_GE(pixel[0], 0.0F);
    EXPECT_LE(pixel[0], 1.0F);
    if (cosine >= 0.15F) {
      EXPECT_GT(pixel[0], 0.1F);
    }
    EXPECT_FLOAT_EQ(pixel[1], 0.0F);
    EXPECT_FLOAT_EQ(pixel[2], 0.0F);
  }
}

TEST_F(ShaderGeometry, FineHighlightsBroadenWhenNormalsAreUnresolved) {
  Render::GL::Shader shader;
  ASSERT_TRUE(load_probe(shader, "basic_instanced.frag", R"(
void main() {
  frag_color = vec4(soi_filtered_gloss(52.0, 0.0),
                    soi_filtered_gloss(52.0, 0.01),
                    soi_filtered_gloss(52.0, 0.25),
                    soi_filtered_gloss(52.0, 1.0));
}
)"));
  QOpenGLFramebufferObjectFormat format;
  format.setInternalTextureFormat(GL_RGBA32F);
  QOpenGLFramebufferObject target(8, 8, format);
  ASSERT_TRUE(target.bind());
  gl.glViewport(0, 0, 8, 8);
  shader.use();
  const auto pixel = sample();
  EXPECT_FLOAT_EQ(pixel[0], 52.0F);
  EXPECT_GT(pixel[0], pixel[1]);
  EXPECT_GT(pixel[1], pixel[2]);
  EXPECT_GT(pixel[2], 0.0F);
  EXPECT_FLOAT_EQ(pixel[2], pixel[3]);
}

TEST_F(ShaderGeometry, AThinShadowCrossesTheFilterWithoutPopping) {
  Render::GL::Shader shader;
  ASSERT_TRUE(load_probe(shader, "road.frag", R"(
void main() {
  // Sweep eight shadow texels at 128 samples per texel, centred on the caster.
  float x = (gl_FragCoord.x - 512.5) / 128.0;
  vec3 point = vec3((0.5 + x) / 16.0, 0.0, 0.0);
  float shade = sample_shadow_cascade(point, vec3(0.0, 0.0, 1.0), 0, k_shadow_soft);
  float corner = sample_shadow_cascade(point, vec3(0.0, 0.0, 1.0), 0, k_shadow_per_corner);
  float plain = sample_shadow_cascade(point, vec3(0.0, 0.0, 1.0), 0, k_shadow_plain);
  frag_color = vec4(shade, corner, plain, 1.0);
}
)"));
  QOpenGLFramebufferObjectFormat format;
  format.setInternalTextureFormat(GL_RGBA32F);
  QOpenGLFramebufferObject target(1025, 1, format);
  ASSERT_TRUE(target.bind());
  gl.glViewport(0, 0, 1025, 1);
  shader.use();
  Render::EnvironmentLightingState sky;
  sky.primary_direction = QVector3D(0.0F, 0.0F, 1.0F);
  Render::GL::DirectionalShadowBlock shadows;
  shadows.near_cascade_count = 0.0F;
  shadows.far_shadow_map_texel_size = 1.0F / 32.0F;
  shadows.cascade_texel_world[0] = 0.01F;
  shadows.cascade_depth_span[0] = 10.0F;
  const auto upload = [&](GLuint binding, const auto& data) {
    GLuint buffer = 0;
    gl.glGenBuffers(1, &buffer);
    gl.glBindBuffer(GL_UNIFORM_BUFFER, buffer);
    gl.glBufferData(GL_UNIFORM_BUFFER, sizeof(data), data.data(), GL_STATIC_DRAW);
    gl.glBindBufferBase(GL_UNIFORM_BUFFER, binding, buffer);
    return buffer;
  };
  const std::array<GLuint, 2> buffers{
      upload(Render::GL::k_environment_lighting_binding_point, sky.packed_std140()),
      upload(Render::GL::k_directional_shadow_binding_point, shadows.packed_std140())};

  std::array<float, 32 * 32> depth{};
  depth.fill(1.0F);
  for (std::size_t row = 0; row < 32; ++row) {
    depth[row * 32 + 16] = 0.45F;
  }
  GLuint texture = 0;
  gl.glGenTextures(1, &texture);
  gl.glBindTexture(GL_TEXTURE_2D_ARRAY, texture);
  gl.glTexImage3D(GL_TEXTURE_2D_ARRAY,
                  0,
                  GL_DEPTH_COMPONENT24,
                  32,
                  32,
                  1,
                  0,
                  GL_DEPTH_COMPONENT,
                  GL_FLOAT,
                  depth.data());
  gl.glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  gl.glTexParameteri(
      GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
  shader.set_uniform("u_directional_shadow_map_far", 0);
  gl.glDrawArrays(GL_TRIANGLES, 0, 3);
  std::array<std::array<float, 4>, 1025> shade{};
  gl.glReadPixels(0, 0, 1025, 1, GL_RGBA, GL_FLOAT, shade.data());
  for (std::size_t channel = 0; channel < 3; ++channel) {
    EXPECT_GT(shade[512][channel], 0.05F);
    EXPECT_NEAR(shade.front()[channel], 0.0F, 0.001F);
    EXPECT_NEAR(shade.back()[channel], 0.0F, 0.001F);
    for (std::size_t i = 1; i < shade.size(); ++i) {
      EXPECT_LT(std::abs(shade[i][channel] - shade[i - 1][channel]), 0.04F) << i;
    }
  }
  gl.glDeleteTextures(1, &texture);
  gl.glDeleteBuffers(2, buffers.data());
}

TEST_F(ShaderGeometry, RoadReliefFollowsTheSurfaceAcrossCameraRotationAndScale) {
  Render::GL::Shader shader;
  ASSERT_TRUE(load_probe(shader, "road.frag", R"(
uniform vec3 u_test_dx;
uniform vec3 u_test_dy;
uniform vec3 u_test_normal;
uniform vec3 u_test_gradient;
void main() {
  vec3 position = u_test_dx * gl_FragCoord.x + u_test_dy * gl_FragCoord.y;
  vec3 normal = road_relief_normal(position, u_test_normal,
                                   dot(position, u_test_gradient));
  frag_color = vec4(normal, 1.0);
}
)"));
  QOpenGLFramebufferObjectFormat format;
  format.setInternalTextureFormat(GL_RGBA32F);
  QOpenGLFramebufferObject target(8, 8, format);
  ASSERT_TRUE(target.bind());
  gl.glViewport(0, 0, 8, 8);
  shader.use();
  for (const float slope : {0.0F, 0.6F}) {
    const QVector3D normal = QVector3D(-slope, 1.0F, 0.0F).normalized();
    const QVector3D tangent = QVector3D(1.0F, slope, 0.0F).normalized();
    const QVector3D across(0.0F, 0.0F, 1.0F);
    shader.set_uniform("u_test_normal", normal);
    for (const QVector3D gradient : {QVector3D(), QVector3D(0.24F, 0.0F, -0.17F)}) {
      shader.set_uniform("u_test_gradient", gradient);
      const auto expected =
          (normal - (gradient - normal * QVector3D::dotProduct(gradient, normal)))
              .normalized();
      for (const float angle : {0.0F, 0.7F, 1.57F, 3.14F}) {
        for (const float scale : {0.01F, 0.5F, 4.0F}) {
          SCOPED_TRACE(::testing::Message() << "slope=" << slope << " angle=" << angle
                                            << " scale=" << scale);
          shader.set_uniform("u_test_dx",
                             (tangent * std::cos(angle) + across * std::sin(angle)) *
                                 scale);
          shader.set_uniform("u_test_dy",
                             (across * std::cos(angle) - tangent * std::sin(angle)) *
                                 scale);
          const auto pixel = sample();
          EXPECT_NEAR(pixel[0], expected.x(), 0.0001F);
          EXPECT_NEAR(pixel[1], expected.y(), 0.0001F);
          EXPECT_NEAR(pixel[2], expected.z(), 0.0001F);
        }
      }
    }

    shader.set_uniform("u_test_dx", QVector3D());
    shader.set_uniform("u_test_dy", QVector3D());
    const auto pixel = sample();
    EXPECT_NEAR(pixel[0], normal.x(), 0.0001F);
    EXPECT_NEAR(pixel[1], normal.y(), 0.0001F);
    EXPECT_NEAR(pixel[2], normal.z(), 0.0001F);
  }
}

TEST_F(ShaderGeometry, CloudDensityAndRayIntersectionsShareTheCurvedLayer) {
  Render::GL::Shader shader;
  ASSERT_TRUE(load_probe(shader, "sky_box_clouds.frag", R"(
uniform float u_test_upward;
uniform float u_test_altitude;
void main() {
  vec3 ray = vec3(sqrt(max(1.0 - u_test_upward * u_test_upward, 0.0)),
                   u_test_upward, 0.0);
  vec3 point = ray * sky_box_layer_distance(ray.y, u_test_altitude);
  vec3 middle = ray * sky_box_layer_distance(ray.y,
      k_box_base_altitude + k_box_slab_span * 0.35);
  vec3 below = ray * sky_box_layer_distance(ray.y, k_box_base_altitude - 20.0);
  vec3 above = ray * sky_box_layer_distance(ray.y, k_box_top_altitude + 20.0);
  frag_color = vec4(sky_box_altitude(point), sky_box_density(middle, 1.0),
                    sky_box_density(below, 1.0), sky_box_density(above, 1.0));
}
)"));
  QOpenGLFramebufferObjectFormat format;
  format.setInternalTextureFormat(GL_RGBA32F);
  QOpenGLFramebufferObject target(8, 8, format);
  ASSERT_TRUE(target.bind());
  gl.glViewport(0, 0, 8, 8);
  shader.use();
  shader.set_uniform("u_sky_box_time", 0.0F);
  for (const float upward : {0.005F, 0.02F, 0.08F, 0.2F, 0.6F, 1.0F}) {
    shader.set_uniform("u_test_upward", upward);
    for (const float altitude : {1200.0F, 1500.0F, 1950.0F}) {
      SCOPED_TRACE(::testing::Message()
                   << "upward=" << upward << " altitude=" << altitude);
      shader.set_uniform("u_test_altitude", altitude);
      const auto pixel = sample();
      EXPECT_NEAR(pixel[0], altitude, 0.02F);
      EXPECT_GT(pixel[1], 0.01F) << "overcast clouds must continue toward the horizon";
      EXPECT_FLOAT_EQ(pixel[2], 0.0F);
      EXPECT_FLOAT_EQ(pixel[3], 0.0F);
    }
  }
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
