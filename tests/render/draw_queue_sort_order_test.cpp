

#include <cstdint>
#include <gtest/gtest.h>
#include <type_traits>
#include <variant>

#include "render/frame/draw_queue.h"
#include "render/frame/frame_budget.h"

namespace {

using Render::CommandPriority;
using Render::GL::DrawQueue;
using Render::GL::GroundMarkerCmd;
using Render::GL::GroundMarkerCmdIndex;
using Render::GL::Mesh;
using Render::GL::MeshCmd;
using Render::GL::MeshCmdIndex;
using Render::GL::Shader;
using Render::GL::TerrainFeatureCmd;
using Render::GL::TerrainFeatureCmdIndex;
using Render::GL::TerrainSurfaceCmd;
using Render::GL::TerrainSurfaceCmdIndex;
using Render::GL::TextureImage;

TEST(DrawQueueSortOrder, TerrainBeforeMeshBeforeGroundMarker) {
  DrawQueue queue;

  GroundMarkerCmd ring;
  ring.priority = CommandPriority::Critical;
  queue.submit(ring);

  MeshCmd mesh;
  mesh.priority = CommandPriority::Low;
  queue.submit(mesh);

  TerrainSurfaceCmd terrain;
  terrain.priority = CommandPriority::Low;
  queue.submit(terrain);

  queue.sort_for_batching();

  ASSERT_EQ(queue.size(), 3U);
  EXPECT_EQ(queue.get_sorted(0).index(), TerrainSurfaceCmdIndex)
      << "Terrain must render first (beneath everything).";
  EXPECT_EQ(queue.get_sorted(1).index(), MeshCmdIndex)
      << "Meshes (units) must render between terrain and selection rings.";
  EXPECT_EQ(queue.get_sorted(2).index(), GroundMarkerCmdIndex)
      << "Selection rings must render last so they appear on top of units "
         "and terrain, regardless of CommandPriority.";
}

TEST(DrawQueueSortOrder, ExplicitTerrainCommandsStayBeforeGameplayMeshes) {
  DrawQueue queue;

  MeshCmd mesh;
  queue.submit(mesh);

  TerrainFeatureCmd feature;
  feature.kind = Render::GL::LinearFeatureKind::Road;
  queue.submit(feature);

  TerrainSurfaceCmd surface;
  queue.submit(surface);

  queue.sort_for_batching();

  ASSERT_EQ(queue.size(), 3U);
  EXPECT_EQ(queue.get_sorted(0).index(), TerrainSurfaceCmdIndex);
  EXPECT_EQ(queue.get_sorted(1).index(), TerrainFeatureCmdIndex);
  EXPECT_EQ(queue.get_sorted(2).index(), MeshCmdIndex);
}

TEST(DrawQueueSortOrder, PriorityDoesNotInvertTypeOrder) {

  DrawQueue queue;

  GroundMarkerCmd ring;
  ring.priority = CommandPriority::Critical;
  queue.submit(ring);

  MeshCmd mesh;
  mesh.priority = CommandPriority::Low;
  queue.submit(mesh);

  queue.sort_for_batching();

  ASSERT_EQ(queue.size(), 2U);
  EXPECT_EQ(queue.get_sorted(0).index(), MeshCmdIndex);
  EXPECT_EQ(queue.get_sorted(1).index(), GroundMarkerCmdIndex);
}

TEST(DrawQueueSortOrder, RoadsStayUnderTheJunctionsHandedOverAfterThem) {
  DrawQueue queue;

  // The junction lies at the lower address, and something of another kind comes in
  // between, so that the whole queue is sorted.
  TerrainFeatureCmd road;
  road.kind = Render::GL::LinearFeatureKind::Road;
  road.mesh = reinterpret_cast<Mesh*>(static_cast<std::uintptr_t>(0x9000));
  queue.submit(road);
  queue.submit(MeshCmd{});
  TerrainFeatureCmd junction = road;
  junction.mesh = reinterpret_cast<Mesh*>(static_cast<std::uintptr_t>(0x1000));
  queue.submit(junction);
  queue.submit(TerrainSurfaceCmd{});

  queue.sort_for_batching();

  ASSERT_EQ(queue.size(), 4U);
  EXPECT_EQ(queue.get_sorted(0).index(), TerrainSurfaceCmdIndex);
  EXPECT_EQ(std::get<TerrainFeatureCmdIndex>(queue.get_sorted(1)).mesh, road.mesh);
  EXPECT_EQ(std::get<TerrainFeatureCmdIndex>(queue.get_sorted(2)).mesh, junction.mesh);
}

TEST(DrawQueuePreparedBatches, PropsThatLookAlikeAreDrawnTogether) {
  using Render::GL::InstanceBlock;
  using Render::GL::TerrainScatterCmd;
  DrawQueue queue;
  const auto submit = [&queue](TerrainScatterCmd::Species species,
                               std::uint8_t variant,
                               std::uintptr_t instances) {
    TerrainScatterCmd cmd;
    cmd.species = species;
    cmd.variant = variant;
    cmd.instances = reinterpret_cast<const InstanceBlock*>(instances);
    cmd.instance_count = 3U;
    queue.submit(cmd);
  };
  submit(TerrainScatterCmd::Species::Olive, 0U, 0x3000);
  submit(TerrainScatterCmd::Species::Olive, 0U, 0x1000);
  submit(TerrainScatterCmd::Species::Olive, 0U, 0x2000);
  submit(TerrainScatterCmd::Species::Statue, 0U, 0x5000);
  submit(TerrainScatterCmd::Species::Statue, 1U, 0x4000);

  queue.sort_for_batching();

  const auto& batches = queue.prepared_batches();
  ASSERT_EQ(batches.size(), 3U);
  EXPECT_EQ(batches[0].type, Render::GL::DrawCmdType::TerrainScatter);
  EXPECT_EQ(batches[0].count, 3U) << "one draw for all the olives in sight";
  EXPECT_EQ(batches[1].count, 1U);
  EXPECT_EQ(batches[2].count, 1U) << "another figure is another model";
}

TEST(DrawQueuePreparedBatches, TerrainSurfaceCommandsSharePreparedBatch) {
  DrawQueue queue;

  TerrainSurfaceCmd first;
  first.mesh = reinterpret_cast<Mesh*>(static_cast<std::uintptr_t>(0x1));
  queue.submit(first);

  TerrainSurfaceCmd second;
  second.mesh = reinterpret_cast<Mesh*>(static_cast<std::uintptr_t>(0x2));
  queue.submit(second);

  queue.sort_for_batching();

  const auto& batches = queue.prepared_batches();
  ASSERT_EQ(batches.size(), 1U);
  EXPECT_EQ(batches[0].type, Render::GL::DrawCmdType::TerrainSurface);
  EXPECT_EQ(batches[0].kind, Render::GL::PreparedBatchKind::Single);
  EXPECT_EQ(batches[0].count, 2U);
}

TEST(DrawQueuePreparedBatches, TerrainSurfaceCommandsSplitWhenTheirStateDiffers) {
  DrawQueue queue;

  TerrainSurfaceCmd first;
  first.mesh = reinterpret_cast<Mesh*>(static_cast<std::uintptr_t>(0x1));
  queue.submit(first);

  TerrainSurfaceCmd second;
  second.mesh = reinterpret_cast<Mesh*>(static_cast<std::uintptr_t>(0x2));
  second.wireframe = true;
  queue.submit(second);

  queue.sort_for_batching();

  const auto& batches = queue.prepared_batches();
  ASSERT_EQ(batches.size(), 2U);
  EXPECT_EQ(batches[0].count, 1U);
  EXPECT_EQ(batches[1].count, 1U);
}

TEST(DrawQueuePreparedBatches, TerrainFeatureCommandsSharePreparedBatch) {
  DrawQueue queue;

  TerrainFeatureCmd first;
  first.mesh = reinterpret_cast<Mesh*>(static_cast<std::uintptr_t>(0x1));
  first.kind = Render::GL::LinearFeatureKind::Road;
  queue.submit(first);

  TerrainFeatureCmd second;
  second.mesh = reinterpret_cast<Mesh*>(static_cast<std::uintptr_t>(0x2));
  second.kind = Render::GL::LinearFeatureKind::Road;
  queue.submit(second);

  queue.sort_for_batching();

  const auto& batches = queue.prepared_batches();
  ASSERT_EQ(batches.size(), 1U);
  EXPECT_EQ(batches[0].type, Render::GL::DrawCmdType::TerrainFeature);
  EXPECT_EQ(batches[0].kind, Render::GL::PreparedBatchKind::Single);
  EXPECT_EQ(batches[0].count, 2U);
}

TEST(DrawQueuePreparedBatches,
     TerrainFeatureCommandsSplitWhenVisibilityResourcesDiffer) {
  DrawQueue queue;

  TerrainFeatureCmd first;
  first.mesh = reinterpret_cast<Mesh*>(static_cast<std::uintptr_t>(0x1));
  first.kind = Render::GL::LinearFeatureKind::Shoreline;
  first.visibility.enabled = true;
  first.visibility.texture =
      reinterpret_cast<const TextureImage*>(static_cast<std::uintptr_t>(0x1));
  queue.submit(first);

  TerrainFeatureCmd second;
  second.mesh = reinterpret_cast<Mesh*>(static_cast<std::uintptr_t>(0x2));
  second.kind = Render::GL::LinearFeatureKind::Shoreline;
  second.visibility.enabled = true;
  second.visibility.texture =
      reinterpret_cast<const TextureImage*>(static_cast<std::uintptr_t>(0x2));
  queue.submit(second);

  queue.sort_for_batching();

  const auto& batches = queue.prepared_batches();
  ASSERT_EQ(batches.size(), 2U);
  EXPECT_EQ(batches[0].count, 1U);
  EXPECT_EQ(batches[1].count, 1U);
}

TEST(DrawQueueSortOrder, AlreadySortedInputsKeepSubmissionOrder) {
  DrawQueue queue;

  TerrainSurfaceCmd terrain;
  queue.submit(terrain);

  MeshCmd mesh;
  queue.submit(mesh);

  GroundMarkerCmd ring;
  queue.submit(ring);

  queue.sort_for_batching();

  ASSERT_EQ(queue.size(), 3U);
  EXPECT_EQ(queue.get_sorted(0).index(), TerrainSurfaceCmdIndex);
  EXPECT_EQ(queue.get_sorted(1).index(), MeshCmdIndex);
  EXPECT_EQ(queue.get_sorted(2).index(), GroundMarkerCmdIndex);
}

TEST(DrawQueueSortOrder, BucketedInputsOnlySortWithinMatchingBucket) {
  DrawQueue queue;

  TerrainSurfaceCmd terrain;
  queue.submit(terrain);

  MeshCmd mesh_a;
  mesh_a.shader = reinterpret_cast<Shader*>(static_cast<std::uintptr_t>(0x1));
  mesh_a.mesh = reinterpret_cast<Mesh*>(static_cast<std::uintptr_t>(0x1));
  queue.submit(mesh_a);

  MeshCmd mesh_b;
  mesh_b.shader = reinterpret_cast<Shader*>(static_cast<std::uintptr_t>(0x2));
  mesh_b.mesh = reinterpret_cast<Mesh*>(static_cast<std::uintptr_t>(0x2));
  queue.submit(mesh_b);

  MeshCmd mesh_c = mesh_a;
  queue.submit(mesh_c);

  GroundMarkerCmd ring;
  queue.submit(ring);

  queue.sort_for_batching();

  ASSERT_EQ(queue.size(), 5U);
  EXPECT_EQ(queue.get_sorted(0).index(), TerrainSurfaceCmdIndex);
  EXPECT_EQ(queue.get_sorted(1).index(), MeshCmdIndex);
  EXPECT_EQ(queue.get_sorted(2).index(), MeshCmdIndex);
  EXPECT_EQ(queue.get_sorted(3).index(), MeshCmdIndex);
  EXPECT_EQ(queue.get_sorted(4).index(), GroundMarkerCmdIndex);
  EXPECT_EQ(queue.sort_key_for_sorted(1), queue.sort_key_for_sorted(2));
  EXPECT_LT(queue.sort_key_for_sorted(2), queue.sort_key_for_sorted(3));
}

TEST(DrawQueueSortOrder, TerrainSurfaceBucketPreservesAppendOrder) {
  DrawQueue queue;

  TerrainSurfaceCmd first;
  first.mesh = reinterpret_cast<Mesh*>(static_cast<std::uintptr_t>(0x2));
  first.sort_key = 20;
  queue.submit(first);

  TerrainSurfaceCmd second;
  second.mesh = reinterpret_cast<Mesh*>(static_cast<std::uintptr_t>(0x1));
  second.sort_key = 10;
  queue.submit(second);

  queue.sort_for_batching();

  ASSERT_EQ(queue.size(), 2U);
  EXPECT_EQ(queue.get_sorted(0).index(), TerrainSurfaceCmdIndex);
  EXPECT_EQ(queue.get_sorted(1).index(), TerrainSurfaceCmdIndex);
  EXPECT_GT(queue.sort_key_for_sorted(0), queue.sort_key_for_sorted(1))
      << "Stable terrain surface spans should preserve append order instead "
         "of sorting by full key.";
}

TEST(DrawQueueSortOrder, NonMonotonicBucketSequenceFallsBackToGlobalSort) {
  DrawQueue queue;

  MeshCmd mesh_a;
  mesh_a.shader = reinterpret_cast<Shader*>(static_cast<std::uintptr_t>(0x1));
  mesh_a.mesh = reinterpret_cast<Mesh*>(static_cast<std::uintptr_t>(0x1));
  queue.submit(mesh_a);

  TerrainSurfaceCmd terrain;
  queue.submit(terrain);

  MeshCmd mesh_b = mesh_a;
  queue.submit(mesh_b);

  queue.sort_for_batching();

  ASSERT_EQ(queue.size(), 3U);
  EXPECT_EQ(queue.get_sorted(0).index(), TerrainSurfaceCmdIndex);
  EXPECT_EQ(queue.get_sorted(1).index(), MeshCmdIndex);
  EXPECT_EQ(queue.get_sorted(2).index(), MeshCmdIndex);
  EXPECT_EQ(queue.sort_key_for_sorted(1), queue.sort_key_for_sorted(2));
}

TEST(DrawQueuePreparedBatches, MeshMaterialsSharingAMeshGroupIntoTwoBatches) {
  DrawQueue queue;

  for (int i = 0; i < 6; ++i) {
    MeshCmd part;
    part.shader = reinterpret_cast<Shader*>(static_cast<std::uintptr_t>(0x10));
    part.mesh = reinterpret_cast<Mesh*>(static_cast<std::uintptr_t>(0x20));
    part.material_id = i % 2;
    queue.submit(part);
  }

  queue.sort_for_batching();

  const auto& batches = queue.prepared_batches();
  ASSERT_EQ(batches.size(), 2U);
  EXPECT_EQ(batches[0].kind, Render::GL::PreparedBatchKind::MeshInstanced);
  EXPECT_EQ(batches[0].count, 3U);
  EXPECT_EQ(batches[1].kind, Render::GL::PreparedBatchKind::MeshInstanced);
  EXPECT_EQ(batches[1].count, 3U);
}

TEST(DrawQueueMemory, HighWaterMarkTrackedAfterClear) {
  DrawQueue queue;

  for (int i = 0; i < 50; ++i) {
    MeshCmd cmd;
    queue.submit(cmd);
  }
  queue.sort_for_batching();

  EXPECT_EQ(queue.items_high_water(), 0U)
      << "High-water mark is updated by clear(), not sort_for_batching()";
  EXPECT_EQ(queue.prepared_high_water(), 0U);
  EXPECT_EQ(queue.submission_bucket_high_water(), 0U);

  queue.clear();

  EXPECT_EQ(queue.items_high_water(), 50U);
  EXPECT_GE(queue.prepared_high_water(), 1U);
  EXPECT_GE(queue.submission_bucket_high_water(), 1U);
}

TEST(DrawQueueMemory, ReserveForFramePreservesCapacityAcrossClear) {
  DrawQueue queue;

  for (int i = 0; i < 100; ++i) {
    MeshCmd cmd;
    queue.submit(cmd);
  }
  queue.sort_for_batching();
  queue.clear();
  queue.reserve_for_frame();

  EXPECT_GE(queue.items().capacity(), 100U)
      << "reserve_for_frame() must retain capacity from previous frame "
         "high-water mark.";
  EXPECT_GE(queue.submission_bucket_capacity(), queue.submission_bucket_high_water())
      << "reserve_for_frame() should pre-reserve submission bucket spans "
         "based on previous frame high-water mark.";

  queue.clear();
  EXPECT_GE(queue.items().capacity(), 100U)
      << "Subsequent clear() must not shrink reserved capacity.";
}

TEST(FrameBudgetConfig, PartialRenderDefaultsOff) {

  Render::FrameBudgetConfig cfg;
  EXPECT_FALSE(cfg.allow_partial_render);
}

} // namespace

