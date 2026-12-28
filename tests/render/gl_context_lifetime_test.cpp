#include <QCoreApplication>
#include <QImage>
#include <QOpenGLFunctions>
#include <QOpenGLFunctions_3_3_Core>
#include <QProcess>
#include <QTemporaryDir>

#include <array>
#include <gtest/gtest.h>
#include <memory>
#include <set>
#include <utility>
#include <vector>

#include "render/geom/instance_block.h"
#include "render/geom/mesh.h"
#include "render/geom/rigged_mesh.h"
#include "render/geom/texture_image.h"
#include "render/gl/gl_lifetime.h"
#include "render/gl/instance_buffer_table.h"
#include "render/gl/mesh_gpu_table.h"
#include "render/gl/resources.h"
#include "render/gl/rigged_mesh_gpu_table.h"
#include "render/gl/shader.h"
#include "render/gl/texture.h"
#include "render/gl/texture_table.h"
#include "tests/render/offscreen_gl.h"

namespace {

using TestGl::OffscreenGl;

const char* k_vertex = R"(#version 330 core
layout(location = 0) in vec3 a_position;
void main() { gl_Position = vec4(a_position, 1.0); }
)";

const char* k_fragment = R"(#version 330 core
out vec4 frag_color;
void main() { frag_color = vec4(1.0); }
)";

auto bound_vertex_array(OffscreenGl& gl) -> GLint {
  GLint name = 0;
  gl.context.functions()->glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &name);
  return name;
}

} // namespace

TEST(GlContextLifetime, BuildingPreviewReadsBackEachFrameBeforeContextTeardown) {
  if (qEnvironmentVariableIntValue("SOI_REQUIRE_GL") == 0) {
    GTEST_SKIP() << "Run the standalone preview in the GL lane";
  }

  const auto exe = QCoreApplication::applicationDirPath() + "/building_preview";
  // Each process builds the full shader backend. A cold Mesa cache can take
  // over a minute before the first tile is ready on a shared runner.
  constexpr int k_preview_timeout_ms = 180'000;
  for (bool catalog : {false, true}) {
    SCOPED_TRACE(catalog ? "catalog" : "assembled");
    QTemporaryDir output;
    ASSERT_TRUE(output.isValid());
    QStringList args{"--shaders", "--states", "--only", "roman_temple"};
    if (catalog) {
      args << "--catalog";
    }
    args << "--tile" << "128" << output.path();
    QProcess preview;
    preview.setProcessChannelMode(QProcess::MergedChannels);
    preview.start(exe, args);
    ASSERT_TRUE(preview.waitForStarted()) << preview.errorString().toStdString();
    if (!preview.waitForFinished(k_preview_timeout_ms)) {
      const auto error = preview.errorString();
      preview.kill();
      preview.waitForFinished();
      FAIL() << error.toStdString() << "\n" << preview.readAll().toStdString();
    }
    ASSERT_EQ(preview.exitStatus(), QProcess::NormalExit)
        << preview.readAll().toStdString();
    ASSERT_EQ(preview.exitCode(), 0) << preview.readAll().toStdString();

    QImage previous;
    for (const auto* state : {"intact", "damaged", "destroyed"}) {
      SCOPED_TRACE(state);
      const auto name = QStringLiteral("roman_temple_%1.png").arg(state);
      const QImage tile(output.filePath(name));
      ASSERT_EQ(tile.size(), QSize(128, 128));
      std::set<QRgb> colors;
      for (int y = 0; y < tile.height(); y += 4) {
        for (int x = 0; x < tile.width(); x += 4) {
          colors.insert(tile.pixel(x, y));
        }
      }
      EXPECT_GT(colors.size(), 8U) << "The shader pass returned a blank frame";
      EXPECT_NE(tile, previous) << "The previous damage state was read back twice";
      previous = tile;
    }
  }
}

