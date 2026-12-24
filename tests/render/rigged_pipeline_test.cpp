#include <QMatrix4x4>
#include <QVector3D>

#include <array>
#include <cstdint>
#include <gtest/gtest.h>
#include <memory>
#include <variant>

#include "render/frame/draw_queue.h"
#include "render/frame/submitter.h"

namespace {

TEST(RiggedPipeline, VariantIndexMatchesEnum) {
  Render::GL::RiggedCreatureCmd cmd;
  Render::GL::DrawCmd const v = cmd;
  EXPECT_EQ(v.index(), Render::GL::RiggedCreatureCmdIndex);
  EXPECT_EQ(static_cast<std::size_t>(Render::GL::DrawCmdType::RiggedCreature),
            Render::GL::RiggedCreatureCmdIndex);
  EXPECT_EQ(std::variant_size_v<Render::GL::DrawCmd>, 15U);
}

TEST(RiggedPipeline, DefaultsAreSane) {
  Render::GL::RiggedCreatureCmd const cmd;
  EXPECT_EQ(cmd.mesh, nullptr);
  EXPECT_EQ(cmd.material, nullptr);
  EXPECT_EQ(cmd.bone_palette, nullptr);
  EXPECT_EQ(cmd.bone_count, 0U);
  EXPECT_EQ(cmd.role_color_count, 0U);
  EXPECT_EQ(cmd.material_id, 0);
  EXPECT_FLOAT_EQ(cmd.alpha, 1.0F);
  EXPECT_EQ(cmd.color, QVector3D(1.0F, 1.0F, 1.0F));
  EXPECT_EQ(cmd.wear_params, QVector4D(0.0F, 0.0F, 0.0F, 0.0F));
  EXPECT_EQ(cmd.variation_scale, QVector3D(1.0F, 1.0F, 1.0F));
  EXPECT_EQ(cmd.priority, Render::CommandPriority::Normal);
}

TEST(RiggedPipeline, LoadingSamplesAreOptInAndDoNotSurviveAFrame) {
  using namespace Render::GL;
  DrawQueue queue;
  using Species = TerrainScatterCmd::Species;
  queue.request_scatter_sample(Species::Grass, {});
  EXPECT_EQ(queue.loading_draws().scatter, 0U);
  queue.enable_loading_draws();
  queue.request_scatter_sample(Species::Tent, {});
  queue.request_scatter_sample(Species::Tent, {});
  queue.request_scatter_sample(Species::WeaponRack, {});
  EXPECT_EQ(queue.loading_draws().scatter,
            (1U << static_cast<unsigned>(Species::Tent)) |
                (1U << static_cast<unsigned>(Species::WeaponRack)));
  queue.clear();
  EXPECT_FALSE(queue.loading_draws().enabled);
  EXPECT_EQ(queue.loading_draws().scatter, 0U);
}

TEST(RiggedPipeline, DrawQueueSubmitAndSort) {
  using namespace Render::GL;

  std::array<QMatrix4x4, 4> palette{};
  for (auto& m : palette) {
    m.setToIdentity();
  }

  RiggedCreatureCmd rigged;
  rigged.world.setToIdentity();
  rigged.world.translate(1.0F, 2.0F, 3.0F);
  rigged.bone_palette = palette.data();
  rigged.bone_count = static_cast<std::uint32_t>(palette.size());
  rigged.color = QVector3D(0.5F, 0.25F, 0.125F);
  rigged.alpha = 0.75F;
  rigged.variation_scale = QVector3D(1.1F, 0.9F, 1.0F);
  rigged.material_id = 42;

  DrawQueue queue;
  queue.submit(rigged);
  ASSERT_EQ(queue.size(), 1U);

  const DrawCmd& stored = queue.items().front();
  ASSERT_EQ(stored.index(), RiggedCreatureCmdIndex);
  const auto& round_trip = std::get<RiggedCreatureCmdIndex>(stored);
  EXPECT_EQ(round_trip.bone_count, 4U);
  EXPECT_EQ(round_trip.bone_palette, palette.data());
  EXPECT_FLOAT_EQ(round_trip.alpha, 0.75F);
  EXPECT_EQ(round_trip.material_id, 42);

  queue.sort_for_batching();
  const DrawCmd& sorted = queue.get_sorted(0);
  EXPECT_EQ(sorted.index(), RiggedCreatureCmdIndex);
}

TEST(RiggedPipeline, GroundMarkerSortsAfterRiggedCreatures) {
  using namespace Render::GL;

  DrawQueue queue;

  GroundMarkerCmd ring;
  ring.priority = Render::CommandPriority::Critical;
  queue.submit(ring);

  RiggedCreatureCmd rigged;
  rigged.priority = Render::CommandPriority::Low;
  queue.submit(rigged);

  queue.sort_for_batching();

  ASSERT_EQ(queue.size(), 2U);
  EXPECT_EQ(queue.get_sorted(0).index(), RiggedCreatureCmdIndex);
  EXPECT_EQ(queue.get_sorted(1).index(), GroundMarkerCmdIndex);
}

TEST(RiggedPipeline, PrioritySortKeyPathMultipleCmds) {
  using namespace Render::GL;

  DrawQueue queue;

  GridCmd grid;
  queue.submit(grid);

  RiggedCreatureCmd rigged_a;
  rigged_a.priority = Render::CommandPriority::Normal;
  queue.submit(rigged_a);

  RiggedCreatureCmd rigged_b;
  rigged_b.priority = Render::CommandPriority::Normal;
  queue.submit(rigged_b);

  queue.sort_for_batching();
  ASSERT_EQ(queue.size(), 3U);

  for (std::size_t i = 0; i < queue.size(); ++i) {
    EXPECT_NO_THROW((void)extract_cmd_priority(queue.get_sorted(i)));
  }
}

TEST(RiggedPipeline, QueueSubmitterShaderStateDoesNotAffectRiggedBatching) {
  using namespace Render::GL;

  DrawQueue queue;
  QueueSubmitter submitter(&queue);

  auto* mesh = reinterpret_cast<RiggedMesh*>(0x1000);
  auto* shader_a = reinterpret_cast<Shader*>(0x2000);
  auto* shader_b = reinterpret_cast<Shader*>(0x3000);

  RiggedCreatureCmd first;
  first.mesh = mesh;
  first.bone_count = 12;

  RiggedCreatureCmd const second = first;

  submitter.set_shader(shader_a);
  submitter.rigged(first);
  submitter.set_shader(shader_b);
  submitter.rigged(second);

  ASSERT_EQ(queue.size(), 2U);

  queue.sort_for_batching();
  const auto& batches = queue.prepared_batches();
  ASSERT_EQ(batches.size(), 1U);
  EXPECT_EQ(batches.front().kind, PreparedBatchKind::RiggedCreatureInstanced);
  EXPECT_EQ(batches.front().count, 2U);
}

TEST(RiggedPipeline, CreaturesStayTogetherInTheOrderTheyCame) {
  using namespace Render::GL;
  DrawQueue queue;
  std::vector<RiggedMesh*> meshes;
  for (std::uintptr_t i = 1; i <= 40U; ++i) {
    // Neither their models nor how solid they are may tear them apart: the queue would
    // have to sort everything it holds.
    RiggedCreatureCmd cmd;
    cmd.mesh = reinterpret_cast<RiggedMesh*>(0x1000U * ((i * 7U) % 5U + 1U));
    cmd.alpha = i % 3U == 0U ? 0.5F : 1.0F;
    cmd.bone_count = 12U;
    meshes.push_back(cmd.mesh);
    queue.submit(cmd);
  }
  queue.submit(GroundMarkerCmd{});
  queue.sort_for_batching();

  const auto& batches = queue.prepared_batches();
  ASSERT_EQ(batches.size(), 2U);
  ASSERT_EQ(batches[0].type, DrawCmdType::RiggedCreature);
  ASSERT_EQ(batches[0].count, meshes.size());
  for (std::size_t i = 0; i < meshes.size(); ++i) {
    EXPECT_EQ(std::get<RiggedCreatureCmdIndex>(queue.get_sorted(i)).mesh, meshes[i]);
  }
}

TEST(RiggedPipeline, DifferentRolePalettesShareRiggedPreparedBatch) {
  using namespace Render::GL;

  DrawQueue queue;

  auto* mesh = reinterpret_cast<RiggedMesh*>(0x1000);
  const auto* material = reinterpret_cast<const Material*>(0x2000);

  RiggedCreatureCmd first;
  first.mesh = mesh;
  first.material = material;
  first.bone_count = 12;
  first.role_color_count = 1;
  auto first_roles = std::make_shared<Render::RoleColorPalette>();
  first_roles->count = 1U;
  first_roles->colors[0] = QVector3D(1.0F, 0.0F, 0.0F);
  first.role_colors = first_roles;
  queue.submit(first);

  RiggedCreatureCmd second = first;
  auto second_roles = std::make_shared<Render::RoleColorPalette>();
  second_roles->count = 1U;
  second_roles->colors[0] = QVector3D(0.0F, 0.0F, 1.0F);
  second.role_colors = second_roles;
  queue.submit(second);

  queue.sort_for_batching();
  const auto& batches = queue.prepared_batches();

  ASSERT_EQ(batches.size(), 1U);
  EXPECT_EQ(batches[0].kind, PreparedBatchKind::RiggedCreatureInstanced);
  EXPECT_EQ(batches[0].count, 2U);
}

TEST(RiggedPipeline, MultipleGroundMarkersBatchedIntoInstanced) {
  using namespace Render::GL;

  DrawQueue queue;

  GroundMarkerCmd ring_a;
  ring_a.priority = Render::CommandPriority::Critical;
  ring_a.color = QVector3D(1.0F, 0.0F, 0.0F);
  queue.submit(ring_a);

  GroundMarkerCmd ring_b;
  ring_b.priority = Render::CommandPriority::Critical;
  ring_b.color = QVector3D(0.0F, 0.0F, 1.0F);
  queue.submit(ring_b);

  GroundMarkerCmd ring_c;
  ring_c.priority = Render::CommandPriority::Critical;
  ring_c.color = QVector3D(0.0F, 1.0F, 0.0F);
  queue.submit(ring_c);

  queue.sort_for_batching();
  const auto& batches = queue.prepared_batches();

  ASSERT_EQ(batches.size(), 1U);
  EXPECT_EQ(batches[0].kind, PreparedBatchKind::GroundMarkerInstanced);
  EXPECT_EQ(batches[0].count, 3U);
  EXPECT_EQ(batches[0].type, DrawCmdType::GroundMarker);
}

TEST(RiggedPipeline, SingleGroundMarkerRemainsASingleBatch) {
  using namespace Render::GL;

  DrawQueue queue;

  GroundMarkerCmd ring;
  ring.priority = Render::CommandPriority::Critical;
  queue.submit(ring);

  queue.sort_for_batching();
  const auto& batches = queue.prepared_batches();

  ASSERT_EQ(batches.size(), 1U);
  EXPECT_EQ(batches[0].kind, PreparedBatchKind::Single);
  EXPECT_EQ(batches[0].count, 1U);
}

} // namespace