TEST(DrawQueueCommandTypes, IndexConstantsFollowTheVariantAlternatives) {
  using Render::GL::DrawCmd;
  using Render::GL::DrawCmdType;

  static_assert(
      std::is_same_v<std::variant_alternative_t<MeshCmdIndex, DrawCmd>, MeshCmd>);
  static_assert(
      std::is_same_v<std::variant_alternative_t<GroundMarkerCmdIndex, DrawCmd>,
                     GroundMarkerCmd>);
  static_assert(
      std::is_same_v<std::variant_alternative_t<TerrainSurfaceCmdIndex, DrawCmd>,
                     TerrainSurfaceCmd>);
  static_assert(
      std::is_same_v<std::variant_alternative_t<TerrainFeatureCmdIndex, DrawCmd>,
                     TerrainFeatureCmd>);
  static_assert(Render::GL::k_draw_cmd_type_count == std::variant_size_v<DrawCmd>);

  const DrawCmd mesh{MeshCmd{}};
  EXPECT_EQ(Render::GL::draw_cmd_type(mesh), DrawCmdType::Mesh);
  const DrawCmd marker{GroundMarkerCmd{}};
  EXPECT_EQ(Render::GL::draw_cmd_type(marker), DrawCmdType::GroundMarker);
}

TEST(DrawQueuePreparedBatches, BatchTypeAlwaysMatchesItsHeadCommand) {
  DrawQueue queue;

  TerrainSurfaceCmd chunk;
  queue.submit(chunk);
  MeshCmd mesh;
  queue.submit(mesh);
  MeshCmd second_mesh;
  second_mesh.alpha = 0.4F;
  queue.submit(second_mesh);
  GroundMarkerCmd ring;
  queue.submit(ring);
  TerrainFeatureCmd feature;
  queue.submit(feature);

  queue.sort_for_batching();

  ASSERT_FALSE(queue.prepared_batches().empty());
  for (const auto& prepared : queue.prepared_batches()) {
    EXPECT_EQ(prepared.type,
              Render::GL::draw_cmd_type(queue.get_sorted(prepared.start)))
        << "batch starting at " << prepared.start;
  }
}

