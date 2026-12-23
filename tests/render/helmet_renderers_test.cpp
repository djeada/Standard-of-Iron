#include <gtest/gtest.h>
#include <memory>

#include "render/creature/humanoid/asset/humanoid_face_mesh.h"
#include "render/creature/humanoid/asset/humanoid_spec.h"
#include "render/creature/humanoid/runtime/humanoid_renderer.h"
#include "render/equipment/equipment_registry.h"
#include "render/equipment/equipment_submit.h"
#include "render/equipment/helmets/carthage_heavy_helmet.h"
#include "render/equipment/helmets/carthage_light_helmet.h"
#include "render/equipment/helmets/commander_helmets.h"
#include "render/equipment/helmets/hair_bun.h"
#include "render/equipment/helmets/headwrap.h"
#include "render/equipment/helmets/helmet_alignment.h"
#include "render/equipment/helmets/historical_helmets.h"
#include "render/equipment/helmets/roman_heavy_helmet.h"
#include "render/equipment/helmets/roman_light_helmet.h"
#include "render/frame/palette.h"
#include "render/frame/submitter.h"
#include "render/geom/mesh.h"

using namespace Render::GL;

namespace {

using MockSubmitter = EquipmentBatch;

class CountingSubmitter : public ISubmitter {
public:
  void mesh(Mesh*,
            const QMatrix4x4&,
            const QVector3D&,
            Texture* = nullptr,
            float = 1.0F,
            int = 0) override {
    ++draw_count;
  }

  void part(Mesh*,
            Material*,
            const QMatrix4x4&,
            const QVector3D&,
            Texture* = nullptr,
            float = 1.0F,
            int = 0) override {
    ++draw_count;
  }

  void cylinder(const QVector3D&,
                const QVector3D&,
                float,
                const QVector3D&,
                float = 1.0F) override {
    ++draw_count;
  }

  void ground_marker(const Render::GL::GroundMarkerCmd&) override {}
  void grid(const QMatrix4x4&, const QVector3D&, float, float, float) override {}
  void selection_smoke(const QMatrix4x4&, const QVector3D&, float) override {}
  void healing_beam(const QVector3D&,
                    const QVector3D&,
                    const QVector3D&,
                    float,
                    float,
                    float,
                    float) override {}
  void healer_aura(const QVector3D&, const QVector3D&, float, float, float) override {}
  void combat_dust(const QVector3D&, const QVector3D&, float, float, float) override {}
  void stone_impact(const QVector3D&, const QVector3D&, float, float, float) override {}
  void mode_indicator(const QMatrix4x4&, int, const QVector3D&, float) override {}

  int draw_count{0};
};

inline int draw_count_of(const EquipmentBatch& b) {
  CountingSubmitter submitter;
  submit_equipment_batch(b, submitter);
  return submitter.draw_count;
}

} // namespace

namespace {

DrawContext create_test_context() {
  DrawContext ctx;
  ctx.model.setToIdentity();
  ctx.entity = nullptr;
  return ctx;
}

BodyFrames create_test_frames() {
  using HP = HumanProportions;
  BodyFrames frames;
  float const head_center_y = HP::HEAD_CENTER_Y;
  frames.head.origin = QVector3D(0.0F, head_center_y, 0.0F);
  frames.head.right = QVector3D(1.0F, 0.0F, 0.0F);
  frames.head.up = QVector3D(0.0F, 1.0F, 0.0F);
  frames.head.forward = QVector3D(0.0F, 0.0F, 1.0F);
  frames.head.radius = HP::HEAD_RADIUS * 1.05F;
  return frames;
}

HumanoidPalette create_test_palette() {
  HumanoidPalette palette;
  palette.skin = QVector3D(0.8F, 0.6F, 0.5F);
  palette.cloth = QVector3D(0.7F, 0.3F, 0.2F);
  palette.leather = QVector3D(0.4F, 0.3F, 0.2F);
  palette.leather_dark = QVector3D(0.3F, 0.2F, 0.1F);
  palette.metal = QVector3D(0.7F, 0.7F, 0.7F);
  palette.wood = QVector3D(0.5F, 0.3F, 0.2F);
  return palette;
}

} // namespace

