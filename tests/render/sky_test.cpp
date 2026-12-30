#include <QImage>
#include <QMatrix4x4>
#include <QOpenGLFramebufferObject>
#include <QOpenGLFunctions_3_3_Core>
#include <QVector3D>

#include <gtest/gtest.h>
#include <memory>
#include <vector>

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
    for (const char* const name : {"post_bright",
                                   "post_bloom_down",
                                   "post_bloom_up",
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

  TestGl::OffscreenGl context;
  QOpenGLFunctions_3_3_Core driver;
  Render::GL::ShaderCache shaders;
  Render::GL::BufferHandle lights;
  const QVector3D eye{0.0F, 2.0F, 0.0F};
  QMatrix4x4 view;
  QMatrix4x4 projection;
  std::unique_ptr<QOpenGLFramebufferObject> target;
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

  pipeline.draw(view, projection, 0.0F, 1.0F);

  expect_sky_on_the_empty_half_only();
}
