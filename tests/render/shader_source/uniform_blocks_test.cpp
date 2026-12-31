#include <QMatrix4x4>
#include <QVector3D>
#include <QVector4D>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <gtest/gtest.h>
#include <map>
#include <regex>
#include <string>
#include <vector>

#include "render/backend/directional_shadow_block.h"
#include "render/backend/frame_data.h"
#include "render/frame/local_lighting.h"
#include "tests/render/shader_source/shader_test_support.h"

namespace {

using TestSupport::Shaders::find_repo_root;
using TestSupport::Shaders::read_text;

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

auto glsl_int_constant(const std::string& glsl, const std::string& name) -> int {
  std::smatch match;
  const std::regex declaration(R"(const\s+int\s+)" + name + R"(\s*=\s*([0-9]+)\s*;)");
  if (!std::regex_search(glsl, match, declaration)) {
    return -1;
  }
  return std::stoi(match[1].str());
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

} // namespace
