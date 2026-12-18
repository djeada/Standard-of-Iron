

#include <QMatrix4x4>

#include <condition_variable>
#include <cstring>
#include <gtest/gtest.h>
#include <memory>
#include <mutex>
#include <thread>
#include <type_traits>
#include <vector>

#include "animation/bpat/bpat_reader.h"
#include "render/creature/elephant/elephant_spec.h"
#include "render/creature/gpu/rigged_mesh_cache.h"
#include "render/creature/horse/horse_spec.h"
#include "render/creature/humanoid/asset/humanoid_spec.h"
#include "render/creature/runtime_bake_guard.h"
#include "render/creature/spec.h"
#include "render/frame/bone_palette_arena.h"
#include "render/geom/instance_block.h"
#include "render/geom/rigged_mesh.h"

namespace {

using Render::Creature::CreatureLOD;
using Render::GL::RiggedMeshCache;
using Render::GL::RiggedVertex;

class RuntimeBakeGuardReset {
public:
  RuntimeBakeGuardReset() { Render::Creature::set_runtime_bake_forbidden(false); }
  ~RuntimeBakeGuardReset() { Render::Creature::set_runtime_bake_forbidden(false); }
};

TEST(RiggedMeshCache, RepeatedCallsForSameKeyReturnSameEntry) {
  RiggedMeshCache cache;
  auto const& spec = Render::Humanoid::humanoid_creature_spec();
  auto const bind = Render::Humanoid::humanoid_bind_palette();

  EXPECT_EQ(cache.size(), 0U);

  const auto* first = cache.get_or_bake(spec, CreatureLOD::Full, bind);
  ASSERT_NE(first, nullptr);
  EXPECT_EQ(cache.size(), 1U);

  const auto* second = cache.get_or_bake(spec, CreatureLOD::Full, bind);
  EXPECT_EQ(first, second) << "second get_or_bake must hit the cache";
  EXPECT_EQ(first->mesh.get(), second->mesh.get())
      << "the underlying mesh must not be re-baked";
  EXPECT_EQ(cache.size(), 1U) << "cache must not grow when re-asked for the same key";

  for (int i = 0; i < 64; ++i) {
    EXPECT_EQ(cache.get_or_bake(spec, CreatureLOD::Full, bind), first);
  }
  EXPECT_EQ(cache.size(), 1U);
}

TEST(RiggedMeshCache, PerUnitVariantBucketDefaultsToZeroAndDeduplicates) {

  RiggedMeshCache cache;
  auto const& spec = Render::Humanoid::humanoid_creature_spec();
  auto const bind = Render::Humanoid::humanoid_bind_palette();

  const auto* via_default = cache.get_or_bake(spec, CreatureLOD::Full, bind);
  const auto* via_explicit_zero = cache.get_or_bake(spec, CreatureLOD::Full, bind, 0);
  const auto* via_visual_variant = cache.get_or_bake(spec, CreatureLOD::Full, bind, 7);
  EXPECT_EQ(via_default, via_explicit_zero);
  EXPECT_EQ(via_default, via_visual_variant)
      << "draw-time visual variants do not change baked geometry";
  EXPECT_EQ(cache.size(), 1U);
}

TEST(RiggedMeshCache, FullAndMinimalBakeIndependentlyButOnlyOnceEach) {
  RiggedMeshCache cache;
  auto const& spec = Render::Humanoid::humanoid_creature_spec();
  auto const bind = Render::Humanoid::humanoid_bind_palette();

  const auto* full = cache.get_or_bake(spec, CreatureLOD::Full, bind);
  const auto* minimal = cache.get_or_bake(spec, CreatureLOD::Minimal, bind);

  ASSERT_NE(full, nullptr);
  ASSERT_NE(minimal, nullptr);
  EXPECT_NE(full, minimal);
  EXPECT_EQ(cache.size(), 2U);

  EXPECT_EQ(cache.get_or_bake(spec, CreatureLOD::Full, bind), full);
  EXPECT_EQ(cache.get_or_bake(spec, CreatureLOD::Minimal, bind), minimal);
  EXPECT_EQ(cache.size(), 2U);
}

TEST(RiggedMeshCache, MeshVariantsShareOneSpeciesSkinAtlas) {
  RiggedMeshCache cache;
  auto const& spec = Render::Humanoid::humanoid_creature_spec();
  auto const bind = Render::Humanoid::humanoid_bind_palette();
  constexpr std::uint32_t k_species = 17U;

  const auto* first = cache.get_or_bake_prehashed(
      spec, CreatureLOD::Full, bind, 0U, {}, 0x12U, 1U, k_species);
  const auto* second = cache.get_or_bake_prehashed(
      spec, CreatureLOD::Full, bind, 7U, {}, 0x34U, 2U, k_species);
  const auto* minimal = cache.get_or_bake_prehashed(
      spec, CreatureLOD::Minimal, bind, 0U, {}, 0x56U, 3U, k_species);

  ASSERT_NE(first, nullptr);
  ASSERT_NE(second, nullptr);
  ASSERT_NE(minimal, nullptr);
  ASSERT_NE(first->skin_atlas, nullptr);
  EXPECT_EQ(first->skin_atlas, second->skin_atlas);
  EXPECT_EQ(first->skin_atlas, minimal->skin_atlas);
  EXPECT_EQ(first->mesh.get(), second->mesh.get());
  EXPECT_NE(first->mesh.get(), minimal->mesh.get());
}

TEST(RiggedMeshCache, DifferentAnimationSpeciesDoNotShareSkinAtlases) {
  RiggedMeshCache cache;
  auto const& spec = Render::Humanoid::humanoid_creature_spec();
  auto const bind = Render::Humanoid::humanoid_bind_palette();

  const auto* first = cache.get_or_bake_prehashed(
      spec, CreatureLOD::Full, bind, 0U, {}, 0x12U, 1U, 17U);
  const auto* second = cache.get_or_bake_prehashed(
      spec, CreatureLOD::Full, bind, 0U, {}, 0x12U, 1U, 18U);

  ASSERT_NE(first, nullptr);
  ASSERT_NE(second, nullptr);
  ASSERT_NE(first->skin_atlas, nullptr);
  ASSERT_NE(second->skin_atlas, nullptr);
  EXPECT_NE(first->skin_atlas, second->skin_atlas);
}

TEST(RiggedMeshCache, IdenticalBodiesShareBuffersButKeepSeparatePosesAndLifetimes) {
  RuntimeBakeGuardReset guard_reset;
  RiggedMeshCache cache;
  auto const& spec = Render::Humanoid::humanoid_creature_spec();
  auto const bind = Render::Humanoid::humanoid_bind_palette();
  auto const make_variant = [&](std::uint32_t species) {
    return cache.get_or_bake_prehashed(
        spec, CreatureLOD::Minimal, bind, 0U, {}, 0x5AU, 7U, species);
  };
  auto const* first = make_variant(0xFFFFFF01U);
  ASSERT_NE(first, nullptr);
  ASSERT_NE(first->mesh, nullptr);
  const auto bytes = cache.residency().total_bytes();
  ASSERT_GT(bytes, 0U);
  auto const* other = make_variant(0xFFFFFF02U);
  ASSERT_NE(other, nullptr);
  EXPECT_NE(first, other);
  EXPECT_NE(first->skin_atlas, other->skin_atlas);
  EXPECT_EQ(first->mesh, other->mesh);
  EXPECT_EQ(first->reduced_mesh, other->reduced_mesh);
  EXPECT_EQ(cache.residency().total_bytes(), bytes);
  auto pinned = first->mesh;
  cache.set_residency_budget_bytes(1U);
  for (int i = 0; i < 250; ++i) {
    cache.begin_frame();
  }
  EXPECT_EQ(cache.size(), 2U);
  pinned.reset();
  cache.begin_frame();
  EXPECT_EQ(cache.size(), 0U);
  EXPECT_EQ(cache.residency().total_bytes(), 0U);
  ASSERT_NE(make_variant(0xFFFFFF01U), nullptr);
  EXPECT_EQ(cache.residency().total_bytes(), bytes);
  cache.clear();
  EXPECT_EQ(cache.residency().total_bytes(), 0U);
}

TEST(RiggedMeshCache, DifferentSpeciesProduceDistinctEntries) {
  RiggedMeshCache cache;

  auto const& humanoid = Render::Humanoid::humanoid_creature_spec();
  auto const& horse = Render::Horse::horse_creature_spec();
  auto const& elephant = Render::Elephant::elephant_creature_spec();

  const auto* h = cache.get_or_bake(
      humanoid, CreatureLOD::Full, Render::Humanoid::humanoid_bind_palette());
  const auto* r =
      cache.get_or_bake(horse, CreatureLOD::Full, Render::Horse::horse_bind_palette());
  const auto* e = cache.get_or_bake(
      elephant, CreatureLOD::Full, Render::Elephant::elephant_bind_palette());

  ASSERT_NE(h, nullptr);
  ASSERT_NE(r, nullptr);
  ASSERT_NE(e, nullptr);
  EXPECT_NE(h, r);
  EXPECT_NE(r, e);
  EXPECT_NE(h, e);
  EXPECT_EQ(cache.size(), 3U);

  for (int i = 0; i < 32; ++i) {
    cache.get_or_bake(
        humanoid, CreatureLOD::Full, Render::Humanoid::humanoid_bind_palette());
    cache.get_or_bake(horse, CreatureLOD::Full, Render::Horse::horse_bind_palette());
    cache.get_or_bake(
        elephant, CreatureLOD::Full, Render::Elephant::elephant_bind_palette());
  }
  EXPECT_EQ(cache.size(), 3U)
      << "spawning many units of each species must not re-bake meshes";
}

TEST(RiggedMeshCache, PartitionsExactRigidAndBlendedTriangleRanges) {
  RiggedMeshCache cache;
  const auto* humanoid = cache.get_or_bake(Render::Humanoid::humanoid_creature_spec(),
                                           CreatureLOD::Full,
                                           Render::Humanoid::humanoid_bind_palette());
  const auto* horse = cache.get_or_bake(Render::Horse::horse_creature_spec(),
                                        CreatureLOD::Full,
                                        Render::Horse::horse_bind_palette());

  ASSERT_NE(humanoid, nullptr);
  ASSERT_NE(humanoid->mesh, nullptr);
  ASSERT_NE(horse, nullptr);
  ASSERT_NE(horse->mesh, nullptr);
  EXPECT_GT(humanoid->mesh->rigid_index_count(), 0U);
  EXPECT_LT(humanoid->mesh->rigid_index_count(), humanoid->mesh->index_count());
  EXPECT_EQ(humanoid->mesh->rigid_index_count() % 3U, 0U);
  EXPECT_FALSE(humanoid->mesh->rigid_skinning());
  for (std::size_t i = 0; i < humanoid->mesh->index_count(); ++i) {
    const auto vertex_index = humanoid->mesh->get_indices()[i];
    ASSERT_LT(vertex_index, humanoid->mesh->get_vertices().size());
    const auto& weights = humanoid->mesh->get_vertices()[vertex_index].bone_weights;
    const bool rigid = weights == std::array<float, 4>{1.0F, 0.0F, 0.0F, 0.0F};
    if (i < humanoid->mesh->rigid_index_count()) {
      EXPECT_TRUE(rigid);
    }
  }
  EXPECT_FALSE(horse->mesh->rigid_skinning());
}

TEST(RiggedMeshCache, BakedVertexFormatCarriesRoleIndexButNoPerUnitColour) {

  static_assert(sizeof(RiggedVertex) ==
                    sizeof(float) * (3 + 3 + 2 + 4) + sizeof(std::uint8_t) * 8,
                "RiggedVertex may contain stable authoring metadata like a "
                "role index, but per-unit colour still belongs in draw-time "
                "uniforms, never in baked vertices.");

  RiggedVertex v{};
  static_assert(std::is_same_v<decltype(v.position_bone_local), std::array<float, 3>>);
  static_assert(std::is_same_v<decltype(v.normal_bone_local), std::array<float, 3>>);
  static_assert(std::is_same_v<decltype(v.tex_coord), std::array<float, 2>>);
  static_assert(std::is_same_v<decltype(v.bone_weights), std::array<float, 4>>);
  static_assert(std::is_same_v<decltype(v.bone_indices), std::array<std::uint8_t, 4>>);
  static_assert(std::is_same_v<decltype(v.color_role), std::uint8_t>);
  SUCCEED();
}

TEST(RiggedMeshCache, RuntimeBakeGuardAllowsHitsButRejectsMisses) {
  RuntimeBakeGuardReset guard_reset;
  RiggedMeshCache cache;
  auto const& spec = Render::Humanoid::humanoid_creature_spec();
  auto const bind = Render::Humanoid::humanoid_bind_palette();

  const auto* full = cache.get_or_bake(spec, CreatureLOD::Full, bind);
  ASSERT_NE(full, nullptr);
  EXPECT_EQ(cache.size(), 1U);

  Render::Creature::set_runtime_bake_forbidden(true);

  EXPECT_EQ(cache.get_or_bake(spec, CreatureLOD::Full, bind), full)
      << "warmed rigged mesh hits must remain usable during gameplay";
  EXPECT_EQ(cache.get_or_bake(spec, CreatureLOD::Minimal, bind, 0U, {}, 999U), nullptr)
      << "warmed gameplay must not bake a missing rigged mesh";
  EXPECT_EQ(cache.size(), 1U);
}

TEST(RiggedMeshCache, FrameStatsCountBakesAndHits) {
  RuntimeBakeGuardReset guard_reset;
  RiggedMeshCache cache;
  auto const& spec = Render::Humanoid::humanoid_creature_spec();
  auto const bind = Render::Humanoid::humanoid_bind_palette();

  ASSERT_NE(cache.get_or_bake(spec, CreatureLOD::Full, bind), nullptr);
  EXPECT_EQ(cache.frame_stats().bakes, 1U);
  EXPECT_EQ(cache.frame_stats().misses, 0U);
  EXPECT_EQ(cache.frame_stats().hits, 0U);

  ASSERT_NE(cache.get_or_bake(spec, CreatureLOD::Full, bind), nullptr);
  EXPECT_EQ(cache.frame_stats().hits, 1U);
  EXPECT_EQ(cache.frame_stats().bakes, 1U);
  EXPECT_EQ(cache.frame_stats().misses, 0U);
}

TEST(RiggedMeshCache, FrameStatsResetClearsCounters) {
  RuntimeBakeGuardReset guard_reset;
  RiggedMeshCache cache;
  auto const& spec = Render::Humanoid::humanoid_creature_spec();
  auto const bind = Render::Humanoid::humanoid_bind_palette();

  cache.get_or_bake(spec, CreatureLOD::Full, bind);
  EXPECT_GT(cache.frame_stats().bakes, 0U);

  cache.reset_frame_stats();
  EXPECT_EQ(cache.frame_stats().hits, 0U);
  EXPECT_EQ(cache.frame_stats().misses, 0U);
  EXPECT_EQ(cache.frame_stats().bakes, 0U);
  EXPECT_EQ(cache.frame_stats().skin_atlas_builds, 0U);
  EXPECT_EQ(cache.frame_stats().skin_ubo_uploads, 0U);
  EXPECT_EQ(cache.frame_stats().skin_ubo_bytes_uploaded, 0U);
}

TEST(RiggedMeshCache, FrameStatsTrackSkinUploadCounters) {
  RiggedMeshCache cache;

  cache.record_skin_atlas_build();
  cache.record_skin_ubo_upload(4096U);
  cache.record_skin_ubo_upload(128U);

  EXPECT_EQ(cache.frame_stats().skin_atlas_builds, 1U);
  EXPECT_EQ(cache.frame_stats().skin_ubo_uploads, 2U);
  EXPECT_EQ(cache.frame_stats().skin_ubo_bytes_uploaded, 4224U);

  cache.reset_frame_stats();
  EXPECT_EQ(cache.frame_stats().skin_atlas_builds, 0U);
  EXPECT_EQ(cache.frame_stats().skin_ubo_uploads, 0U);
  EXPECT_EQ(cache.frame_stats().skin_ubo_bytes_uploaded, 0U);
}

TEST(RiggedMeshCache, GpuPrewarmWithoutABackendPreservesGuardAndCpuCache) {
  RuntimeBakeGuardReset guard_reset;
  RiggedMeshCache cache;
  auto const& spec = Render::Humanoid::humanoid_creature_spec();
  auto const bind = Render::Humanoid::humanoid_bind_palette();
  ASSERT_NE(cache.get_or_bake(spec, CreatureLOD::Full, bind), nullptr);
  const auto count = cache.size();
  Render::Creature::set_runtime_bake_forbidden(true);
  EXPECT_FALSE(cache.prepare_gpu_data());
  EXPECT_EQ(cache.size(), count);
  EXPECT_TRUE(Render::Creature::runtime_bake_forbidden());
}

TEST(RiggedMeshCache, DeferredSkinUploadRemainsQueuedWithoutRenderContext) {
  RuntimeBakeGuardReset guard_reset;
  RiggedMeshCache cache;

  cache.mark_skin_ubo_upload_pending();
  ASSERT_TRUE(cache.has_pending_skin_ubo_uploads());

  Render::Creature::set_runtime_bake_forbidden(true);
  cache.upload_pending_skin_ubos();

  EXPECT_TRUE(cache.has_pending_skin_ubo_uploads());
  EXPECT_TRUE(Render::Creature::runtime_bake_forbidden())
      << "a failed initialization attempt must preserve the gameplay guard";
}
TEST(RiggedMeshCache, FrameStatsMissOnRuntimeBakeRejection) {
  RuntimeBakeGuardReset guard_reset;
  RiggedMeshCache cache;
  auto const& spec = Render::Humanoid::humanoid_creature_spec();
  auto const bind = Render::Humanoid::humanoid_bind_palette();

  Render::Creature::set_runtime_bake_forbidden(true);
  EXPECT_EQ(cache.get_or_bake(spec, CreatureLOD::Full, bind, 0U, {}, 999U), nullptr);
  EXPECT_EQ(cache.frame_stats().misses, 1U);
  EXPECT_EQ(cache.frame_stats().bakes, 0U);
  EXPECT_EQ(cache.frame_stats().hits, 0U);
}

TEST(RiggedMeshCache, PrehashedLookupHonorsAttachmentSetId) {
  RiggedMeshCache cache;
  auto const& spec = Render::Humanoid::humanoid_creature_spec();
  auto const bind = Render::Humanoid::humanoid_bind_palette();

  const auto* first =
      cache.get_or_bake_prehashed(spec, CreatureLOD::Full, bind, 0U, {}, 0x12U, 1U, 0U);
  ASSERT_NE(first, nullptr);

  const auto* hit =
      cache.get_or_bake_prehashed(spec, CreatureLOD::Full, bind, 0U, {}, 0x12U, 1U, 0U);
  EXPECT_EQ(hit, first);

  const auto* different_set =
      cache.get_or_bake_prehashed(spec, CreatureLOD::Full, bind, 0U, {}, 0x12U, 2U, 0U);
  ASSERT_NE(different_set, nullptr);
  EXPECT_NE(different_set, first);
  EXPECT_EQ(cache.size(), 2U);
}

TEST(RiggedMeshCache, PrehashedLookupFallsBackToHashWhenSetIdIsInvalid) {
  RiggedMeshCache cache;
  auto const& spec = Render::Humanoid::humanoid_creature_spec();
  auto const bind = Render::Humanoid::humanoid_bind_palette();

  const auto* first =
      cache.get_or_bake_prehashed(spec, CreatureLOD::Full, bind, 0U, {}, 0xAAU, 0U, 0U);
  const auto* second =
      cache.get_or_bake_prehashed(spec, CreatureLOD::Full, bind, 0U, {}, 0xBBU, 0U, 0U);

  ASSERT_NE(first, nullptr);
  ASSERT_NE(second, nullptr);
  EXPECT_NE(first, second);
  EXPECT_EQ(cache.size(), 2U);
}

TEST(RiggedMeshCache, OverBudgetEvictionKeepsEntriesTheBakeBarrierCannotRebuild) {
  RuntimeBakeGuardReset guard_reset;
  RiggedMeshCache cache;
  auto const& spec = Render::Humanoid::humanoid_creature_spec();
  auto const bind = Render::Humanoid::humanoid_bind_palette();

  const auto* warmed = cache.get_or_bake_prehashed(
      spec, CreatureLOD::Minimal, bind, 0U, {}, 0x5AU, 7U, 7U);
  ASSERT_NE(warmed, nullptr);
  ASSERT_GT(cache.residency().total_bytes(), 1U);

  cache.set_residency_budget_bytes(1U);
  Render::Creature::set_runtime_bake_forbidden(true);
  for (int frame = 0; frame < 600; ++frame) {
    cache.begin_frame();
  }

  EXPECT_EQ(cache.size(), 1U)
      << "a prewarmed body left idle behind the bake barrier must stay resident: "
         "nothing may rebuild it once it is evicted";
  EXPECT_EQ(cache.get_or_bake_prehashed(
                spec, CreatureLOD::Minimal, bind, 0U, {}, 0x5AU, 7U, 7U),
            warmed);
  EXPECT_EQ(cache.frame_stats().misses, 0U);
}

TEST(RiggedMeshCache, OverBudgetEvictionStillTrimsColdEntriesBeforeTheBarrier) {
  RuntimeBakeGuardReset guard_reset;
  RiggedMeshCache cache;
  auto const& spec = Render::Humanoid::humanoid_creature_spec();
  auto const bind = Render::Humanoid::humanoid_bind_palette();

  ASSERT_NE(cache.get_or_bake_prehashed(
                spec, CreatureLOD::Minimal, bind, 0U, {}, 0x5AU, 7U, 7U),
            nullptr);
  cache.set_residency_budget_bytes(1U);
  for (int frame = 0; frame < 600; ++frame) {
    cache.begin_frame();
  }

  EXPECT_EQ(cache.size(), 0U);
}

TEST(RiggedMeshCache, AllowScopeOnAnotherThreadLeavesTheBarrierAlone) {
  RuntimeBakeGuardReset guard_reset;
  Render::Creature::set_runtime_bake_forbidden(true);

  std::mutex mutex;
  std::condition_variable changed;
  bool scope_open = false;
  bool release_scope = false;
  std::thread portrait([&] {
    const Render::Creature::RuntimeBakeAllowScope allow;
    EXPECT_FALSE(Render::Creature::runtime_bake_forbidden());
    std::unique_lock<std::mutex> lock(mutex);
    scope_open = true;
    changed.notify_all();
    changed.wait(lock, [&] { return release_scope; });
  });

  {
    std::unique_lock<std::mutex> lock(mutex);
    changed.wait(lock, [&] { return scope_open; });
  }
  EXPECT_TRUE(Render::Creature::runtime_bake_forbidden())
      << "another thread's allow scope must not open the barrier here";

  Render::Creature::set_runtime_bake_forbidden(false);

  {
    std::lock_guard<std::mutex> const lock(mutex);
    release_scope = true;
  }
  changed.notify_all();
  portrait.join();

  EXPECT_FALSE(Render::Creature::runtime_bake_forbidden())
      << "closing another thread's allow scope must not restore a stale barrier "
         "over a prewarm that has just lifted it";
}

} // namespace