TEST(DrawQueueSortOrder, BlendedScatterDrawsAfterOpaqueMeshes) {
  using Render::GL::TerrainScatterCmd;
  using Render::GL::TerrainScatterCmdIndex;

  DrawQueue queue;

  TerrainScatterCmd fire;
  fire.species = TerrainScatterCmd::Species::FireCamp;
  fire.priority = CommandPriority::Low;
  queue.submit(fire);

  MeshCmd wall;
  wall.priority = CommandPriority::Low;
  queue.submit(wall);

  TerrainScatterCmd stone;
  stone.species = TerrainScatterCmd::Species::Stone;
  stone.priority = CommandPriority::Low;
  queue.submit(stone);

  queue.sort_for_batching();

  ASSERT_EQ(queue.size(), 3U);
  EXPECT_EQ(queue.get_sorted(0).index(), TerrainScatterCmdIndex);
  EXPECT_EQ(std::get<TerrainScatterCmdIndex>(queue.get_sorted(0)).species,
            TerrainScatterCmd::Species::Stone);
  EXPECT_EQ(queue.get_sorted(1).index(), MeshCmdIndex);
  EXPECT_EQ(queue.get_sorted(2).index(), TerrainScatterCmdIndex);
  EXPECT_EQ(std::get<TerrainScatterCmdIndex>(queue.get_sorted(2)).species,
            TerrainScatterCmd::Species::FireCamp);
}
