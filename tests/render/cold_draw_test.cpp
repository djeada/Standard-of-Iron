#include <QOpenGLFunctions_3_3_Core>

#include <algorithm>
#include <cstdint>
#include <gtest/gtest.h>
#include <ranges>

#include "render/gl/draw_tally.h"
#include "render/gl/gl_handle.h"
#include "render/gl/render_state.h"
#include "render/gl/shader.h"
#include "render/profiling/asset_counters.h"
#include "tests/render/offscreen_gl.h"

namespace {

using Render::GL::render_state;
using Render::GL::Shader;
using Render::Profiling::asset_counters;
using Render::Profiling::AssetCounter;

// A driver may finish a program only when it first draws with it, and again when it
// first blends: tens of milliseconds that belong behind the loading screen.
class ColdDrawTest : public ::testing::Test {
protected:
  void SetUp() override {
    if (!context.ready) {
      GTEST_SKIP() << "No OpenGL 3.3 context available in this environment";
    }
    driver.initializeOpenGLFunctions();
    render_state().forget();
    asset_counters().reset();
    vao = Render::GL::VertexArrayHandle::create();
    ASSERT_TRUE(shader.load_from_source(
        QStringLiteral("#version 330 core\nvoid main() { gl_Position = vec4(0.0); }"),
        QStringLiteral("#version 330 core\nout vec4 color;\n"
                       "void main() { color = vec4(1.0); }")));
  }
  void TearDown() override {
    asset_counters().reset();
    render_state().forget();
  }

  void draw() {
    shader.use();
    driver.glBindVertexArray(vao.id());
    driver.glDrawArrays(GL_TRIANGLES, 0, 3);
    Render::GL::tally_draw(3U);
  }
  static auto cold_draws() -> std::uint64_t {
    return asset_counters().total(AssetCounter::ColdDraw);
  }

  [[nodiscard]] auto is_cold() -> bool {
    return std::ranges::count(Shader::never_drawn(), &shader) != 0;
  }

  TestGl::OffscreenGl context;
  QOpenGLFunctions_3_3_Core driver;
  Render::GL::VertexArrayHandle vao;
  Shader shader;
};

} // namespace

TEST_F(ColdDrawTest, AProgramDrawnBehindTheLoadingScreenIsWarm) {
  asset_counters().mark_load_barrier();
  asset_counters().set_loading_screen_up(true);
  draw();
  asset_counters().set_loading_screen_up(false);
  draw();

  EXPECT_EQ(cold_draws(), 0U);
  EXPECT_EQ(asset_counters().post_barrier_asset_work(), 0U);
}

TEST_F(ColdDrawTest, AProgramFirstDrawnDuringPlayIsCountedOnce) {
  asset_counters().mark_load_barrier();
  draw();
  draw();

  EXPECT_EQ(cold_draws(), 1U);
  EXPECT_GE(asset_counters().post_barrier_asset_work(), 1U);
}

TEST_F(ColdDrawTest, TheFirstBlendedDrawCountsForItself) {
  draw();
  asset_counters().mark_load_barrier();
  render_state().enable(GL_BLEND);
  draw();

  EXPECT_EQ(cold_draws(), 1U);
}

// The loading screen asks for these last, so that no program can be forgotten.
TEST_F(ColdDrawTest, AProgramIsKnownToBeColdUntilSomethingIsDrawnWithIt) {
  EXPECT_TRUE(is_cold());
  shader.use();
  EXPECT_TRUE(is_cold()) << "using it alone finishes nothing";
  draw();
  EXPECT_FALSE(is_cold());

  ASSERT_TRUE(shader.reload());
  EXPECT_TRUE(is_cold()) << "a program that was compiled anew starts over";
}