namespace {

auto give_atlas_frames(const Render::GL::RiggedMeshEntry& entry,
                       std::uint32_t frames,
                       std::uint32_t bones)
    -> std::shared_ptr<const std::vector<QMatrix4x4>> {
  QMatrix4x4 pose;
  pose.scale(2.0F);
  auto storage = std::make_shared<const std::vector<QMatrix4x4>>(
      static_cast<std::size_t>(frames) * bones, pose);
  auto& atlas = *entry.skin_atlas;
  atlas.palette_storage = storage;
  atlas.palettes = *storage;
  atlas.frame_total = frames;
  atlas.bone_count = bones;
  return storage;
}

} // namespace

TEST(RiggedMeshCache, ARefilledAtlasKeepsItsOldPaletteBlockForTheQueuedFrame) {
  RuntimeBakeGuardReset const reset;
  RiggedMeshCache cache;
  cache.set_palette_blocks_enabled(true);
  auto const& spec = Render::Humanoid::humanoid_creature_spec();
  const auto* entry =
      cache.get_or_bake_prehashed(spec,
                                  CreatureLOD::Full,
                                  Render::Humanoid::humanoid_bind_palette(),
                                  0U,
                                  {},
                                  0x77U,
                                  1U,
                                  31U);
  ASSERT_NE(entry, nullptr);
  ASSERT_NE(entry->skin_atlas, nullptr);
  auto const first_storage = give_atlas_frames(*entry, 4U, 8U);
  Render::GL::rigged_entry_ensure_skin_ubo(*entry);
  ASSERT_NE(entry->skin_atlas->palette_block, nullptr);
  std::weak_ptr<Render::GL::InstanceBlock> const queued =
      entry->skin_atlas->palette_block;

  auto const blob = Render::Creature::Bpat::BpatBlob::from_file(
      "assets/creatures/humanoid_skeleton.bpat");
  ASSERT_TRUE(blob.loaded()) << "tests run from the repository root";
  Render::GL::rigged_entry_ensure_skin_atlas_from_blob(*entry, blob);
  EXPECT_EQ(entry->skin_atlas->palette_block, nullptr);
  EXPECT_FALSE(queued.expired())
      << "a command queued this frame still points at the old block";

  for (int frame = 0; frame < 12; ++frame) {
    cache.begin_frame();
  }
  EXPECT_TRUE(queued.expired()) << "the retired block is released a few frames later";
}

