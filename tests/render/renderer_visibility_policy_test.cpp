#include <cmath>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <string>

#include "game/map/visibility_service.h"
#include "render/scene/scene_renderer.h"
#include "scene/camera.h"

TEST(RendererVisibilityPolicyTest, TheFogHidesTheEnemyAndNeverTheLandscape) {
  auto root = std::filesystem::current_path();
  while (!root.empty() && !std::filesystem::exists(root / "render" / "ground")) {
    const auto parent = root.parent_path();
    if (parent == root) {
      break;
    }
    root = parent;
  }
  const auto read = [&root](const char* relative) {
    std::ifstream file(root / relative);
    return std::string(std::istreambuf_iterator<char>(file), {});
  };
  for (const char* layer :
       {"render/ground/scatter_renderer_base.h", "render/ground/biome_renderer.cpp"}) {
    const auto source = read(layer);
    ASSERT_FALSE(source.empty()) << layer;
    EXPECT_EQ(source.find("submission_visibility().snapshot()"), std::string::npos)
        << layer
        << " draws trees, stone, ore, ruins and grass: the shaders grey them where "
           "nobody has scouted, and nothing takes them away";
  }
  const auto fires = read("render/ground/firecamp_renderer.cpp");
  EXPECT_NE(fires.find("submission_visibility().snapshot()"), std::string::npos)
      << "a burning camp fire gives away who sits at it";
}

TEST(RendererVisibilityPolicyTest, ModeConfigUsesTotalVisibilityRules) {
  Render::GL::Renderer renderer;

  EXPECT_TRUE(renderer.non_local_unit_visibility_filter_enabled());
  EXPECT_TRUE(renderer.static_world_visibility_filter_enabled());

  renderer.set_world_render_mode(Render::GL::Renderer::WorldRenderMode::Rts);
  EXPECT_TRUE(renderer.non_local_unit_visibility_filter_enabled());
  EXPECT_TRUE(renderer.static_world_visibility_filter_enabled());

  renderer.set_world_render_mode(Render::GL::Renderer::WorldRenderMode::Rpg);
  EXPECT_TRUE(renderer.non_local_unit_visibility_filter_enabled());
  EXPECT_FALSE(renderer.static_world_visibility_filter_enabled());
}

TEST(RendererVisibilityPolicyTest, OrderMarkersBelongOnlyToTheLocalHumanViewer) {
  Render::GL::Renderer renderer;
  renderer.set_local_owner_id(3);

  EXPECT_TRUE(renderer.order_markers_visible_for_owner(3));
  EXPECT_FALSE(renderer.order_markers_visible_for_owner(4));

  renderer.set_local_owner_id(4);
  EXPECT_FALSE(renderer.order_markers_visible_for_owner(3));
  EXPECT_TRUE(renderer.order_markers_visible_for_owner(4));
}

TEST(RendererVisibilityPolicyTest, TheChaseViewDrawsNoMarkOfTheCommandingView) {
  Render::GL::Renderer renderer;
  renderer.set_local_owner_id(3);
  EXPECT_TRUE(renderer.command_marks_visible());

  renderer.set_world_render_mode(Render::GL::Renderer::WorldRenderMode::Rpg);
  EXPECT_FALSE(renderer.command_marks_visible())
      << "the commander stays selected in direct control, so his gold selection "
         "ring sat under his feet and the hover ring followed the crosshair";
  EXPECT_FALSE(renderer.order_markers_visible_for_owner(3))
      << "rally and patrol flags stood beside him as tall as a house";

  renderer.set_world_render_mode(Render::GL::Renderer::WorldRenderMode::Rts);
  EXPECT_TRUE(renderer.command_marks_visible());
  EXPECT_TRUE(renderer.order_markers_visible_for_owner(3));
}

TEST(RendererVisibilityPolicyTest, SpectatorModeHidesEveryOrderMarker) {
  Render::GL::Renderer renderer;
  renderer.set_local_owner_id(3);
  renderer.set_order_marker_spectator_mode(true);

  EXPECT_FALSE(renderer.order_markers_visible_for_owner(3));
  EXPECT_FALSE(renderer.order_markers_visible_for_owner(4));
}

