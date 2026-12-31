#include <array>
#include <gtest/gtest.h>
#include <string>
#include <vector>

#include "render/creature/humanoid/asset/humanoid_face_mesh.h"
#include "render/equipment/armor/cloak_renderer.h"
#include "render/frame/portrait_lens.h"
#include "render/geom/packed_pose.h"
#include "tests/render/shader_source/shader_test_support.h"

namespace {

using TestSupport::Shaders::collapse_whitespace;
using TestSupport::Shaders::find_repo_root;
using TestSupport::Shaders::read_shader_with_includes;
using TestSupport::Shaders::read_text;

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

} // namespace
