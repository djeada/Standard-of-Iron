

#include <array>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <type_traits>
#include <variant>

#include "render/frame/draw_queue.h"
#include "render/frame/frame_budget.h"

namespace {

using Render::CommandPriority;
using Render::GL::DrawPartCmd;
using Render::GL::DrawPartCmdIndex;
using Render::GL::DrawQueue;
using Render::GL::GroundMarkerCmd;
using Render::GL::GroundMarkerCmdIndex;
using Render::GL::Mesh;
using Render::GL::MeshCmd;
using Render::GL::MeshCmdIndex;
using Render::GL::RiggedCreatureCmd;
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

TEST(DrawQueueSortOrder, BlendedMeshesAndPartsShareViewDepthAfterOpaqueGeometry) {
  DrawQueue queue;
  MeshCmd close;
  close.alpha = 0.5F;
  close.model.translate(2.0F, 0.0F, 100.0F);
  queue.submit(close);

  DrawPartCmd middle;
  middle.alpha = 0.5F;
  middle.world.translate(4.0F, 0.0F, 0.0F);
  queue.submit(middle);

  MeshCmd far;
  far.alpha = 0.5F;
  far.material_id = 1;
  far.model.translate(6.0F, 0.0F, 0.0F);
  queue.submit(far);
  queue.submit(DrawPartCmd{});
  queue.submit(MeshCmd{});

  queue.sort_for_batching({1.0F, 0.0F, 0.0F});

  ASSERT_EQ(queue.size(), 5U);
  EXPECT_EQ(std::get<MeshCmdIndex>(queue.get_sorted(0)).alpha, 1.0F);
  EXPECT_EQ(std::get<DrawPartCmdIndex>(queue.get_sorted(1)).alpha, 1.0F);
  EXPECT_EQ(std::get<MeshCmdIndex>(queue.get_sorted(2)).material_id, 1);
  EXPECT_EQ(queue.get_sorted(3).index(), DrawPartCmdIndex);
  EXPECT_EQ(std::get<MeshCmdIndex>(queue.get_sorted(4)).material_id, 0);

  queue.sort_for_batching({-1.0F, 0.0F, 0.0F});
  EXPECT_EQ(std::get<MeshCmdIndex>(queue.get_sorted(2)).material_id, 0);
  EXPECT_EQ(std::get<MeshCmdIndex>(queue.get_sorted(4)).material_id, 1);
}

TEST(DrawQueueSortOrder, EqualDepthAndMissingViewKeepBlendedSubmissionOrder) {
  DrawQueue queue;
  MeshCmd first;
  first.alpha = 0.4F;
  first.shader = reinterpret_cast<Shader*>(static_cast<std::uintptr_t>(0x100));
  first.model.translate(1.0F, 0.0F, -2.0F);
  queue.submit(first);
  DrawPartCmd second;
  second.alpha = 0.4F;
  second.world.translate(2.0F, 0.0F, -2.0F);
  queue.submit(second);
  MeshCmd third;
  third.alpha = 0.4F;
  third.model.translate(3.0F, 0.0F, -2.0F);
  queue.submit(third);

  for (const auto& forward : {QVector3D(), QVector3D(0.0F, 0.0F, -1.0F)}) {
    queue.sort_for_batching(forward);
    EXPECT_EQ(std::get<MeshCmdIndex>(queue.get_sorted(0)).shader, first.shader);
    EXPECT_EQ(queue.get_sorted(1).index(), DrawPartCmdIndex);
    EXPECT_EQ(std::get<MeshCmdIndex>(queue.get_sorted(2)).shader, third.shader);
  }
}

TEST(DrawQueuePreparedBatches, SortedBlendedRunsOnlyInstanceAdjacentMeshes) {
  DrawQueue queue;
  for (int distance : {1, 4, 2, 3}) {
    MeshCmd mesh;
    mesh.alpha = 0.4F;
    mesh.material_id = distance == 2 ? 1 : 0;
    mesh.model.translate(0.0F, 0.0F, -static_cast<float>(distance));
    queue.submit(mesh);
  }
  queue.sort_for_batching({0.0F, 0.0F, -1.0F});

  const auto& batches = queue.prepared_batches();
  ASSERT_EQ(batches.size(), 3U);
  EXPECT_EQ(batches[0].kind, Render::GL::PreparedBatchKind::MeshInstanced);
  EXPECT_EQ(batches[0].count, 2U);
  EXPECT_EQ(batches[1].count, 1U);
  EXPECT_EQ(batches[2].count, 1U);
  EXPECT_EQ(std::get<MeshCmdIndex>(queue.get_sorted(0)).model(2, 3), -4.0F);
  EXPECT_EQ(std::get<MeshCmdIndex>(queue.get_sorted(1)).model(2, 3), -3.0F);
}

TEST(DrawQueuePreparedBatches, DeferralRequiresANonemptyTailOfEntirelyLowBatches) {
  DrawQueue queue;
  MeshCmd mesh;
  mesh.priority = CommandPriority::Low;
  queue.submit(mesh);
  MeshCmd critical = mesh;
  critical.priority = CommandPriority::Critical;
  queue.submit(critical);
  queue.submit(mesh);

  GroundMarkerCmd ring;
  ring.priority = CommandPriority::Low;
  queue.submit(ring);
  queue.sort_for_batching();
  ASSERT_EQ(queue.prepared_batches().size(), 2U);
  EXPECT_FALSE(queue.only_low_priority_from(0U));
  EXPECT_TRUE(queue.only_low_priority_from(1U));
  EXPECT_FALSE(queue.only_low_priority_from(2U));

  queue.clear();
  EXPECT_FALSE(queue.only_low_priority_from(0U));
  queue.submit(mesh);
  queue.sort_for_batching();
  EXPECT_TRUE(queue.only_low_priority_from(0U));
  queue.submit(critical);
  queue.sort_for_batching();
  EXPECT_FALSE(queue.only_low_priority_from(0U));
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

TEST(DrawQueueSortOrder, ABattleOfManyCompaniesComesOutInTheOrderOfItsKeys) {
  DrawQueue queue;
  constexpr int k_companies = 40;
  constexpr int k_men = 7;
  for (int company = 0; company < k_companies; ++company) {
    for (int man = 0; man < k_men; ++man) {
      RiggedCreatureCmd creature;
      creature.material_id = company * k_men + man;
      queue.submit(creature);
    }
    GroundMarkerCmd ring;
    ring.outer_radius = static_cast<float>(company);
    queue.submit(ring);
    MeshCmd standard;
    standard.mesh = reinterpret_cast<Mesh*>(static_cast<std::uintptr_t>(company % 3));
    standard.material_id = company;
    queue.submit(standard);
  }

  // It may be asked for more than once.
  for (int round = 0; round < 2; ++round) {
    queue.sort_for_batching();
    ASSERT_EQ(queue.size(), static_cast<std::size_t>(k_companies * (k_men + 2)));
    std::array<int, 3> last_standard{-1, -1, -1};
    int men = 0;
    int rings = 0;
    for (std::size_t i = 0; i < queue.size(); ++i) {
      if (i > 0U) {
        EXPECT_LE(queue.sort_key_for_sorted(i - 1U), queue.sort_key_for_sorted(i));
      }
      const auto& cmd = queue.get_sorted(i);
      if (const auto* man = std::get_if<RiggedCreatureCmd>(&cmd)) {
        EXPECT_EQ(man->material_id, men++) << "they stay in the order they came";
      } else if (const auto* ring = std::get_if<GroundMarkerCmd>(&cmd)) {
        EXPECT_FLOAT_EQ(ring->outer_radius, static_cast<float>(rings++));
      } else {
        const auto& standard = std::get<MeshCmd>(cmd);
        int& last = last_standard.at(reinterpret_cast<std::uintptr_t>(standard.mesh));
        EXPECT_GT(standard.material_id, last);
        last = standard.material_id;
      }
    }
    EXPECT_EQ(men, k_companies * k_men);
    EXPECT_EQ(rings, k_companies);
  }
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