TEST(CameraFrustumCacheTest, CameraChangesInvalidateCachedPlanes) {
  Game::Map::VisibilityService::instance().reset();

  Render::GL::Camera camera;
  camera.set_perspective(60.0F, 1.0F, 0.1F, 100.0F);
  camera.look_at(
      QVector3D(0.0F, 0.0F, 5.0F), QVector3D(0.0F, 0.0F, 0.0F), QVector3D(0, 1, 0));

  EXPECT_TRUE(camera.is_in_frustum(QVector3D(0.0F, 0.0F, 0.0F), 0.1F));
  EXPECT_FALSE(camera.is_in_frustum(QVector3D(0.0F, 0.0F, 10.0F), 0.1F));

  camera.look_at(
      QVector3D(0.0F, 0.0F, 5.0F), QVector3D(0.0F, 0.0F, 10.0F), QVector3D(0, 1, 0));

  EXPECT_FALSE(camera.is_in_frustum(QVector3D(0.0F, 0.0F, 0.0F), 0.1F));
  EXPECT_TRUE(camera.is_in_frustum(QVector3D(0.0F, 0.0F, 10.0F), 0.1F));
}

TEST(RendererVisibilityPolicyTest, CentralPolicyDistinguishesVisibleAndRevealedFog) {
  Game::Map::VisibilityService::Snapshot snapshot;
  snapshot.initialized = true;
  snapshot.width = 3;
  snapshot.height = 3;
  snapshot.tile_size = 1.0F;
  snapshot.half_width = 1.0F;
  snapshot.half_height = 1.0F;
  snapshot.cells.assign(9U,
                        static_cast<std::uint8_t>(Game::Map::VisibilityState::Unseen));
  snapshot.cells[4] = static_cast<std::uint8_t>(Game::Map::VisibilityState::Explored);

  Render::GL::SubmissionVisibilityPolicy policy;
  policy.reset(nullptr, &snapshot);

  EXPECT_FALSE(policy.accepts_sphere(
      QVector3D(0.0F, 0.0F, 0.0F), 1.0F, Render::GL::SubmissionFogMode::VisibleOnly));
  EXPECT_TRUE(policy.accepts_sphere(
      QVector3D(0.0F, 0.0F, 0.0F), 1.0F, Render::GL::SubmissionFogMode::Revealed));
  EXPECT_TRUE(policy.accepts_sphere(
      QVector3D(0.0F, 0.0F, 0.0F), 1.0F, Render::GL::SubmissionFogMode::Ignore));
}

TEST(RendererVisibilityPolicyTest, BoundsRemainVisibleWhenCenterCrossesFogCell) {
  Game::Map::VisibilityService::Snapshot snapshot;
  snapshot.initialized = true;
  snapshot.width = 5;
  snapshot.height = 5;
  snapshot.tile_size = 1.0F;
  snapshot.half_width = 2.0F;
  snapshot.half_height = 2.0F;
  snapshot.cells.assign(25U,
                        static_cast<std::uint8_t>(Game::Map::VisibilityState::Unseen));
  snapshot.cells[2U * 5U + 2U] =
      static_cast<std::uint8_t>(Game::Map::VisibilityState::Visible);

  Render::GL::SubmissionVisibilityPolicy policy;
  policy.reset(nullptr, &snapshot);

  EXPECT_TRUE(policy.accepts_sphere(
      QVector3D(0.65F, 0.0F, 0.0F), 0.7F, Render::GL::SubmissionFogMode::VisibleOnly));
  EXPECT_FALSE(policy.accepts_sphere(
      QVector3D(2.0F, 0.0F, 0.0F), 0.4F, Render::GL::SubmissionFogMode::VisibleOnly));
}