class HelmetRenderersTest : public ::testing::Test {
protected:
  void SetUp() override {

    register_built_in_equipment();

    ctx = create_test_context();
    frames = create_test_frames();
    palette = create_test_palette();
    anim.inputs.time = 0.0F;
    anim.inputs.movement_state = Render::Creature::MovementAnimationState::Idle;
    anim.inputs.is_attacking = false;
    anim.inputs.is_melee = false;
  }

  DrawContext ctx;
  BodyFrames frames;
  HumanoidPalette palette;
  HumanoidAnimationContext anim;
  MockSubmitter submitter;
};

TEST_F(HelmetRenderersTest, CarthageHeavyHelmetRendersWithValidFrames) {
  CarthageHeavyHelmetRenderer helmet;

  helmet.render(ctx, frames, palette, anim, submitter);

  EXPECT_GT(submitter.archetypes.size(), 0U);
  EXPECT_GE(draw_count_of(submitter), 12);
}

TEST_F(HelmetRenderersTest, CarthageHeavyHelmetHandlesZeroHeadRadius) {
  CarthageHeavyHelmetRenderer helmet;
  frames.head.radius = 0.0F;

  helmet.render(ctx, frames, palette, anim, submitter);

  EXPECT_EQ(draw_count_of(submitter), 0);
}

TEST_F(HelmetRenderersTest, CarthageLightHelmetRendersWithValidFrames) {
  CarthageLightHelmetRenderer helmet;

  helmet.render(ctx, frames, palette, anim, submitter);

  EXPECT_GT(submitter.archetypes.size(), 0U);
  EXPECT_GE(draw_count_of(submitter), 20);
}

TEST_F(HelmetRenderersTest, CarthageLightHelmetHandlesZeroHeadRadius) {
  CarthageLightHelmetRenderer helmet;
  frames.head.radius = 0.0F;

  helmet.render(ctx, frames, palette, anim, submitter);

  EXPECT_EQ(draw_count_of(submitter), 0);
}

TEST_F(HelmetRenderersTest, RomanHeavyHelmetRendersWithValidFrames) {
  RomanHeavyHelmetRenderer helmet;

  helmet.render(ctx, frames, palette, anim, submitter);

  EXPECT_GT(submitter.archetypes.size(), 0U);
  EXPECT_GE(draw_count_of(submitter), 20);
}

TEST_F(HelmetRenderersTest, RomanHeavyHelmetHandlesZeroHeadRadius) {
  RomanHeavyHelmetRenderer helmet;
  frames.head.radius = 0.0F;

  helmet.render(ctx, frames, palette, anim, submitter);

  EXPECT_EQ(draw_count_of(submitter), 0);
}

TEST_F(HelmetRenderersTest, RomanLightHelmetRendersWithValidFrames) {
  RomanLightHelmetRenderer helmet;

  helmet.render(ctx, frames, palette, anim, submitter);

  EXPECT_GT(submitter.archetypes.size(), 0U);
  EXPECT_GE(draw_count_of(submitter), 8);
}

TEST_F(HelmetRenderersTest, RomanLightHelmetHandlesZeroHeadRadius) {
  RomanLightHelmetRenderer helmet;
  frames.head.radius = 0.0F;

  helmet.render(ctx, frames, palette, anim, submitter);

  EXPECT_EQ(draw_count_of(submitter), 0);
}

TEST_F(HelmetRenderersTest, HeadwrapRendersWithValidFrames) {
  HeadwrapRenderer headwrap;

  headwrap.render(ctx, frames, palette, anim, submitter);

  EXPECT_GT(submitter.archetypes.size(), 0U);
  EXPECT_GT(draw_count_of(submitter), 0);
}

TEST_F(HelmetRenderersTest, HeadwrapHandlesZeroHeadRadius) {
  HeadwrapRenderer headwrap;
  frames.head.radius = 0.0F;

  headwrap.render(ctx, frames, palette, anim, submitter);

  EXPECT_EQ(draw_count_of(submitter), 0);
}

