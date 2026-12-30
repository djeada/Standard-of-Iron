#include <QOpenGLFramebufferObject>
#include <QOpenGLFunctions_3_3_Core>
#include <QOpenGLShaderProgram>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <numeric>
#include <set>
#include <utility>
#include <vector>

#include "render/backend/building_upload.h"
#include "render/backend/mesh_instancing_pipeline.h"
#include "render/gl/frame_stream.h"
#include "render/profiling/asset_counters.h"
#include "tests/render/offscreen_gl.h"

namespace {

using Render::GL::FrameStream;
using Render::Profiling::AssetCounter;

auto counted(AssetCounter counter) -> std::uint64_t {
  return Render::Profiling::asset_counters().total(counter);
}

auto numbers(std::size_t count, std::uint32_t first) -> std::vector<std::uint32_t> {
  std::vector<std::uint32_t> values(count);
  std::iota(values.begin(), values.end(), first);
  return values;
}

class FrameStreamTest : public ::testing::Test {
protected:
  void SetUp() override {
    if (!context.ready) {
      GTEST_SKIP() << "No OpenGL 3.3 context available in this environment";
    }
    gl.initializeOpenGLFunctions();
    ASSERT_TRUE(stream.initialize());
  }
  void TearDown() override { stream.shutdown(); }

  auto write(const std::vector<std::uint32_t>& values) -> FrameStream::Place {
    return stream.write(values.data(), values.size() * sizeof(std::uint32_t));
  }
  auto read(FrameStream::Place place, std::size_t count) -> std::vector<std::uint32_t> {
    std::vector<std::uint32_t> values(count);
    gl.glBindBuffer(GL_ARRAY_BUFFER, place.buffer);
    gl.glGetBufferSubData(GL_ARRAY_BUFFER,
                          static_cast<GLintptr>(place.offset),
                          static_cast<GLsizeiptr>(count * sizeof(std::uint32_t)),
                          values.data());
    return values;
  }

  TestGl::OffscreenGl context;
  QOpenGLFunctions_3_3_Core gl;
  FrameStream stream;
};

} // namespace

TEST_F(FrameStreamTest, EveryPieceArrivesAndKeepsItsPlace) {
  stream.begin_frame();
  const auto first = numbers(1000U, 7U);
  const auto second = numbers(3U, 5000U);
  const auto third = numbers(400U, 9000U);
  const auto first_place = write(first);
  const auto second_place = write(second);
  const auto third_place = write(third);

  EXPECT_EQ(read(first_place, first.size()), first);
  EXPECT_EQ(read(second_place, second.size()), second);
  EXPECT_EQ(read(third_place, third.size()), third);
  EXPECT_EQ(third_place.offset % 16U, 0U);
  EXPECT_FALSE(stream.write(nullptr, 16U));
  EXPECT_FALSE(stream.write(first.data(), 0U));
  EXPECT_EQ(gl.glGetError(), static_cast<GLenum>(GL_NO_ERROR));
}