TEST(RendererVisibilityPolicyTest, AnchorExtentHidesFormationsStandingInFog) {
  Game::Map::VisibilityService::Snapshot snapshot;
  snapshot.initialized = true;
  snapshot.width = 16;
  snapshot.height = 16;
  snapshot.tile_size = 1.0F;
  snapshot.half_width = 7.5F;
  snapshot.half_height = 7.5F;
  snapshot.cells.assign(16U * 16U,
                        static_cast<std::uint8_t>(Game::Map::VisibilityState::Unseen));

  snapshot.cells[8U * 16U + 8U] =
      static_cast<std::uint8_t>(Game::Map::VisibilityState::Visible);

  Render::GL::SubmissionVisibilityPolicy policy;
  policy.reset(nullptr, &snapshot);

  const QVector3D in_fog(5.0F, 0.0F, 0.0F);
  EXPECT_TRUE(
      policy.accepts_sphere(in_fog, 5.0F, Render::GL::SubmissionFogMode::VisibleOnly));
  EXPECT_FALSE(policy.accepts_sphere(in_fog,
                                     5.0F,
                                     Render::GL::SubmissionFogMode::VisibleOnly,
                                     Render::GL::FogExtent::Anchor));

  const QVector3D watched(0.0F, 0.0F, 0.0F);
  EXPECT_TRUE(policy.accepts_sphere(watched,
                                    5.0F,
                                    Render::GL::SubmissionFogMode::VisibleOnly,
                                    Render::GL::FogExtent::Anchor));
}

TEST(RendererVisibilityPolicyTest, AnchorExtentLeavesRememberedSceneryAlone) {
  Game::Map::VisibilityService::Snapshot snapshot;
  snapshot.initialized = true;
  snapshot.width = 8;
  snapshot.height = 8;
  snapshot.tile_size = 1.0F;
  snapshot.half_width = 3.5F;
  snapshot.half_height = 3.5F;
  snapshot.cells.assign(
      64U, static_cast<std::uint8_t>(Game::Map::VisibilityState::Explored));

  Render::GL::SubmissionVisibilityPolicy policy;
  policy.reset(nullptr, &snapshot);

  EXPECT_TRUE(policy.accepts_sphere(QVector3D(0.0F, 0.0F, 0.0F),
                                    3.0F,
                                    Render::GL::SubmissionFogMode::Revealed,
                                    Render::GL::FogExtent::Anchor));
}

TEST(RendererVisibilityPolicyTest, FrustumBroadPhaseHasStableEdgeGuardBand) {
  Render::GL::Camera camera;
  camera.set_perspective(60.0F, 1.0F, 0.1F, 100.0F);
  camera.look_at(
      QVector3D(0.0F, 0.0F, 5.0F), QVector3D(0.0F, 0.0F, 0.0F), QVector3D(0, 1, 0));

  const QVector3D near_edge(3.5F, 0.0F, 0.0F);
  EXPECT_FALSE(camera.is_in_frustum(near_edge, 0.1F));

  Render::GL::SubmissionVisibilityPolicy policy;
  policy.reset(&camera, nullptr);
  EXPECT_TRUE(policy.accepts_sphere(near_edge, 0.1F));
}

namespace {

auto make_chase_lens_gap() -> Render::GL::LensGapExclusion {
  Render::GL::LensGapExclusion gap;
  gap.enabled = true;
  gap.focus_entity_id = 7U;
  gap.eye_x = 0.0F;
  gap.eye_z = -3.1F;
  gap.axis_x = 0.0F;
  gap.axis_z = 1.0F;
  gap.length = 3.1F - 0.35F;
  gap.focus_radius = 0.45F;
  return gap;
}

} // namespace

TEST(RendererVisibilityPolicyTest, LensGapSeesThroughOnlyTheBodyInTheWay) {
  Render::GL::SubmissionVisibilityPolicy policy;
  policy.reset(nullptr, nullptr);
  policy.set_lens_gap(make_chase_lens_gap());

  EXPECT_FLOAT_EQ(policy.lens_gap_visibility(QVector3D(0.0F, 0.0F, -1.5F)),
                  Render::GL::LensGapExclusion::k_in_the_way);
  for (const QVector3D& elsewhere : {QVector3D(2.4F, 0.0F, -1.5F),
                                     QVector3D(0.0F, 0.0F, 3.2F),
                                     QVector3D(0.0F, 0.0F, -5.0F),
                                     QVector3D(0.0F, 0.0F, 0.0F)}) {
    EXPECT_EQ(policy.lens_gap_visibility(elsewhere), 1.0F);
  }
}