TEST_F(HelmetRenderersTest, HelmetsRegisteredInEquipmentRegistry) {
  auto& registry = EquipmentRegistry::instance();

  EXPECT_TRUE(registry.has(EquipmentCategory::Helmet, "carthage_heavy"));
  EXPECT_NE(registry.resolve_handle(EquipmentCategory::Helmet, "carthage_heavy"),
            k_invalid_equipment_handle);

  EXPECT_TRUE(registry.has(EquipmentCategory::Helmet, "carthage_light"));
  EXPECT_NE(registry.resolve_handle(EquipmentCategory::Helmet, "carthage_light"),
            k_invalid_equipment_handle);

  EXPECT_TRUE(registry.has(EquipmentCategory::Helmet, "roman_heavy"));
  EXPECT_NE(registry.resolve_handle(EquipmentCategory::Helmet, "roman_heavy"),
            k_invalid_equipment_handle);

  EXPECT_TRUE(registry.has(EquipmentCategory::Helmet, "roman_light"));
  EXPECT_NE(registry.resolve_handle(EquipmentCategory::Helmet, "roman_light"),
            k_invalid_equipment_handle);

  EXPECT_TRUE(registry.has(EquipmentCategory::Helmet, "headwrap"));
  EXPECT_NE(registry.resolve_handle(EquipmentCategory::Helmet, "headwrap"),
            k_invalid_equipment_handle);

  for (auto const* id : {"roman_montefortino",
                         "roman_boeotian_cavalry",
                         "carthage_punic_conical",
                         "carthage_thracian_crested"}) {
    EXPECT_TRUE(registry.has(EquipmentCategory::Helmet, id));
    EXPECT_NE(registry.resolve_handle(EquipmentCategory::Helmet, id),
              k_invalid_equipment_handle);
  }
}

TEST_F(HelmetRenderersTest, HistoricalHelmetArchetypesHaveDistinctSilhouettes) {
  std::array<HistoricalHelmet, 4> const helmets{
      HistoricalHelmet::RomanMontefortino,
      HistoricalHelmet::RomanBoeotianCavalry,
      HistoricalHelmet::CarthagePunicConical,
      HistoricalHelmet::CarthageThracianCrested,
  };
  std::array<std::size_t, 4> draw_counts{};
  std::array<std::string, 4> names{};
  for (std::size_t i = 0; i < helmets.size(); ++i) {
    auto const& archetype = historical_helmet_archetype(helmets[i]);
    names[i] = archetype.debug_name;
    draw_counts[i] = archetype.lods[0].draws.size();
    EXPECT_FALSE(names[i].empty());
    EXPECT_GT(draw_counts[i], 0U);
  }
  EXPECT_NE(names[0], names[1]);
  EXPECT_NE(names[1], names[2]);
  EXPECT_NE(names[2], names[3]);
  EXPECT_NE(draw_counts[0], draw_counts[1]);
  EXPECT_NE(draw_counts[2], draw_counts[3]);
}

TEST_F(HelmetRenderersTest, FactionHelmetSilhouettesRetainSignatureDetails) {
  EXPECT_EQ(roman_light_helmet_archetype().lods[0].draws.size(), 29U);
  EXPECT_EQ(roman_heavy_helmet_archetype().lods[0].draws.size(), 37U);
  EXPECT_EQ(carthage_light_helmet_shell_archetype().lods[0].draws.size(), 7U);
  EXPECT_EQ(carthage_heavy_helmet_shell_archetype().lods[0].draws.size(), 8U);

  EXPECT_GT(carthage_heavy_helmet_crest_archetype().lods[0].draws.size(), 10U);
  EXPECT_GT(roman_heavy_helmet_archetype().lods[0].draws.size(),
            carthage_heavy_helmet_shell_archetype().lods[0].draws.size());
}

static void expect_clear_sightline(const RenderArchetypeDraw& draw,
                                   const QMatrix4x4& model,
                                   QVector3D eye,
                                   float feature_lift) {
  auto const& indices = draw.mesh->get_indices();
  auto const& vertices = draw.mesh->get_vertices();
  auto offset = [&](std::size_t j) {
    auto const& p = vertices[indices[j]].position;
    return model.map(QVector3D(p[0], p[1], p[2])) - eye;
  };
  // A triangle covers the sample when its three edges wind around
  // the eye in projection and the intersection lies ahead of it.
  auto area = [](QVector3D a, QVector3D b) {
    return a.x() * b.y() - a.y() * b.x();
  };
  for (std::size_t j = 0; j + 2 < indices.size(); j += 3) {
    auto const a = offset(j), b = offset(j + 1), c = offset(j + 2);
    float const u = area(b, c), v = area(c, a), w = area(a, b);
    float const total = u + v + w;
    if (total * u >= 0 && total * v >= 0 && total * w >= 0 &&
        std::abs(total) > 1e-10F) {
      EXPECT_LE((a.z() * u + b.z() * v + c.z() * w) / total, feature_lift)
          << "eye at " << eye.x() << ", " << eye.y();
    }
  }
}