TEST_F(FrameStreamTest, BuildingRetriesUploadAndSwitchesInstanceLayouts) {
  using namespace Render::GL;
  using Pipeline = BackendPipelines::MeshInstancingPipeline;
  using Pass = Pipeline::BuildingPass;
  Pipeline pipeline(stream);
  ASSERT_TRUE(pipeline.initialize());
  MergedBuildingMesh mesh;
  mesh.vertices = {{{-1, -1, 0}}, {{3, -1, 0}}, {{-1, 3, 0}}};
  ASSERT_FALSE(pipeline.ensure_merged_uploaded(mesh));
  mesh.indices = {0, 1, 2};
  mesh.levels = DetailLevels(3U);
  ASSERT_TRUE(pipeline.ensure_merged_uploaded(mesh));

  // Only the second instance covers the pixel. Read both ends of the transform
  // and the final colour attribute to catch a stale stride or a disabled slot.
  QOpenGLFramebufferObject target(1, 1);
  ASSERT_TRUE(target.bind());
  gl.glViewport(0, 0, 1, 1);
  QOpenGLShaderProgram program;
  ASSERT_TRUE(
      program.addShaderFromSourceCode(QOpenGLShader::Vertex, R"(#version 330 core
    layout(location = 0) in vec3 position;
    layout(location = 3) in vec4 first;
    layout(location = 5) in vec4 last;
    layout(location = 10) in vec4 palette;
    out vec3 value;
    void main() {
      gl_Position = gl_InstanceID == 0 ? vec4(2.0) : vec4(position, 1.0);
      value = vec3(first.w, last.w, palette.x);
    })"));
  ASSERT_TRUE(
      program.addShaderFromSourceCode(QOpenGLShader::Fragment, R"(#version 330 core
    in vec3 value;
    out vec4 result;
    void main() { result = vec4(value, 1.0); })"));
  ASSERT_TRUE(program.link());
  ASSERT_TRUE(program.bind());

  stream.begin_frame();
  std::array<BuildingInstanceGpu, 2> color{};
  color[1].model_col0[3] = 1.0F;
  color[1].palette3[0] = 1.0F;
  std::array<BuildingShadowInstance, 2> shadow{};
  shadow[1][11] = 1.0F;
  const auto draw = [&](Pass pass, const auto& rows) {
    gl.glClear(GL_COLOR_BUFFER_BIT);
    const auto place = stream.write(rows.data(), sizeof(rows));
    ASSERT_TRUE(pipeline.draw_merged(
        mesh, place, rows.size(), {.index_count = 3U, .closed_count = 3U}, pass));
    std::array<GLubyte, 4> pixel{};
    gl.glReadPixels(0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
    EXPECT_EQ(pixel[0], pass == Pass::Color ? 255 : 0);
    EXPECT_EQ(pixel[1], pass == Pass::Shadow ? 255 : 0);
    if (pass == Pass::Color) {
      EXPECT_EQ(pixel[2], 255);
    }
    EXPECT_EQ(gl.glGetError(), static_cast<GLenum>(GL_NO_ERROR));
  };
  draw(Pass::Color, color);
  draw(Pass::Shadow, shadow);
  draw(Pass::Color, color);
  stream.end_frame();
  program.release();
  target.release();
}

TEST_F(FrameStreamTest, AFrameNeverWritesWhatTheCardMayStillRead) {
  std::vector<std::pair<unsigned int, unsigned int>> used;
  for (int frame = 0; frame < 9; ++frame) {
    stream.begin_frame();
    const auto values = numbers(64U, static_cast<std::uint32_t>(frame));
    used.emplace_back(write(values).buffer,
                      stream.write_texels(values.data(), 256U).floats);
    stream.end_frame();
  }
  for (std::size_t frame = FrameStream::k_turns; frame < used.size(); ++frame) {
    for (std::size_t back = 1; back < FrameStream::k_turns; ++back) {
      EXPECT_NE(used[frame].first, used[frame - back].first);
      EXPECT_NE(used[frame].second, used[frame - back].second);
    }
    EXPECT_EQ(used[frame], used[frame - FrameStream::k_turns]);
  }
}

// A card that is asked for memory stops drawing until it has found and cleared it.
TEST_F(FrameStreamTest, AskingForMemoryIsOverBeforeTheFirstFrame) {
  const auto buildings = numbers(75'000U, 0U);
  const auto creatures = numbers(350'000U, 0U);
  const std::uint64_t asked = counted(AssetCounter::GlBufferStorageBytes);
  const std::uint64_t created = counted(AssetCounter::GlBufferCreated);
  for (int frame = 0; frame < 200; ++frame) {
    stream.begin_frame();
    EXPECT_TRUE(stream.write_texels(creatures.data(), creatures.size() * 4U));
    for (int piece = 0; piece < 3; ++piece) {
      EXPECT_TRUE(write(buildings));
    }
    stream.end_frame();
  }
  EXPECT_EQ(counted(AssetCounter::GlBufferStorageBytes), asked);
  EXPECT_EQ(counted(AssetCounter::GlBufferCreated), created);
}

TEST_F(FrameStreamTest, AFrameOfUnusualSizeIsPaidForOnce) {
  const auto huge = numbers(1'000'000U, 3U);
  const auto small = numbers(16U, 0U);
  const auto play = [&] {
    for (std::size_t frame = 0; frame < FrameStream::k_turns; ++frame) {
      stream.begin_frame();
      (void)write(small);
      const auto place = write(huge);
      ASSERT_TRUE(place);
      EXPECT_EQ(read(place, huge.size()), huge);
      EXPECT_TRUE(stream.write_texels(huge.data(), huge.size() * 4U));
      stream.end_frame();
    }
  };
  play();
  const std::uint64_t asked = counted(AssetCounter::GlBufferStorageBytes);
  play();
  play();
  EXPECT_EQ(counted(AssetCounter::GlBufferStorageBytes), asked);
}

TEST_F(FrameStreamTest, ShadersSeeTexelsAsFloatsAndAsShares) {
  stream.begin_frame();
  const std::vector<float> values{0.25F, 0.5F, 0.75F, 1.0F, 2.0F, 3.0F, 4.0F, 5.0F};
  const auto texels = stream.write_texels(values.data(), values.size() * sizeof(float));
  ASSERT_TRUE(texels);
  EXPECT_NE(texels.floats, texels.shares);
  const auto format_of = [&](unsigned int texture) {
    GLint format = 0;
    gl.glBindTexture(GL_TEXTURE_BUFFER, texture);
    gl.glGetTexLevelParameteriv(
        GL_TEXTURE_BUFFER, 0, GL_TEXTURE_INTERNAL_FORMAT, &format);
    gl.glBindTexture(GL_TEXTURE_BUFFER, 0);
    return format;
  };
  EXPECT_EQ(format_of(texels.floats), GL_RGBA32F);
  EXPECT_EQ(format_of(texels.shares), GL_RGBA16);

  // The next one of the same frame must not take its place.
  const auto more = stream.write_texels(values.data(), 16U);
  EXPECT_NE(more.floats, texels.floats);
  EXPECT_FALSE(stream.write_texels(values.data(), stream.max_texel_bytes() + 1U))
      << "a shader would not see all of it";
}