TEST(RendererVisibilityPolicyTest, ABodyBesideTheLensStaysUntilTheLensIsInsideIt) {
  Render::GL::SubmissionVisibilityPolicy policy;
  policy.reset(nullptr, nullptr);
  policy.set_lens_gap(make_chase_lens_gap());
  const float body = Render::GL::SubmissionVisibilityPolicy::k_default_body_radius;

  EXPECT_EQ(policy.lens_gap_visibility(QVector3D(body + 0.5F, 0.0F, -3.1F)), 1.0F);
  EXPECT_GT(policy.lens_gap_visibility(QVector3D(body + 0.2F, 0.0F, -3.1F)), 0.0F);
  EXPECT_EQ(policy.lens_gap_visibility(QVector3D(body * 0.5F, 0.0F, -3.1F)), 0.0F);
}

TEST(RendererVisibilityPolicyTest, LensGapKeepsTheFlankOfAFormationItPassesThrough) {
  Render::GL::SubmissionVisibilityPolicy policy;
  policy.reset(nullptr, nullptr);
  policy.set_lens_gap(make_chase_lens_gap());

  for (int col = -3; col <= 3; ++col) {
    const QVector3D soldier(static_cast<float>(col) * 0.9F, 0.0F, -1.4F);
    EXPECT_EQ(policy.lens_gap_visibility(soldier) < 1.0F, col == 0) << col;
  }
}

TEST(RendererVisibilityPolicyTest, LensGapNeverHidesTheCommanderItFrames) {
  Render::GL::SubmissionVisibilityPolicy policy;
  policy.reset(nullptr, nullptr);
  auto gap = make_chase_lens_gap();

  gap.length = 6.0F;
  policy.set_lens_gap(gap);

  EXPECT_EQ(policy.lens_gap_visibility(QVector3D(0.0F, 0.0F, 0.0F), 7U), 1.0F);
  EXPECT_LT(policy.lens_gap_visibility(QVector3D(0.0F, 0.0F, 0.0F), 8U), 1.0F);
}

TEST(RendererVisibilityPolicyTest, TheLedManThinsOutWhenAWallDrivesTheLensToHisBack) {
  Render::GL::SubmissionVisibilityPolicy policy;
  policy.reset(nullptr, nullptr);
  auto const seen_from = [&](float behind) {
    Render::GL::LensGapExclusion gap;
    gap.focus_entity_id = 7U;
    gap.focus_x = 3.0F;
    gap.focus_z = 5.0F;
    gap.eye_x = 3.0F;
    gap.eye_z = 5.0F - behind;
    policy.set_lens_gap(gap);
    return policy.lens_gap_visibility(QVector3D(3.0F, 0.0F, 5.0F), 7U);
  };
  EXPECT_FLOAT_EQ(seen_from(1.2F), 1.0F);
  EXPECT_FLOAT_EQ(seen_from(0.3F), Render::GL::LensGapExclusion::k_seen_past);
  float last = 1.0F;
  for (float behind = 0.9F; behind > 0.3F; behind -= 0.02F) {
    float const seen = seen_from(behind);
    EXPECT_LE(seen, last);
    EXPECT_LT(last - seen, 0.1F) << "he must not flicker";
    last = seen;
  }
}

TEST(RendererVisibilityPolicyTest, LensGapIsClearedByFrameReset) {
  Render::GL::SubmissionVisibilityPolicy policy;
  policy.set_lens_gap(make_chase_lens_gap());
  ASSERT_LT(policy.lens_gap_visibility(QVector3D(0.0F, 0.0F, -1.5F)), 1.0F);

  policy.reset(nullptr, nullptr);
  EXPECT_EQ(policy.lens_gap_visibility(QVector3D(0.0F, 0.0F, -1.5F)), 1.0F);
}