TEST_F(HelmetRenderersTest, WomensHairAndVeilClearTheEyesAtBothDetailLevels) {
  using namespace Render::Humanoid;
  constexpr auto head = static_cast<std::uint16_t>(HumanoidBone::Head);
  auto const bind = humanoid_bind_palette()[head];
  auto const face = humanoid_face_layout(HumanoidHeadStyle::Woman);
  auto const head_from_model = (woman_head_fit(bind) * bind).inverted();
  auto check = [&](const Render::Creature::StaticAttachmentSpec& part) {
    ASSERT_NE(part.archetype, nullptr);
    SCOPED_TRACE(part.archetype->debug_name);
    auto fit = head_from_model * part.local_offset;
    fit.scale(part.uniform_scale);
    for (auto const& lod : part.archetype->lods) {
      bool has_hair = false;
      for (auto const& draw : lod.draws) {
        ASSERT_LT(draw.palette_slot, part.palette_role_remap.size());
        has_hair |= part.palette_role_remap[draw.palette_slot] == k_humanoid_hair_role;
        auto const model = fit * draw.local_model;
        // Test the centre and edges of each eye against the actual triangles.
        // Long curls can hang below the cheek without obscuring the eye.
        for (float side : {-1.0F, 1.0F}) {
          QVector2D const centre(side * face.eye_centre.x(), face.eye_centre.y());
          auto const x = face.eye_extent.x();
          auto const y = face.eye_extent.y();
          for (auto offset : {QVector2D{},
                              QVector2D{-x, 0},
                              QVector2D{x, 0},
                              QVector2D{0, -y},
                              QVector2D{0, y}}) {
            auto const eye =
                humanoid_face_point(centre + offset, HumanoidHeadStyle::Woman);
            expect_clear_sightline(draw, model, eye.position, face.feature_lift);
          }
        }
      }
      EXPECT_TRUE(has_hair);
    }
  };
  check(hair_bun_make_static_attachment(head, bind));
  check(palla_veil_make_static_attachment(head, 9U, bind));
  for (auto style : {GatheredHair::Swept,
                     GatheredHair::Tied,
                     GatheredHair::Wavy,
                     GatheredHair::Braided,
                     GatheredHair::Beaded}) {
    auto part = civilian_hair_attachment(style);
    part.local_offset = woman_head_fit(bind) * part.local_offset;
    check(part);
  }
}

TEST_F(HelmetRenderersTest, CommanderHelmetOpeningsClearBothEyes) {
  const auto face = Render::Humanoid::humanoid_face_layout();
  for (std::size_t i = 0; i < k_commander_helmet_style_count; ++i) {
    // An identity socket puts the baked helmet in the face's local frame.
    auto const helmet = commander_helmet_make_static_attachment(
        static_cast<CommanderHelmetStyle>(i), 0, 0, QMatrix4x4{});
    ASSERT_NE(helmet.archetype, nullptr);
    SCOPED_TRACE(helmet.archetype->debug_name);
    auto fit = helmet.local_offset;
    fit.scale(helmet.uniform_scale);
    for (float side : {-1.0F, 1.0F}) {
      auto const eye = Render::Humanoid::humanoid_face_point(
          {side * face.eye_centre.x(), face.eye_centre.y()});
      for (auto const& draw : helmet.archetype->lods.front().draws) {
        auto const model = fit * draw.local_model;
        expect_clear_sightline(draw, model, eye.position, face.feature_lift);
      }
    }
  }
}

