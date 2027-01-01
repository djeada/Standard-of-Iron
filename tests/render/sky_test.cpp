#include <QImage>
#include <QMatrix4x4>
#include <QOpenGLFramebufferObject>
#include <QOpenGLFunctions_3_3_Core>
#include <QVector3D>

#include <functional>
#include <gtest/gtest.h>
#include <memory>
#include <vector>

#include "render/backend/frame_data.h"
#include "render/backend/post_process_pipeline.h"
#include "render/backend/sky_box_pipeline.h"
#include "render/gl/gl_handle.h"
#include "render/gl/render_state.h"
#include "render/gl/shader_cache.h"
#include "render/gl/ubo_bindings.h"
#include "tests/render/offscreen_gl.h"

namespace {

constexpr int k_size = 64;

// A picture whose left half something solid has been drawn into.
class SkyTest : public ::testing::Test {
protected:
  void SetUp() override {
    if (!context.ready) {
      GTEST_SKIP() << "No OpenGL 3.3 context available in this environment";
    }
    driver.initializeOpenGLFunctions();
    Render::GL::render_state().forget();
    const auto load = [this](const char* name, const char* corners) {
      const QString file = QStringLiteral(":/assets/shaders/%1.%2");
      return shaders.load(QString::fromLatin1(name),
                          file.arg(QLatin1String(corners), QStringLiteral("vert")),
                          file.arg(QLatin1String(name), QStringLiteral("frag"))) !=
             nullptr;
    };
    ASSERT_TRUE(load("sky", "sky"));
    ASSERT_TRUE(load("sky_box", "sky_box"));
    ASSERT_TRUE(load("sky_box_clouds", "sky_box"));
    for (const char* const name : {"post_bright",
                                   "post_bloom_down",
                                   "post_bloom_up",
                                   "post_distance",
                                   "post_occlusion",
                                   "post_occlusion_soften",
                                   "post_composite",
                                   "post_fxaa"}) {
      ASSERT_TRUE(load(name, "post_fullscreen")) << name;
    }
    // What the light is like does not matter here, but it has to be bound.
    const std::vector<float> light(4096U, 0.5F);
    lights = Render::GL::BufferHandle::create();
    driver.glBindBuffer(GL_UNIFORM_BUFFER, lights.id());
    driver.glBufferData(GL_UNIFORM_BUFFER,
                        static_cast<GLsizeiptr>(light.size() * sizeof(float)),
                        light.data(),
                        GL_STATIC_DRAW);
    for (const GLuint block : {Render::GL::k_frame_data_binding_point,
                               Render::GL::k_environment_lighting_binding_point,
                               Render::GL::k_local_lighting_binding_point,
                               Render::GL::k_directional_shadow_binding_point}) {
      driver.glBindBufferBase(GL_UNIFORM_BUFFER, block, lights.id());
    }
    view.lookAt(eye, {0.0F, 6.0F, 10.0F}, {0.0F, 1.0F, 0.0F});
    projection.perspective(60.0F, 1.0F, 0.1F, 100.0F);

    QOpenGLFramebufferObjectFormat format;
    format.setAttachment(QOpenGLFramebufferObject::Depth);
    target = std::make_unique<QOpenGLFramebufferObject>(k_size, k_size, format);
    Render::GL::render_state().bind_framebuffer(target->handle());
    Render::GL::render_state().set_viewport(0, 0, k_size, k_size);
    driver.glClearColor(1.0F, 0.0F, 1.0F, 1.0F);
    driver.glClearDepth(1.0);
    driver.glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    driver.glEnable(GL_SCISSOR_TEST);
    driver.glScissor(0, 0, k_size / 2, k_size);
    driver.glClearColor(0.0F, 1.0F, 0.0F, 1.0F);
    driver.glClearDepth(0.5);
    driver.glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    driver.glDisable(GL_SCISSOR_TEST);
    driver.glClearDepth(1.0);

    std::vector<float> depth(static_cast<std::size_t>(k_size) * k_size, 1.0F);
    for (std::size_t i = 0; i < depth.size(); ++i) {
      depth[i] = i % k_size < k_size / 2U ? 0.5F : 1.0F;
    }
    half_covered = Render::GL::TextureHandle::create();
    driver.glBindTexture(GL_TEXTURE_2D, half_covered.id());
    driver.glTexImage2D(GL_TEXTURE_2D,
                        0,
                        GL_DEPTH_COMPONENT32F,
                        k_size,
                        k_size,
                        0,
                        GL_DEPTH_COMPONENT,
                        GL_FLOAT,
                        depth.data());
    driver.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    driver.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    driver.glBindTexture(GL_TEXTURE_2D, 0);
  }
  void TearDown() override { Render::GL::render_state().forget(); }

  void expect_sky_on_the_empty_half_only() {
    const QImage picture = target->toImage();
    for (int y = 0; y < k_size; y += 7) {
      EXPECT_EQ(picture.pixelColor(k_size / 4, y), QColor(0, 255, 0)) << "row " << y;
      EXPECT_NE(picture.pixelColor(k_size * 3 / 4, y), QColor(255, 0, 255))
          << "row " << y;
    }
    EXPECT_EQ(driver.glGetError(), static_cast<GLenum>(GL_NO_ERROR));
  }

  void expect_shade_beside_the_slab(const QMatrix4x4& lens,
                                    float near_plane,
                                    float far_plane,
                                    const std::function<double(double)>& depth);

  TestGl::OffscreenGl context;
  QOpenGLFunctions_3_3_Core driver;
  Render::GL::ShaderCache shaders;
  Render::GL::BufferHandle lights;
  const QVector3D eye{0.0F, 2.0F, 0.0F};
  QMatrix4x4 view;
  QMatrix4x4 projection;
  std::unique_ptr<QOpenGLFramebufferObject> target;
  // The same as a depth picture that a shader can read.
  Render::GL::TextureHandle half_covered;
};

} // namespace