TEST(GlContextLifetime, GlDestructionWithoutCurrentContextNeverCallsGl) {
  OffscreenGl gl;
  if (!gl.ready) {
    GTEST_SKIP() << "No OpenGL 3.3 context available in this environment";
  }

  auto texture = std::make_unique<Render::GL::Texture>();
  ASSERT_TRUE(texture->create_empty(4, 4));
  auto shader = std::make_unique<Render::GL::Shader>();
  ASSERT_TRUE(shader->load_from_source(QString::fromLatin1(k_vertex),
                                       QString::fromLatin1(k_fragment)));
  auto resources = std::make_unique<Render::GL::ResourceManager>();
  ASSERT_TRUE(resources->initialize());
  ASSERT_NE(resources->wear_volume(), 0U);

  gl.context.doneCurrent();
  ASSERT_FALSE(Render::GL::gl_objects_can_be_released());

  const std::size_t before = Render::GL::deferred_gl_delete_count();
  texture.reset();
  shader.reset();
  resources.reset();

  constexpr std::size_t k_resource_manager_names = 2U + 1U;
  EXPECT_EQ(Render::GL::deferred_gl_delete_count(),
            before + 2U + k_resource_manager_names)
      << "an object destroyed without its context either called GL or leaked its "
         "name instead of deferring it";

  ASSERT_TRUE(gl.context.makeCurrent(&gl.surface));
  Render::GL::drain_deferred_gl_deletes();
  EXPECT_LE(Render::GL::deferred_gl_delete_count(), before);
}

TEST(GlContextLifetime, ResourceManagerReleasesWearVolume) {
  OffscreenGl gl;
  if (!gl.ready) {
    GTEST_SKIP() << "No OpenGL 3.3 context available in this environment";
  }
  QOpenGLFunctions_3_3_Core fn;
  fn.initializeOpenGLFunctions();

  unsigned int wear = 0U;
  {
    Render::GL::ResourceManager resources;
    ASSERT_TRUE(resources.initialize());
    wear = resources.wear_volume();
    ASSERT_NE(wear, 0U);
    ASSERT_EQ(fn.glIsTexture(wear), GL_TRUE);
  }
  EXPECT_EQ(fn.glIsTexture(wear), GL_FALSE) << "the 3D wear texture leaked";
}

TEST(GlContextLifetime, EachMeshTableUploadsItsOwnCopyOfASharedMesh) {
  OffscreenGl first;
  if (!first.ready) {
    GTEST_SKIP() << "No OpenGL 3.3 context available in this environment";
  }
  auto mesh = Render::GL::create_quad_mesh();
  auto first_table = std::make_unique<Render::GL::MeshGpuTable>();
  ASSERT_TRUE(first_table->bind(*mesh));
  first_table->unbind();
  first.context.doneCurrent();

  OffscreenGl second;
  if (!second.ready) {
    GTEST_SKIP() << "No second OpenGL context available in this environment";
  }
  ASSERT_NE(first.context.shareGroup(), second.context.shareGroup());
  auto second_table = std::make_unique<Render::GL::MeshGpuTable>();
  ASSERT_TRUE(second_table->bind(*mesh))
      << "a second renderer could not draw a mesh the first one already uploaded";
  QOpenGLFunctions_3_3_Core second_fn;
  second_fn.initializeOpenGLFunctions();
  GLint bound = 0;
  second_fn.glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &bound);
  EXPECT_EQ(second_fn.glIsVertexArray(static_cast<GLuint>(bound)), GL_TRUE);
  second_table->unbind();
  EXPECT_EQ(first_table->size(), 1U);
  EXPECT_EQ(second_table->size(), 1U);

  second_table.reset();
  ASSERT_TRUE(first.context.makeCurrent(&first.surface));
  first_table.reset();
  Render::GL::drain_deferred_gl_deletes();
}

TEST(GlContextLifetime, ATableDropsTheCopyOfADestroyedMesh) {
  OffscreenGl gl;
  if (!gl.ready) {
    GTEST_SKIP() << "No OpenGL 3.3 context available in this environment";
  }
  Render::GL::MeshGpuTable table;
  {
    auto mesh = Render::GL::create_quad_mesh();
    ASSERT_TRUE(table.prewarm(*mesh));
    EXPECT_EQ(table.size(), 1U);
  }
  table.collect_retired();
  EXPECT_EQ(table.size(), 0U) << "the GPU copy of a destroyed mesh was kept";
}