TEST_F(HelmetRenderersTest, HelmetsUseHeadFrameCoordinates) {

  frames.head.origin = QVector3D(1.0F, 2.0F, 3.0F);
  frames.head.right = QVector3D(0.0F, 1.0F, 0.0F);
  frames.head.up = QVector3D(-1.0F, 0.0F, 0.0F);
  frames.head.forward = QVector3D(0.0F, 0.0F, 1.0F);
  frames.head.radius = 0.12F;

  CarthageHeavyHelmetRenderer helmet;
  MockSubmitter submitter1;
  helmet.render(ctx, frames, palette, anim, submitter1);

  EXPECT_GE(draw_count_of(submitter1), 12);

  CarthageLightHelmetRenderer light_helmet;
  MockSubmitter submitter_light;
  light_helmet.render(ctx, frames, palette, anim, submitter_light);
  EXPECT_GE(draw_count_of(submitter_light), 20);

  RomanHeavyHelmetRenderer heavy_roman_helmet;
  MockSubmitter submitter_heavy_roman;
  heavy_roman_helmet.render(ctx, frames, palette, anim, submitter_heavy_roman);
  EXPECT_GE(draw_count_of(submitter_heavy_roman), 20);

  RomanLightHelmetRenderer light_roman_helmet;
  MockSubmitter submitter_light_roman;
  light_roman_helmet.render(ctx, frames, palette, anim, submitter_light_roman);
  EXPECT_GE(draw_count_of(submitter_light_roman), 8);

  HeadwrapRenderer headwrap;
  MockSubmitter submitter2;
  headwrap.render(ctx, frames, palette, anim, submitter2);

  EXPECT_GT(draw_count_of(submitter2), 0);
}

TEST_F(HelmetRenderersTest, HelmetsApplyVisibleVerticalOffset) {
  auto const expected_origin =
      frames.head.origin +
      frames.head.up *
          (k_helmet_local_offset.y() * frames.head.radius * k_helmet_uniform_scale);

  CarthageHeavyHelmetRenderer carthage_heavy;
  carthage_heavy.render(ctx, frames, palette, anim, submitter);
  ASSERT_FALSE(submitter.archetypes.empty());
  auto const carthage_heavy_origin =
      submitter.archetypes.front().world.column(3).toVector3D();
  EXPECT_NEAR(carthage_heavy_origin.x(), expected_origin.x(), 1.0e-5F);
  EXPECT_NEAR(carthage_heavy_origin.y(), expected_origin.y(), 1.0e-5F);
  EXPECT_NEAR(carthage_heavy_origin.z(), expected_origin.z(), 1.0e-5F);
  EXPECT_GT(carthage_heavy_origin.y(), frames.head.origin.y());

  MockSubmitter headwrap_submitter;
  HeadwrapRenderer headwrap;
  headwrap.render(ctx, frames, palette, anim, headwrap_submitter);
  ASSERT_FALSE(headwrap_submitter.archetypes.empty());
  auto const headwrap_origin =
      headwrap_submitter.archetypes.front().world.column(3).toVector3D();
  EXPECT_NEAR(headwrap_origin.x(), expected_origin.x(), 1.0e-5F);
  EXPECT_NEAR(headwrap_origin.y(), expected_origin.y(), 1.0e-5F);
  EXPECT_NEAR(headwrap_origin.z(), expected_origin.z(), 1.0e-5F);
}

TEST_F(HelmetRenderersTest, HelmetsApplyUniformScale) {
  auto const expected_scale = frames.head.radius * k_helmet_uniform_scale;

  RomanHeavyHelmetRenderer heavy_helmet;
  heavy_helmet.render(ctx, frames, palette, anim, submitter);
  ASSERT_FALSE(submitter.archetypes.empty());
  auto const heavy_world = submitter.archetypes.front().world;
  EXPECT_NEAR(heavy_world.column(0).toVector3D().length(), expected_scale, 1.0e-5F);
  EXPECT_NEAR(heavy_world.column(1).toVector3D().length(), expected_scale, 1.0e-5F);
  EXPECT_NEAR(heavy_world.column(2).toVector3D().length(), expected_scale, 1.0e-5F);

  MockSubmitter headwrap_submitter;
  HeadwrapRenderer headwrap;
  headwrap.render(ctx, frames, palette, anim, headwrap_submitter);
  ASSERT_FALSE(headwrap_submitter.archetypes.empty());
  auto const headwrap_world = headwrap_submitter.archetypes.front().world;
  EXPECT_NEAR(headwrap_world.column(0).toVector3D().length(), expected_scale, 1.0e-5F);
  EXPECT_NEAR(headwrap_world.column(1).toVector3D().length(), expected_scale, 1.0e-5F);
  EXPECT_NEAR(headwrap_world.column(2).toVector3D().length(), expected_scale, 1.0e-5F);
}