TEST_F(SkyTest, TheSkyLeavesWhatStandsInFrontOfItAlone) {
  Render::GL::BackendPipelines::PostProcessPipeline pipeline(&shaders);
  ASSERT_TRUE(pipeline.initialize());

  const auto view_proj = projection * view;
  pipeline.set_atmosphere(view_proj, view_proj.inverted(), eye, 0.0F, 100.0F, 0.0F);
  pipeline.draw_sky();

  expect_sky_on_the_empty_half_only();
}

TEST_F(SkyTest, SoDoTheCloudsOfTheCommanderView) {
  Render::GL::BackendPipelines::SkyBoxPipeline pipeline(&shaders);
  ASSERT_TRUE(pipeline.initialize());

  pipeline.draw(view,
                projection,
                {.size = {k_size, k_size}, .depth = half_covered.id()},
                0.0F,
                1.0F);

  expect_sky_on_the_empty_half_only();
}

// A slab stands a little before a flat backdrop, and the sky is open above both.
// A slab stands before a wall twenty metres away, with the sky above both.
void SkyTest::expect_shade_beside_the_slab(const QMatrix4x4& lens,
                                           float near_plane,
                                           float far_plane,
                                           const std::function<double(double)>& depth) {
  Render::GL::BackendPipelines::PostProcessPipeline pipeline(&shaders);
  ASSERT_TRUE(pipeline.initialize());
  constexpr int k_side = 4 * k_size;
  const QMatrix4x4 view_proj = lens * view;
  pipeline.set_depth_range(near_plane, far_plane);
  pipeline.set_atmosphere(view_proj, view_proj.inverted(), eye, 500.0F, 1000.0F, 0.0F);
  const auto block = Render::GL::pack_frame_data(view_proj, &lens, eye, {});
  const auto frame = Render::GL::BufferHandle::create();
  driver.glBindBuffer(GL_UNIFORM_BUFFER, frame.id());
  driver.glBufferData(GL_UNIFORM_BUFFER,
                      static_cast<GLsizeiptr>(sizeof(block)),
                      block.data(),
                      GL_STATIC_DRAW);
  driver.glBindBufferBase(
      GL_UNIFORM_BUFFER, Render::GL::k_frame_data_binding_point, frame.id());

  const auto fill = [&](int x, int y, int width, int height, double metres) {
    driver.glScissor(x, y, width, height);
    driver.glClearDepth(depth(metres));
    driver.glClear(GL_DEPTH_BUFFER_BIT);
  };
  const auto shoot = [&](bool shade) {
    QOpenGLFramebufferObject picture(k_side, k_side);
    Render::GL::render_state().bind_framebuffer(picture.handle());
    Render::GL::render_state().set_viewport(0, 0, k_side, k_side);
    pipeline.set_passes(
        {.bloom = false, .godrays = false, .ambient_occlusion = shade, .fxaa = false});
    EXPECT_TRUE(pipeline.begin_scene(k_side, k_side));
    driver.glClearColor(0.3F, 0.3F, 0.3F, 1.0F);
    driver.glClear(GL_COLOR_BUFFER_BIT);
    driver.glEnable(GL_SCISSOR_TEST);
    fill(0, 0, k_side, k_side, far_plane);
    fill(0, 0, k_side, k_side * 3 / 4, 20.0);
    // Shade reaches a metre at this distance and fades on the way.
    fill(0, 0, k_side / 2, k_side * 3 / 4, 19.65);
    driver.glDisable(GL_SCISSOR_TEST);
    driver.glClearDepth(1.0);
    pipeline.resolve_scene();
    return picture.toImage().convertToFormat(QImage::Format_RGB888);
  };
  const QImage plain = shoot(false);
  const QImage shaded = shoot(true);
  const auto darker = [&](int x, int y) {
    const QPoint at(x, k_side - 1 - y);
    return qGray(plain.pixel(at)) - qGray(shaded.pixel(at));
  };

  EXPECT_GT(darker(k_side / 2 + 2, k_side / 3), 8) << "right beside the slab";
  EXPECT_LE(darker(k_side - 20, k_side / 3), 1) << "out on the open backdrop";
  EXPECT_LE(darker(k_side / 4, k_side / 3), 1) << "on the face of the slab";
  for (int x = 4; x < k_side; x += 9) {
    EXPECT_EQ(darker(x, k_side * 3 / 4 + 3), 0) << "in the sky, column " << x;
  }
  EXPECT_EQ(driver.glGetError(), static_cast<GLenum>(GL_NO_ERROR));
}

TEST_F(SkyTest, WhatStandsOutShadesWhatIsBesideItButNotTheSky) {
  constexpr float k_near = 0.5F;
  constexpr float k_far = 200.0F;
  QMatrix4x4 lens;
  lens.perspective(60.0F, 1.0F, k_near, k_far);
  expect_shade_beside_the_slab(lens, k_near, k_far, [](double metres) {
    return (k_far * (metres - k_near)) / (metres * (k_far - k_near));
  });
}

TEST_F(SkyTest, AFlatViewIsShadedInTheSameWay) {
  constexpr float k_near = 0.5F;
  constexpr float k_far = 200.0F;
  // As wide as the other lens sees at the wall, with the camera out of its middle.
  QMatrix4x4 lens;
  lens.ortho(-9.5F, 13.5F, -11.5F, 11.5F, k_near, k_far);
  expect_shade_beside_the_slab(lens, k_near, k_far, [](double metres) {
    return (metres - k_near) / (k_far - k_near);
  });
}
