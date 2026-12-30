#include <QOpenGLFunctions_3_3_Core>
#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <memory>
#include <ranges>
#include <vector>

#include "render/backend/backend.h"
#include "render/frame/draw_commands.h"
#include "render/frame/draw_queue.h"
#include "render/geom/mesh.h"
#include "scene/camera.h"
#include "tests/render/offscreen_gl.h"

namespace {

using namespace Render::GL;

constexpr int k_size = 192;

// The strip along the rim of a paved road ends, at the latest, at 0.825 of it.
constexpr float k_just_solid = 0.83F;
constexpr float k_not_quite_solid = 0.82F;

// A meadow with a hill on the near side.
auto ground_height(float x, float z) -> float {
  const float dx = x + 6.0F;
  const float dz = z - 4.0F;
  return 4.0F * std::exp(-(dx * dx + dz * dz) / 14.0F);
}

template <typename Height>
auto sheet(float x0,
           float z0,
           float x1,
           float z1,
           int steps,
           float along_the_rim,
           const Height& height) -> std::unique_ptr<Mesh> {
  std::vector<Vertex> vertices;
  std::vector<unsigned int> indices;
  for (int row = 0; row <= steps; ++row) {
    for (int column = 0; column <= steps; ++column) {
      const float u = static_cast<float>(column) / static_cast<float>(steps);
      const float v = static_cast<float>(row) / static_cast<float>(steps);
      const float x = std::lerp(x0, x1, u);
      const float z = std::lerp(z0, z1, v);
      constexpr float k_step = 0.1F;
      const QVector3D normal = QVector3D(height(x - k_step, z) - height(x + k_step, z),
                                         2.0F * k_step,
                                         height(x, z - k_step) - height(x, z + k_step))
                                   .normalized();
      vertices.push_back(
          {.position = {x, height(x, z), z},
           .normal = {normal.x(), normal.y(), normal.z()},
           .tex_coord = {along_the_rim > 0.0F ? v : 0.0F, along_the_rim}});
      if (row < steps && column < steps) {
        const auto at = static_cast<unsigned int>(row * (steps + 1) + column);
        const auto below = at + static_cast<unsigned int>(steps) + 1U;
        indices.insert(indices.end(), {at, below, at + 1U, at + 1U, below, below + 1U});
      }
    }
  }
  return std::make_unique<Mesh>(vertices, indices);
}

class GroundUnderRoads : public ::testing::Test {
protected:
  struct Shot {
    std::vector<float> colors;
    // The pixels that the road has marked.
    std::ptrdiff_t marked{0};
  };

  void SetUp() override {
    if (!context.ready) {
      GTEST_SKIP() << "No OpenGL 3.3 context available in this environment";
    }
    gl.initializeOpenGLFunctions();
    backend = std::make_unique<Backend>();
    if (!backend->initialize()) {
      GTEST_SKIP() << "Backend could not initialise here";
    }
    backend->set_viewport(k_size, k_size);
    backend->set_clear_color(1.0F, 0.0F, 1.0F, 1.0F);
  }
  void TearDown() override { backend.reset(); }

  auto shoot(float along_the_rim) -> Shot {
    const auto meadow = sheet(-40.0F, -40.0F, 40.0F, 40.0F, 80, 0.0F, ground_height);
    const auto road =
        sheet(-30.0F, -9.0F, 30.0F, -1.0F, 60, along_the_rim, [](float x, float z) {
          return ground_height(x, z) + 0.02F;
        });
    DrawQueue queue;
    TerrainSurfaceCmd ground;
    ground.mesh = meadow.get();
    queue.submit(ground);
    TerrainFeatureCmd paving;
    paving.mesh = road.get();
    paving.kind = LinearFeatureKind::Road;
    paving.road_surface_kind = RoadSurfaceKind::Paved;
    paving.color = {0.5F, 0.49F, 0.46F};
    paving.alpha = 0.995F;
    queue.submit(paving);
    queue.sort_for_batching();

    Camera camera;
    camera.set_perspective(45.0F, 1.0F, 0.5F, 200.0F);
    camera.look_at({0.0F, 9.0F, 20.0F}, {0.0F, 0.0F, -4.0F}, {0.0F, 1.0F, 0.0F});

    backend->begin_frame();
    // Without the finishing touches, so that the target of the scene stays bound.
    backend->execute_scene(queue, camera);

    constexpr auto k_pixels = static_cast<std::size_t>(k_size) * k_size;
    Shot shot;
    shot.colors.resize(3U * k_pixels);
    std::vector<std::uint8_t> marks(k_pixels);
    gl.glPixelStorei(GL_PACK_ALIGNMENT, 1);
    gl.glReadPixels(0, 0, k_size, k_size, GL_RGB, GL_FLOAT, shot.colors.data());
    gl.glReadPixels(
        0, 0, k_size, k_size, GL_STENCIL_INDEX, GL_UNSIGNED_BYTE, marks.data());
    shot.marked = std::ranges::count(marks, std::uint8_t{1});
    EXPECT_EQ(gl.glGetError(), static_cast<GLenum>(GL_NO_ERROR));
    return shot;
  }

  TestGl::OffscreenGl context;
  QOpenGLFunctions_3_3_Core gl;
  std::unique_ptr<Backend> backend;
};

} // namespace

// It is not painted where a road hides all of it. Nobody may be able to tell: not where
// a hill stands in front of the road, nor along its edge.
TEST_F(GroundUnderRoads, IsMissedByNobody) {
  const Shot unpainted = shoot(k_just_solid);
  const Shot painted = shoot(k_not_quite_solid);

  EXPECT_GT(unpainted.marked, k_size * k_size / 20);
  EXPECT_EQ(painted.marked, 0);

  float worst = 0.0F;
  for (std::size_t i = 0; i < painted.colors.size(); ++i) {
    worst = std::max(worst, std::abs(painted.colors[i] - unpainted.colors[i]));
  }
  EXPECT_LE(worst, 0.01F);
}
