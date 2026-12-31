#include <filesystem>
#include <gtest/gtest.h>
#include <regex>
#include <string>
#include <vector>

#include "tests/render/shader_source/shader_test_support.h"

namespace {

using TestSupport::Shaders::find_repo_root;
using TestSupport::Shaders::parse_glsl_float;
using TestSupport::Shaders::read_text;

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

} // namespace