TEST(RiggedMeshCache, APaletteBlockWritesTheBindPoseForFramesItsAtlasLacks) {
  RuntimeBakeGuardReset const reset;
  RiggedMeshCache cache;
  cache.set_palette_blocks_enabled(true);
  auto const& spec = Render::Humanoid::humanoid_creature_spec();
  const auto* entry =
      cache.get_or_bake_prehashed(spec,
                                  CreatureLOD::Full,
                                  Render::Humanoid::humanoid_bind_palette(),
                                  0U,
                                  {},
                                  0x78U,
                                  1U,
                                  32U);
  ASSERT_NE(entry, nullptr);
  auto const storage = give_atlas_frames(*entry, 2U, 8U);
  entry->skin_atlas->frame_total = 6U;
  Render::GL::rigged_entry_ensure_skin_ubo(*entry);
  ASSERT_NE(entry->skin_atlas->palette_block, nullptr);
  const auto& block = *entry->skin_atlas->palette_block;
  std::vector<std::byte> bytes(block.size_bytes());
  block.write_to(bytes);
  const auto* floats = reinterpret_cast<const float*>(bytes.data());
  const std::size_t last_frame =
      5U * entry->skin_atlas->frame_stride_bytes / sizeof(float);
  EXPECT_FLOAT_EQ(floats[0], 2.0F) << "a covered frame carries the atlas pose";
  EXPECT_FLOAT_EQ(floats[last_frame], 1.0F) << "an uncovered frame is the identity";
}

