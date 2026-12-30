#include <QOpenGLFunctions_3_3_Core>

#include <gtest/gtest.h>

#include "render/backend/state_scopes.h"
#include "render/gl/render_state.h"
#include "tests/render/offscreen_gl.h"

namespace {

using Render::GL::render_state;
using Render::GL::RenderState;

class RenderStateTest : public ::testing::Test {
protected:
  void SetUp() override {
    if (!context.ready) {
      GTEST_SKIP() << "No OpenGL 3.3 context available in this environment";
    }
    driver.initializeOpenGLFunctions();
    render_state().forget();
  }
  void TearDown() override { render_state().forget(); }

  static void expect_agreement(const char* when) {
    const char* const differs = render_state().disagreement();
    EXPECT_EQ(differs, nullptr) << differs << " is not what the driver has " << when;
  }

  TestGl::OffscreenGl context;
  QOpenGLFunctions_3_3_Core driver;
};

} // namespace

TEST_F(RenderStateTest, WhatItRemembersIsWhatTheDriverHas) {
  RenderState& state = render_state();
  state.enable(GL_BLEND);
  state.set_blend_func(GL_SRC_ALPHA, GL_ONE);
  state.set_blend_equation(GL_FUNC_REVERSE_SUBTRACT);
  state.enable(GL_DEPTH_TEST);
  state.set_depth_func(GL_LEQUAL);
  state.set_depth_write(false);
  state.set_color_write(false);
  state.enable(GL_CULL_FACE);
  state.set_cull_face(GL_FRONT);
  state.set_front_face(GL_CW);
  state.set_viewport(3, 5, 17, 19);
  state.bind_framebuffer(0U);

  expect_agreement("after everything was set once");
  EXPECT_TRUE(driver.glIsEnabled(GL_BLEND));
  EXPECT_TRUE(driver.glIsEnabled(GL_CULL_FACE));

  state.disable(GL_BLEND);
  state.set_depth_write(true);
  state.set_color_write(true);
  state.set_viewport(0, 0, 8, 8);
  expect_agreement("after some of it was changed again");
  EXPECT_FALSE(driver.glIsEnabled(GL_BLEND));
}

TEST_F(RenderStateTest, SendsTheDriverNothingItAlreadyKnows) {
  RenderState& state = render_state();
  state.enable(GL_BLEND);

  // Whoever goes round the class is not noticed: that a second request is not sent is
  // the whole point, and why the raw calls are forbidden everywhere else.
  driver.glDisable(GL_BLEND);
  state.enable(GL_BLEND);

  EXPECT_FALSE(driver.glIsEnabled(GL_BLEND));
  EXPECT_STREQ(state.disagreement(), "blend");
}

TEST_F(RenderStateTest, AsksTheDriverAgainOnceItHasForgotten) {
  RenderState& state = render_state();
  state.enable(GL_BLEND);
  state.set_depth_func(GL_LESS);
  driver.glDisable(GL_BLEND);
  driver.glDepthFunc(GL_GEQUAL);

  state.forget();

  EXPECT_FALSE(state.is_enabled(GL_BLEND));
  EXPECT_EQ(state.depth_func(), static_cast<GLenum>(GL_GEQUAL));
  expect_agreement("after somebody else drew with the context");
}

TEST_F(RenderStateTest, EveryScopeLeavesTheStateAsItFoundIt) {
  RenderState& state = render_state();
  state.disable(GL_BLEND);
  state.set_blend_func(GL_ONE, GL_ZERO);
  state.set_blend_equation(GL_FUNC_ADD);
  state.enable(GL_DEPTH_TEST);
  state.set_depth_func(GL_LESS);
  state.set_depth_write(true);
  state.set_color_write(true);
  state.disable(GL_STENCIL_TEST);
  state.enable(GL_CULL_FACE);
  state.disable(GL_POLYGON_OFFSET_FILL);

  {
    const Render::GL::DepthTestScope depth_test(false);
    const Render::GL::DepthFuncScope depth_func(GL_ALWAYS);
    const Render::GL::DepthMaskScope depth_write(false);
    const Render::GL::NoColorScope no_color;
    const Render::GL::StencilScope stencil(GL_NOTEQUAL, GL_KEEP);
    const Render::GL::CullFaceScope cull(false);
    const Render::GL::PolygonOffsetScope offset(1.0F, 1.0F);
    const Render::GL::BlendScope blend;
    state.set_blend_func(GL_SRC_ALPHA, GL_ONE);
    state.set_blend_equation(GL_MAX);
    expect_agreement("inside the scopes");
    EXPECT_TRUE(driver.glIsEnabled(GL_BLEND));
    EXPECT_FALSE(driver.glIsEnabled(GL_DEPTH_TEST));
    EXPECT_TRUE(driver.glIsEnabled(GL_STENCIL_TEST));
    GLint compared = 0;
    driver.glGetIntegerv(GL_STENCIL_FUNC, &compared);
    EXPECT_EQ(compared, GL_NOTEQUAL);
  }

  expect_agreement("after the scopes");
  EXPECT_FALSE(state.is_enabled(GL_BLEND));
  EXPECT_EQ(state.blend_func(),
            (RenderState::BlendFactors{.source = GL_ONE, .destination = GL_ZERO}));
  EXPECT_EQ(state.blend_equation(), static_cast<GLenum>(GL_FUNC_ADD));
  EXPECT_TRUE(state.is_enabled(GL_DEPTH_TEST));
  EXPECT_EQ(state.depth_func(), static_cast<GLenum>(GL_LESS));
  EXPECT_TRUE(state.depth_write());
  EXPECT_TRUE(state.color_write());
  EXPECT_FALSE(state.is_enabled(GL_STENCIL_TEST));
  EXPECT_TRUE(state.is_enabled(GL_CULL_FACE));
  EXPECT_FALSE(state.is_enabled(GL_POLYGON_OFFSET_FILL));
}