TEST(GlContextLifetime, ATextureTableUploadsAnImageOnceAndDropsItWithTheImage) {
  OffscreenGl gl;
  if (!gl.ready) {
    GTEST_SKIP() << "No OpenGL 3.3 context available in this environment";
  }
  Render::GL::TextureTable table;
  {
    Render::GL::TextureImage image;
    image.reset(4, 4, Render::GL::TextureImage::Format::Rgba8);
    Render::GL::Texture* first = table.resolve(&image);
    ASSERT_NE(first, nullptr);
    EXPECT_EQ(first->get_width(), 4);
    EXPECT_EQ(table.resolve(&image), first)
        << "an unchanged image must keep its texture";

    const std::array<unsigned char, 4> red{255, 0, 0, 255};
    image.update_region({1, 1, 1, 1}, red.data());
    EXPECT_EQ(table.resolve(&image), first) << "a region update reuses the texture";

    image.reset(8, 2, Render::GL::TextureImage::Format::Rgba8);
    Render::GL::Texture* resized = table.resolve(&image);
    ASSERT_NE(resized, nullptr);
    EXPECT_EQ(resized->get_width(), 8);
    EXPECT_EQ(table.size(), 1U);
  }
  table.collect_retired();
  EXPECT_EQ(table.size(), 0U) << "the texture of a destroyed image was kept";
}

TEST(GlContextLifetime, AnInstanceTableReuploadsOnlyWhenTheBlockChanges) {
  OffscreenGl gl;
  if (!gl.ready) {
    GTEST_SKIP() << "No OpenGL 3.3 context available in this environment";
  }
  Render::GL::InstanceBufferTable table;
  {
    Render::GL::InstanceBlock block;
    EXPECT_EQ(table.resolve(&block), nullptr) << "an empty block has nothing to draw";
    block.reserve_bytes(64);
    ASSERT_TRUE(table.prewarm(block));
    Render::GL::Buffer* buffer = table.resolve(&block);
    ASSERT_NE(buffer, nullptr);
    EXPECT_GE(buffer->size_bytes(), 64U);

    const std::vector<float> values{1.0F, 2.0F, 3.0F, 4.0F};
    block.assign(values);
    EXPECT_EQ(table.resolve(&block), buffer) << "a reserved block updates in place";
    EXPECT_EQ(table.size(), 1U);
  }
  table.collect_retired();
  EXPECT_EQ(table.size(), 0U) << "the buffer of a destroyed block was kept";
}

TEST(GlContextLifetime, ARiggedMeshTableUploadsOnceAndDropsTheCopyWithTheMesh) {
  OffscreenGl gl;
  if (!gl.ready) {
    GTEST_SKIP() << "No OpenGL 3.3 context available in this environment";
  }
  Render::GL::RiggedMeshGpuTable table;
  {
    std::vector<Render::GL::RiggedVertex> vertices(3);
    for (auto& vertex : vertices) {
      vertex.bone_weights = {1.0F, 0.0F, 0.0F, 0.0F};
    }
    const Render::GL::RiggedMesh mesh(std::move(vertices), {0U, 1U, 2U});
    ASSERT_TRUE(table.ensure(mesh));
    ASSERT_TRUE(table.bind(mesh));
    const GLint uploaded = bound_vertex_array(gl);
    EXPECT_NE(uploaded, 0);
    ASSERT_TRUE(table.ensure(mesh));
    ASSERT_TRUE(table.bind(mesh));
    EXPECT_EQ(bound_vertex_array(gl), uploaded)
        << "a second ensure must reuse the uploaded copy";
    EXPECT_EQ(table.size(), 1U);
  }
  table.collect_retired();
  EXPECT_EQ(table.size(), 0U) << "the GPU copy of a destroyed rigged mesh was kept";
}
