#include <QByteArray>
#include <QMatrix4x4>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QOpenGLFunctions>
#include <QOpenGLFunctions_3_3_Core>
#include <QString>
#include <QSurfaceFormat>
#include <QVector2D>
#include <QVector3D>
#include <QVector4D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <optional>
#include <ranges>
#include <string>
#include <vector>

#include "render/backend/directional_shadow_block.h"
#include "render/backend/frame_data.h"
#include "render/entity/classical_column.h"
#include "render/gl/shader.h"
#include "render/gl/ubo_bindings.h"
#include "scene/environment_lighting.h"
#include "tests/render/shader_source/shader_test_support.h"

namespace {

using TestSupport::Shaders::find_repo_root;
using TestSupport::Shaders::inline_shader_includes;
using TestSupport::Shaders::read_shader_with_includes;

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
                    const QVector3D& eye = {},
                    std::optional<Render::GL::CameraDepthFit> fit = std::nullopt) {
    const auto frame =
        Render::GL::pack_frame_data(view_projection, projection, eye, {}, fit);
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

TEST_F(ShaderGeometry, AerialDepthSeparatesDistantWindowsAndReconstructsTheScene) {
  Render::GL::Shader shader;
  ASSERT_TRUE(load_probe(shader, "post_composite.frag", R"(
uniform float u_range;
float camera_depth(float distance_in_view) {
  vec4 clip = soi_stable_depth(vec4(0.0, 0.0, 0.0, distance_in_view));
  return clamp(0.5 * (clip.z / clip.w) + 0.5, 0.0, 1.0);
}
void main() {
  float raw = camera_depth(u_range);
  float inset = camera_depth(u_range + 0.012);
  const float steps = 16777215.0;
  frag_color = vec4(raw, soi_linear_depth(raw),
                    round(inset * steps) - round(raw * steps), u_frame_depth.y);
}
)"));
  QOpenGLFramebufferObjectFormat format;
  format.setInternalTextureFormat(GL_RGBA32F);
  QOpenGLFramebufferObject target(8, 8, format);
  ASSERT_TRUE(target.bind());
  gl.glViewport(0, 0, 8, 8);
  shader.use();
  // A portrait flight over the harbour with the same lens used on deck.
  const Render::GL::CameraDepthFit fit{0.036F, 1006.2F, 16.02F};
  QMatrix4x4 projection;
  projection.perspective(70.0F, 9.0F / 16.0F, fit.near_plane, fit.far_plane);
  shader.set_uniform("u_depth_range", QVector2D(fit.near_plane, fit.far_plane));
  const auto at = [&](float distance) {
    shader.set_uniform("u_range", distance);
    return sample();
  };
  upload_frame(projection, &projection, {0, 1, 0}, fit);
  EXPECT_EQ(at(1.0F)[3], 0.0F);
  upload_frame(projection, &projection, {0, 23.5F, 0}, fit);
  EXPECT_GT(at(1.0F)[3], 1.0F);
  EXPECT_NEAR(at(fit.near_plane)[0], 0.0F, 1.0e-6F);
  EXPECT_NEAR(at(fit.far_plane)[0], 1.0F, 1.0e-6F);
  float last = -1.0F;
  for (const float distance : {0.037F,
                               0.1F,
                               0.5F,
                               1.0F,
                               1.8F,
                               2.0F,
                               2.5F,
                               4.0F,
                               12.0F,
                               90.0F,
                               145.0F,
                               200.0F,
                               600.0F}) {
    const auto pixel = at(distance);
    EXPECT_GT(pixel[0], last) << distance;
    EXPECT_NEAR(pixel[1], distance, 5.0e-5F * distance) << distance;
    last = pixel[0];
  }
  for (int step = 0; step < 60; ++step) {
    const float distance = 115.0F + 0.35F * static_cast<float>(step);
    EXPECT_GT(at(distance)[2], 1.0F) << "window at " << distance;
  }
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

} // namespace
