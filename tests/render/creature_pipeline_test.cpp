#include <QImage>
#include <QMatrix4x4>
#include <QOpenGLFramebufferObject>
#include <QOpenGLFunctions_3_3_Core>
#include <QVector3D>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <gtest/gtest.h>
#include <memory>
#include <span>
#include <vector>

#include "render/backend/creature_frame.h"
#include "render/backend/creature_pipeline.h"
#include "render/frame/draw_commands.h"
#include "render/frame/draw_queue.h"
#include "render/geom/instance_block.h"
#include "render/geom/packed_pose.h"
#include "render/geom/rigged_mesh.h"
#include "render/gl/frame_stream.h"
#include "render/gl/instance_buffer_table.h"
#include "render/gl/rigged_mesh_gpu_table.h"
#include "render/gl/shader_cache.h"
#include "render/gl/ubo_bindings.h"
#include "render/profiling/asset_counters.h"
#include "tests/render/offscreen_gl.h"

namespace {

using Render::GL::CreatureFrame;
using Render::GL::DrawQueue;
using Render::GL::InstanceBlock;
using Render::GL::PackedPose;
using Render::GL::PoseTexel;
using Render::GL::RiggedCreatureCmd;
using Render::GL::RiggedMesh;
using Render::GL::RiggedVertex;
using Render::GL::BackendPipelines::CreaturePipeline;
using TestGl::OffscreenGl;

constexpr int k_size = 100;

// A square that faces the viewer and hangs on its second bone.
auto square() -> std::unique_ptr<RiggedMesh> {
  constexpr float k_half = 0.1F;
  std::vector<RiggedVertex> corners(4U);
  corners[0].position_bone_local = {-k_half, -k_half, 0.0F};
  corners[1].position_bone_local = {k_half, -k_half, 0.0F};
  corners[2].position_bone_local = {k_half, k_half, 0.0F};
  corners[3].position_bone_local = {-k_half, k_half, 0.0F};
  for (auto& corner : corners) {
    corner.normal_bone_local = {0.0F, 0.0F, 1.0F};
    corner.bone_indices = {1U, 0U, 0U, 0U};
    corner.bone_weights = {1.0F, 0.0F, 0.0F, 0.0F};
  }
  return std::make_unique<RiggedMesh>(
      std::move(corners), std::vector<std::uint32_t>{0U, 1U, 2U, 0U, 2U, 3U});
}

auto raised(float height) -> std::array<QMatrix4x4, 2> {
  std::array<QMatrix4x4, 2> bones;
  bones[1].translate(0.0F, height, 0.0F);
  return bones;
}

auto at(RiggedMesh& mesh,
        const std::array<QMatrix4x4, 2>& bones,
        float x) -> RiggedCreatureCmd {
  RiggedCreatureCmd cmd;
  cmd.mesh = &mesh;
  cmd.bone_palette = bones.data();
  cmd.bone_count = 2U;
  cmd.world.translate(x, 0.0F, 0.0F);
  return cmd;
}

constexpr std::size_t k_first_baked_bone = 511U;

// Two of these poses, one after the other, as the loading screen bakes them. The first
// one runs over the end of a row of the picture.
auto baked_poses(const std::array<QMatrix4x4, 2>& now,
                 const std::array<QMatrix4x4, 2>& next)
    -> std::unique_ptr<InstanceBlock> {
  std::vector<QMatrix4x4> bones(k_first_baked_bone);
  bones.insert(bones.end(), now.begin(), now.end());
  bones.insert(bones.end(), next.begin(), next.end());
  std::vector<PoseTexel> texels(bones.size() * Render::GL::k_bone_texels);
  Render::GL::pack_pose(bones, texels.data());
  auto block = std::make_unique<InstanceBlock>();
  block->set_target(InstanceBlock::Target::Poses);
  block->assign(texels);
  return block;
}

struct Stage {
  QOpenGLFunctions_3_3_Core gl;
  std::unique_ptr<QOpenGLFramebufferObject> canvas;
  GLuint lights{0};
  Render::GL::ShaderCache shaders;
  Render::GL::RiggedMeshGpuTable meshes;
  Render::GL::InstanceBufferTable blocks;
  Render::GL::FrameStream stream;
  CreaturePipeline pipeline{&shaders, meshes, blocks, stream};