TEST(RendererVisibilityPolicyTest, LensGapBelongsToTheChaseLensNotACinematicCamera) {
  Render::GL::Renderer renderer;
  EXPECT_FALSE(renderer.rpg_lens_gap_applies());

  renderer.set_world_render_mode(Render::GL::Renderer::WorldRenderMode::Rpg);
  renderer.set_rpg_camera_focus(42U);
  EXPECT_TRUE(renderer.rpg_lens_gap_applies());

  renderer.set_rpg_lens_detached(true);
  EXPECT_FALSE(renderer.rpg_lens_gap_applies());

  renderer.set_rpg_lens_detached(false);
  EXPECT_TRUE(renderer.rpg_lens_gap_applies());
}

TEST(RendererVisibilityPolicyTest, LensGapDissolvesABodyInsteadOfPoppingIt) {

  Render::GL::SubmissionVisibilityPolicy policy;
  policy.reset(nullptr, nullptr);
  policy.set_lens_gap(make_chase_lens_gap());

  float previous = 0.0F;
  int partial = 0;
  for (int step = 0; step <= 40; ++step) {
    const float x = static_cast<float>(step) * 0.025F;
    const float visibility = policy.lens_gap_visibility(QVector3D(x, 0.0F, -1.5F));
    EXPECT_GE(visibility, previous) << "visibility must rise away from the sight line";
    EXPECT_LE(visibility - previous, 0.2F) << "a 2.5 cm step must not pop the body";
    if (visibility > 0.0F && visibility < 1.0F) {
      ++partial;
    }
    previous = visibility;
  }
  EXPECT_FLOAT_EQ(policy.lens_gap_visibility(QVector3D(0.0F, 0.0F, -1.5F)),
                  Render::GL::LensGapExclusion::k_in_the_way);
  EXPECT_EQ(previous, 1.0F);
  EXPECT_GE(partial, 10);
}

TEST(RendererVisibilityPolicyTest, LensGapFadesInAtTheCommanderEnd) {
  Render::GL::SubmissionVisibilityPolicy policy;
  policy.reset(nullptr, nullptr);
  policy.set_lens_gap(make_chase_lens_gap());

  const float deep = policy.lens_gap_visibility(QVector3D(0.0F, 0.0F, -1.2F));
  const float near_commander = policy.lens_gap_visibility(QVector3D(0.0F, 0.0F, -0.5F));
  EXPECT_FLOAT_EQ(deep, Render::GL::LensGapExclusion::k_in_the_way);
  EXPECT_GT(near_commander, deep);
  EXPECT_LT(near_commander, 1.0F);
}

TEST(RendererVisibilityPolicyTest, LensGapLeavesTheFlankFullyVisible) {
  Render::GL::SubmissionVisibilityPolicy policy;
  policy.reset(nullptr, nullptr);
  policy.set_lens_gap(make_chase_lens_gap());

  EXPECT_EQ(policy.lens_gap_visibility(QVector3D(0.9F, 0.0F, -1.4F)), 1.0F);
  EXPECT_EQ(policy.lens_gap_visibility(QVector3D(-0.9F, 0.0F, -1.4F)), 1.0F);
}

TEST(RendererVisibilityPolicyTest, BodiesInsideTheCommanderAreDrawnAtHisShoulder) {
  Render::GL::SubmissionVisibilityPolicy policy;
  policy.reset(nullptr, nullptr);
  auto gap = make_chase_lens_gap();
  gap.focus_x = 0.0F;
  gap.focus_z = 0.0F;
  policy.set_lens_gap(gap);

  QVector3D const inside(0.20F, 0.0F, 0.10F);
  QVector3D const pushed = inside + policy.focus_body_push(inside, 42U);
  EXPECT_NEAR(std::hypot(pushed.x(), pushed.z()),
              Render::GL::LensGapExclusion::k_focus_body_clearance,
              1.0e-4F)
      << "a skeleton of the wave standing inside the commander's body was drawn "
         "through him";
  EXPECT_GT(pushed.x(), inside.x()) << "the push keeps the side the body was on";

  QVector3D const clear(1.5F, 0.0F, 0.0F);
  EXPECT_TRUE(policy.focus_body_push(clear, 42U).isNull());
  EXPECT_TRUE(policy.focus_body_push(QVector3D(), gap.focus_entity_id).isNull())
      << "the commander himself is never pushed";
}