TEST(RiggedMeshCache, BakedPaletteFramesTakeTheRoomTheirBonesNeed) {
  using Arena = Render::GL::BonePaletteArena;
  RuntimeBakeGuardReset const reset;
  RiggedMeshCache cache;
  cache.set_palette_blocks_enabled(true);
  auto const& spec = Render::Humanoid::humanoid_creature_spec();
  const auto* entry =
      cache.get_or_bake_prehashed(spec,
                                  CreatureLOD::Full,
                                  Render::Humanoid::humanoid_bind_palette(),
                                  0U,
                                  {},
                                  0x79U,
                                  1U,
                                  32U);
  ASSERT_NE(entry, nullptr);
  constexpr std::uint32_t k_frames = 7U;
  constexpr std::uint32_t k_bones = 21U;
  // Every matrix differs, so one written to the wrong frame or bone shows.
  auto poses = std::make_shared<std::vector<QMatrix4x4>>();
  for (std::uint32_t frame = 0; frame < k_frames; ++frame) {
    for (std::uint32_t bone = 0; bone < k_bones; ++bone) {
      QMatrix4x4 pose;
      pose.translate(
          static_cast<float>(frame + 1U), static_cast<float>(bone + 1U), 0.5F);
      poses->push_back(pose);
    }
  }
  auto& atlas = *entry->skin_atlas;
  atlas.palette_storage = poses;
  atlas.palettes = *poses;
  atlas.frame_total = k_frames;
  atlas.bone_count = k_bones;
  Render::GL::rigged_entry_ensure_skin_ubo(*entry);
  ASSERT_NE(atlas.palette_block, nullptr);

  const std::size_t stride = atlas.frame_stride_bytes;
  constexpr std::size_t k_matrix_bytes = Arena::k_matrix_floats * sizeof(float);
  EXPECT_GE(stride, atlas.bone_count * k_matrix_bytes);
  EXPECT_LT(stride, Arena::k_palette_bytes)
      << "a soldier has far fewer than the 64 bones the shader's block declares";
  EXPECT_EQ(stride % Arena::k_offset_step_bytes, 0U)
      << "every frame must start where a uniform buffer range may start";

  const auto& block = *atlas.palette_block;
  EXPECT_GE(block.size_bytes(), (k_frames - 1U) * stride + Arena::k_palette_bytes)
      << "the range a draw binds from the last frame must lie inside the buffer";
  EXPECT_LT(block.size_bytes(), k_frames * Arena::k_palette_bytes / 2U);

  std::vector<std::byte> bytes(block.size_bytes());
  block.write_to(bytes);
  const auto* floats = reinterpret_cast<const float*>(bytes.data());
  for (std::uint32_t frame = 0; frame < k_frames; ++frame) {
    for (std::uint32_t bone = 0; bone < atlas.bone_count; ++bone) {
      const float* written =
          floats + (frame * stride + bone * k_matrix_bytes) / sizeof(float);
      const float* baked = atlas.palettes[frame * atlas.bone_count + bone].constData();
      ASSERT_EQ(std::memcmp(written, baked, k_matrix_bytes), 0)
          << "frame " << frame << " bone " << bone;
    }
  }
  for (std::size_t at = k_frames * stride; at < bytes.size(); at += k_matrix_bytes) {
    EXPECT_FLOAT_EQ(floats[at / sizeof(float)], 1.0F)
        << "the room behind the last frame is identity, not stale memory";
  }
}

TEST(RiggedMeshCache, BakedFrameStrideNeverLeavesTheShadersBlock) {
  using Arena = Render::GL::BonePaletteArena;
  for (std::size_t bones = 0; bones <= 80U; ++bones) {
    const std::size_t stride = Arena::baked_frame_stride_bytes(bones);
    EXPECT_EQ(stride % Arena::k_offset_step_bytes, 0U) << bones;
    EXPECT_GT(stride, 0U) << bones;
    EXPECT_LE(stride, Arena::k_palette_bytes) << bones;
    if (bones <= Arena::k_palette_width) {
      EXPECT_GE(stride, bones * Arena::k_matrix_floats * sizeof(float)) << bones;
    }
  }
  EXPECT_EQ(Arena::baked_palette_bytes(0U, 20U), 0U);
  EXPECT_EQ(Arena::baked_palette_bytes(1U, 64U), Arena::k_palette_bytes);
}