  Stage() {
    gl.initializeOpenGLFunctions();
    canvas = std::make_unique<QOpenGLFramebufferObject>(
        k_size, k_size, QOpenGLFramebufferObject::Depth);
    canvas->bind();
    // The lights are out, but the blocks that describe them have to exist.
    constexpr std::array<GLuint, 4> k_blocks{
        Render::GL::k_frame_data_binding_point,
        Render::GL::k_environment_lighting_binding_point,
        Render::GL::k_local_lighting_binding_point,
        Render::GL::k_directional_shadow_binding_point};
    const std::vector<std::byte> dark(65536U);
    gl.glGenBuffers(1, &lights);
    gl.glBindBuffer(GL_UNIFORM_BUFFER, lights);
    gl.glBufferData(GL_UNIFORM_BUFFER,
                    static_cast<GLsizeiptr>(dark.size()),
                    dark.data(),
                    GL_STATIC_DRAW);
    for (const GLuint block : k_blocks) {
      gl.glBindBufferBase(GL_UNIFORM_BUFFER, block, lights);
    }
    gl.glEnable(GL_DEPTH_TEST);
    (void)stream.initialize();
    stream.begin_frame();
  }
  ~Stage() {
    pipeline.shutdown();
    gl.glDeleteBuffers(1, &lights);
  }

  void clear() {
    gl.glViewport(0, 0, k_size, k_size);
    gl.glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  }
  // Whether something was drawn at a place given in clip space, -1 to 1.
  auto covered(float x, float y) -> bool {
    const auto pixel = [](float along) {
      return static_cast<GLint>((along + 1.0F) * 0.5F * k_size);
    };
    float depth = 1.0F;
    gl.glReadPixels(pixel(x), pixel(y), 1, 1, GL_DEPTH_COMPONENT, GL_FLOAT, &depth);
    return depth < 1.0F;
  }
};

auto transfers() -> std::uint64_t {
  return Render::Profiling::asset_counters().total(
      Render::Profiling::AssetCounter::GlBufferTransfers);
}

// Three squares: one stands on the left, one jumps in the middle, one lies on the
// right.
void draw_and_check(Stage& stage, const CreatureFrame& frame, std::size_t pages) {
  const std::uint64_t before = transfers();
  stage.pipeline.upload(frame);
  EXPECT_EQ(transfers() - before, pages + 1U)
      << "a frame's creatures travel in one piece, and the list of them in another";

  const auto expect_covered = [&](bool left, bool middle, bool right) {
    EXPECT_EQ(stage.covered(-0.6F, 0.0F), left);
    EXPECT_EQ(stage.covered(0.0F, 0.6F), middle);
    EXPECT_EQ(stage.covered(0.6F, -0.6F), right) << "half way between two baked poses";
    EXPECT_FALSE(stage.covered(0.0F, 0.0F)) << "it jumped away from here";
    EXPECT_FALSE(stage.covered(0.6F, -0.4F) && stage.covered(0.6F, -0.8F));
  };
  const QMatrix4x4 straight_on;
  stage.clear();
  EXPECT_EQ(stage.pipeline.draw(frame, straight_on, {0.0F, 0.0F, 5.0F}),
            frame.batches().size());
  expect_covered(true, true, true);

  for (const bool one_bone : {false, true}) {
    stage.clear();
    EXPECT_EQ(stage.pipeline.draw_shadows(frame, 0U, straight_on, one_bone), 1U);
    expect_covered(false, true, false);
    stage.clear();
    EXPECT_EQ(stage.pipeline.draw_shadows(frame, 1U, straight_on, one_bone),
              frame.casters(1U).size());
    expect_covered(true, false, true);
  }

  // The loading screen draws these. They must not disturb what the frame uses.
  stage.pipeline.draw_sample(straight_on, {0.0F, 0.0F, 5.0F});
  stage.pipeline.draw_shadow_sample(straight_on);
  const std::uint64_t warm = transfers();
  stage.clear();
  (void)stage.pipeline.draw(frame, straight_on, {0.0F, 0.0F, 5.0F});
  expect_covered(true, true, true);
  EXPECT_EQ(transfers(), warm) << "drawing must not upload anything";
  EXPECT_EQ(stage.gl.glGetError(), static_cast<GLenum>(GL_NO_ERROR));
}

} // namespace

