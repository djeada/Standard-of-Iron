#include <QMatrix4x4>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <limits>
#include <utility>
#include <vector>

#include "animation/clip_manifest.h"
#include "animation/rig/humanoid_proportions.h"
#include "game/visuals/vessels.h"
#include "render/cache/static_attachment_spec.h"
#include "render/creature/archetype_registry.h"
#include "render/creature/humanoid/asset/facial_hair_catalog.h"
#include "render/creature/humanoid/asset/humanoid_hand_mesh.h"
#include "render/creature/humanoid/asset/humanoid_manifest.h"
#include "render/creature/humanoid/asset/humanoid_spec.h"
#include "render/creature/humanoid/schema/skeleton_schema.h"
#include "render/creature/pipeline/creature_asset.h"
#include "render/entity/building_archetype_desc.h"
#include "render/entity/civilian_actor.h"
#include "render/entity/civilian_actor_prewarm.h"
#include "render/entity/dock_authoring.h"
#include "render/entity/dock_ship.h"
#include "render/entity/registry.h"
#include "render/entity/rowing.h"
#include "render/frame/draw_commands.h"
#include "render/frame/render_archetype.h"
#include "render/geom/mesh.h"

namespace {

namespace Vessels = Game::Visuals::Vessels;
using Render::GL::BuildingState;

struct Bounds {
  QVector3D low{1.0e9F, 1.0e9F, 1.0e9F};
  QVector3D high{-1.0e9F, -1.0e9F, -1.0e9F};
};

auto bounds_of(const Render::GL::BuildingArchetypeDesc& desc) -> Bounds {
  Bounds bounds;
  const auto archetype =
      Render::GL::build_building_archetype(desc, BuildingState::Normal);
  for (const auto& draw :
       archetype.lods[static_cast<std::size_t>(Render::GL::RenderArchetypeLod::Full)]
           .draws) {
    if (draw.mesh == nullptr) {
      continue;
    }
    for (const auto& vertex : draw.mesh->get_vertices()) {
      const QVector3D point = draw.local_model.map(
          QVector3D(vertex.position[0], vertex.position[1], vertex.position[2]));
      for (int axis = 0; axis < 3; ++axis) {
        bounds.low[axis] = std::min(bounds.low[axis], point[axis]);
        bounds.high[axis] = std::max(bounds.high[axis], point[axis]);
      }
    }
  }
  return bounds;
}

TEST(Rowing, BothNationsPrewarmClosedGripsOnlyForTheRowingOutfit) {
  using Render::Creature::AttachmentGrip;
  using Render::Creature::CreatureLOD;
  using namespace Render::Humanoid;
  Render::GL::EntityRendererRegistry renderers;
  Render::GL::register_built_in_entity_renderers(renderers);
  auto const& registry = Render::Creature::ArchetypeRegistry::instance();
  auto const targets = Render::GL::civilian_actor_prewarm_targets();
  for (bool const punic : {false, true}) {
    auto const& rig = Render::GL::nation_civilian_rig(punic);
    auto const* idle = registry.get(rig.idle);
    ASSERT_NE(idle, nullptr);
    auto const idle_hands = hand_pose_for_loadout(
        humanoid_creature_spec(), CreatureLOD::Full, idle->attachments_view());
    EXPECT_EQ(idle_hands.left, AttachmentGrip::None);
    EXPECT_EQ(idle_hands.right, AttachmentGrip::None);
    for (auto id :
         {rig.rowing, body_variant_archetype(rig.rowing, HumanoidBodyVariant::Woman)}) {
      auto const* outfit = registry.get(id);
      ASSERT_NE(outfit, nullptr);
      ASSERT_EQ(outfit->bake_attachment_count, idle->bake_attachment_count + 2U);
      EXPECT_LE(outfit->bake_attachment_count,
                Render::Creature::Pipeline::k_max_attachment_set_specs);
      EXPECT_TRUE(std::any_of(targets.begin(), targets.end(), [&](auto const& target) {
        return target.archetype == id;
      }));
      auto const* spec = humanoid_creature_spec_for_body_variant(outfit->body_variant);
      ASSERT_NE(spec, nullptr);
      auto const parts = outfit->attachments_view();
      auto const grip = hand_pose_for_loadout(*spec, CreatureLOD::Full, parts);
      EXPECT_EQ(grip.left, AttachmentGrip::Upright);
      EXPECT_EQ(grip.right, AttachmentGrip::Upright);
      for (auto const& wrap : parts.last(2U)) {
        ASSERT_NE(wrap.archetype, nullptr);
        EXPECT_FALSE(wrap.archetype->lods.front().draws.empty());
      }
    }
  }
}

// Bake the actual clips and convert their bone frames to the skin matrices used by
// the renderer. The two samples also exercise the resident-frame interpolation path.
auto rowing_frame(std::uint16_t clip, std::uint32_t frame) -> std::vector<QMatrix4x4> {
  auto const& recipe =
      Render::Humanoid::humanoid_bake_recipe(Render::Humanoid::BakeProfile::Default);
  auto const bind = Render::Humanoid::humanoid_bind_palette();
  std::vector<QMatrix4x4> skin;
  recipe.bake_clip_frame(clip, frame, skin, nullptr);
  for (std::size_t i = 0; i < skin.size(); ++i) {
    skin[i] = skin[i] * bind[i].inverted();
  }
  return skin;
}

TEST(Rowing, BothHandsStayOnTheHandlesThroughRestDriveAndRecovery) {
  using Bone = Render::Humanoid::HumanoidBone;
  using HP = Render::GL::HumanProportions;
  auto const bind = Render::Humanoid::humanoid_bind_palette();
  QMatrix4x4 boat;
  boat.translate(32.0F, -0.5F, -47.0F);
  boat.rotate(73.0F, 0.0F, 1.0F, 0.0F);
  boat.rotate(2.0F, 1.0F, 0.0F, 1.0F);
  boat.scale(Vessels::k_scale);
  for (std::uint32_t f = 0; f < 48U; ++f) {
    SCOPED_TRACE(f);
    float const phase = static_cast<float>(f) / 48.0F;
    auto const rest = rowing_frame(Animation::k_humanoid_row_rest_clip, 3U * f);
    auto const pull = rowing_frame(Animation::k_humanoid_row_clip, f);
    ASSERT_EQ(rest.size(), bind.size());
    ASSERT_EQ(pull.size(), bind.size());
    for (float const bench : Vessels::k_benches) {
      for (float const effort : {0.0F, 0.45F, 1.0F}) {
        Render::GL::BenchOars const oars{
            Render::GL::rowing_oar(boat, bench, -1.0F, phase, effort),
            Render::GL::rowing_oar(boat, bench, 1.0F, phase, effort)};
        Render::GL::RiggedCreatureCmd actor;
        actor.world = Render::GL::rower_seat(boat, bench);
        actor.world.scale(0.56F);
        actor.bone_count = static_cast<std::uint32_t>(bind.size());
        actor.bone_palette = rest.data();
        actor.bone_palette_next = pull.data();
        actor.palette_lerp = effort;
        actor.palette_frames_resident = true;
        Render::GL::fit_rower(actor, oars);
        ASSERT_NE(actor.bone_palette, rest.data());
        EXPECT_FALSE(actor.palette_frames_resident);
        auto const point = [&](Bone bone) {
          auto const i = static_cast<std::size_t>(bone);
          return actor.bone_palette[i].map(bind[i].column(3).toVector3D());
        };
        for (std::size_t i = 0; i < oars.size(); ++i) {
          bool const left = i == 0U;
          auto const shoulder = point(left ? Bone::UpperArmL : Bone::UpperArmR);
          auto const elbow = point(left ? Bone::ForearmL : Bone::ForearmR);
          auto const hand = point(left ? Bone::HandL : Bone::HandR);
          auto const grip =
              oars[i].map(QVector3D(0.0F, 0.0F, Render::GL::k_rowing_grip));
          EXPECT_LT((actor.world.map(hand) - grip).length(), 0.0001F);
          auto const h = static_cast<std::size_t>(left ? Bone::HandL : Bone::HandR);
          auto const palm = actor.world * actor.bone_palette[h] * bind[h];
          auto const thumb = palm.column(1).toVector3D().normalized();
          auto const inboard = (grip - oars[i].column(3).toVector3D()).normalized();
          EXPECT_GT(QVector3D::dotProduct(thumb, inboard), 0.9999F);
          auto const up = palm.column(0).toVector3D().normalized().y();
          EXPECT_GT(left ? -up : up, 0.8F);
          EXPECT_NEAR((shoulder - elbow).length(), HP::UPPER_ARM_LEN, 0.001F);
          EXPECT_NEAR((elbow - hand).length(), HP::FORE_ARM_LEN, 0.001F);
        }
      }
    }
  }
}

TEST(Rowing, TheSpoonDipsOnTheDriveAndLiftsClearOnTheReturn) {
  for (float const bench : Vessels::k_benches) {
    for (float const side : {-1.0F, 1.0F}) {
      auto const height = [&](float phase, float effort) {
        auto const oar = Render::GL::rowing_oar({}, bench, side, phase, effort);
        return oar.map(QVector3D(0.0F, 0.0F, Render::GL::k_rowing_tip)).y();
      };
      EXPECT_GT(height(0.20F, 0.0F), 0.0F);
      EXPECT_LT(height(0.20F, 1.0F), 0.0F);
      EXPECT_GT(height(0.72F, 1.0F), 0.0F);
    }
  }
}

TEST(Galley, RaisedWalkwayHasNoOverlappingTreads) {
  using namespace Render::GL;
  const auto desc =
      build_vessel_desc(carthage_dock_look(), Vessels::Kind::Galley, false);
  std::vector<std::pair<float, float>> edges;
  for (const auto& part : desc.parts()) {
    if (part.kind == BuildingPartKind::Box &&
        part.material_id == k_building_material_wood &&
        std::abs(part.point_a.z()) < 1e-5F &&
        std::abs(part.point_b.z() - 0.075F) < 1e-5F) {
      edges.emplace_back(part.point_a.x() - part.point_b.x(),
                         part.point_a.x() + part.point_b.x());
    }
  }
  ASSERT_EQ(edges.size(), 13U);
  std::sort(edges.begin(), edges.end());
  for (std::size_t n = 1; n < edges.size(); ++n) {
    const float seam = edges[n].first - edges[n - 1].second;
    EXPECT_GT(seam, 0.0F);
    EXPECT_LT(seam, 0.005F);
  }
}

TEST(Galley, ShieldBacksFollowTheRailOnBothSides) {
  using namespace Render::GL;
  constexpr auto lines = Vessels::lines_of(Vessels::Kind::Galley);
  for (const auto* look : {&roman_dock_look(), &carthage_dock_look()}) {
    const auto desc = build_vessel_desc(*look, Vessels::Kind::Galley, false);
    std::array<int, 2> count{};
    for (const auto& part : desc.parts()) {
      // The short inboard leg of each leather loop wraps over the cap.
      if (part.kind != BuildingPartKind::Box ||
          part.material_id != k_building_material_leather || part.point_a.y() <= 0.0F ||
          part.point_a.y() < lines.rail(part.point_a.x() / lines.half_length) ||
          part.point_b.z() >= 0.006F)
        continue;
      const float t = part.point_a.x() / lines.half_length;
      const float height = part.point_a.y() - lines.rail(t);
      EXPECT_LT(height - part.point_b.y(), 0.0F);
      EXPECT_GT(height + part.point_b.y(), 0.024F);
      EXPECT_NEAR(std::abs(part.point_a.z()), lines.beam(t) - 0.031F, 0.005F);
      ++count[part.point_a.z() > 0.0F ? 1U : 0U];
    }
    EXPECT_EQ(count[0], 9);
    EXPECT_EQ(count[1], 9);
  }
}

class VesselModel : public ::testing::TestWithParam<Vessels::Kind> {};

TEST_P(VesselModel, IsDrawnWithinTheRoomTheHarbourKeepsForIt) {
  const auto kind = GetParam();
  const auto lines = Vessels::lines_of(kind);
  for (const auto* look :
       {&Render::GL::roman_dock_look(), &Render::GL::carthage_dock_look()}) {
    SCOPED_TRACE(look->vessel_prefix);
    const auto drawn = bounds_of(Render::GL::build_vessel_desc(*look, kind, false));
    EXPECT_LE(drawn.high.x(), lines.half_length + lines.past_bow);
    EXPECT_GE(drawn.low.x(), -(lines.half_length + lines.past_stern));
    EXPECT_LE(drawn.high.z(), lines.half_beam + lines.past_sea_side);
    EXPECT_GE(drawn.low.z(), -(lines.half_beam + lines.past_quay_side));
    EXPECT_LT(drawn.low.y(), 0.0F) << "the hull goes down into the water";
  }
}

TEST_P(VesselModel, LiesOnItsLinesWithoutTakingRoomFromItsNeighbours) {
  const auto kind = GetParam();
  const auto lines = Vessels::lines_of(kind);
  for (const auto* look :
       {&Render::GL::roman_dock_look(), &Render::GL::carthage_dock_look()}) {
    SCOPED_TRACE(look->vessel_prefix);
    const auto afloat = bounds_of(Render::GL::build_vessel_desc(*look, kind, false));
    const auto moored = bounds_of(Render::GL::build_vessel_desc(*look, kind, true));
    EXPECT_LT(moored.low.z(), afloat.low.z()) << "its lines go ashore";
    EXPECT_FLOAT_EQ(moored.high.z(), afloat.high.z());
    EXPECT_LE(moored.high.x(), lines.half_length + lines.past_bow);
    EXPECT_GE(moored.low.x(), -(lines.half_length + lines.past_stern));
  }
}

INSTANTIATE_TEST_SUITE_P(EveryKind, VesselModel, ::testing::ValuesIn(Vessels::k_kinds));

} // namespace