TEST(CreaturePipeline, OpenGl33DrawsEveryCreatureInItsOwnPlaceAndPose) {
  const OffscreenGl context;
  if (!context.ready) {
    GTEST_SKIP() << "No OpenGL 3.3 context available in this environment";
  }
  Stage stage;
  stage.pipeline.initialize_gl_functions();
  ASSERT_TRUE(stage.pipeline.initialize());

  const auto body = square();
  const auto standing = raised(0.0F);
  const auto jumping = raised(0.6F);
  const auto crouching = raised(-0.4F);
  const auto lying = raised(-0.8F);
  const auto baked = baked_poses(crouching, lying);
  auto animated = at(*body, standing, 0.6F);
  animated.palette_block = baked.get();
  animated.palette_frames_resident = true;
  animated.palette_offset = k_first_baked_bone * Render::GL::k_bone_bytes;
  animated.palette_next_offset = (k_first_baked_bone + 2U) * Render::GL::k_bone_bytes;
  animated.palette_lerp = 0.5F;

  DrawQueue queue;
  queue.submit(at(*body, standing, -0.6F));
  queue.submit(at(*body, jumping, 0.0F));
  queue.submit(animated);
  queue.sort_for_batching();

  ASSERT_TRUE(stage.meshes.ensure(*body));
  ASSERT_NE(stage.blocks.resolve_poses(*baked), 0U);
  // The second is a computer that shows a shader so little at once that every creature
  // needs a page of its own.
  for (const std::size_t texels_per_page :
       {stage.pipeline.texels_per_page(), std::size_t{13U}}) {
    SCOPED_TRACE(texels_per_page);
    CreatureFrame frame;
    frame.gather(queue, {}, {}, texels_per_page);
    (void)frame.add_shadow_cascade({.far_distance = 0.3F});
    (void)frame.add_shadow_cascade({.near_distance = 0.4F, .far_distance = 1.0F});
    const std::size_t pages = frame.page_count();
    EXPECT_EQ(pages, texels_per_page == 13U ? 3U : 1U);
    draw_and_check(stage, frame, pages);
  }
}

TEST(CreaturePipeline, APoseIsDrawnFromThePageOfTheFrameBefore) {
  const OffscreenGl context;
  if (!context.ready) {
    GTEST_SKIP() << "No OpenGL 3.3 context available in this environment";
  }
  Stage stage;
  stage.pipeline.initialize_gl_functions();
  ASSERT_TRUE(stage.pipeline.initialize());
  const auto body = square();
  ASSERT_TRUE(stage.meshes.ensure(*body));

  const auto low = raised(-0.6F);
  const auto high = raised(0.6F);
  const auto packed = [](const std::array<QMatrix4x4, 2>& bones) {
    PackedPose pose;
    pose.pack(bones);
    return pose;
  };
  const auto in_pose = [&](const PackedPose& pose, float x) {
    auto cmd = at(*body, low, x);
    // Nobody has worked out more than the packed one.
    cmd.bone_palette = nullptr;
    cmd.packed_pose = &pose;
    cmd.packed_pose_id = std::uint64_t{reinterpret_cast<std::uintptr_t>(&pose)};
    return cmd;
  };
  CreatureFrame frame;
  const auto show = [&](const RiggedCreatureCmd& left, const RiggedCreatureCmd& right) {
    DrawQueue queue;
    queue.submit(left);
    queue.submit(right);
    queue.sort_for_batching();
    stage.stream.begin_frame();
    frame.gather(queue,
                 {},
                 {},
                 stage.pipeline.texels_per_page(),
                 stage.pipeline.keeps_last_page());
    stage.pipeline.upload(frame);
    stage.clear();
    (void)stage.pipeline.draw(frame, {}, {0.0F, 0.0F, 5.0F});
    stage.stream.end_frame();
    return frame.page(0U).size();
  };

  EXPECT_FALSE(stage.pipeline.keeps_last_page()) << "nothing was sent yet";
  const PackedPose left = packed(low);
  const PackedPose right = packed(high);
  const std::size_t everything = show(in_pose(left, -0.6F), in_pose(right, 0.6F));
  EXPECT_TRUE(stage.covered(-0.6F, -0.6F));
  EXPECT_TRUE(stage.covered(0.6F, 0.6F));

  // One of them gets up. The other is drawn from what was sent for the last frame.
  const PackedPose raised_left = packed(high);
  EXPECT_LT(show(in_pose(raised_left, -0.6F), in_pose(right, 0.6F)), everything);
  EXPECT_TRUE(stage.covered(-0.6F, 0.6F));
  EXPECT_FALSE(stage.covered(-0.6F, -0.6F));
  EXPECT_TRUE(stage.covered(0.6F, 0.6F));
  EXPECT_FALSE(stage.covered(0.6F, -0.6F));

  // A frame without anybody is in between.
  stage.stream.begin_frame();
  stage.stream.end_frame();
  EXPECT_EQ(show(in_pose(raised_left, -0.6F), in_pose(right, 0.6F)), everything);
  EXPECT_TRUE(stage.covered(-0.6F, 0.6F));
  EXPECT_TRUE(stage.covered(0.6F, 0.6F));
  EXPECT_EQ(stage.gl.glGetError(), static_cast<GLenum>(GL_NO_ERROR));
}
